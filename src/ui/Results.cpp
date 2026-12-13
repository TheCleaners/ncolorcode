// SPDX-License-Identifier: MIT
#include "ui/Results.h"

#include <algorithm>
#include <format>

#include "core/ESeries.h"
#include "core/Marking.h"

namespace ncc::ui {

namespace {

struct Words {
    std::string_view ellipsis;
    std::string_view check;
    std::string_view dot;
};

Words words(bool ascii)
{
    if (ascii)
        return {.ellipsis = "...", .check = "ok", .dot = " - "};
    return {.ellipsis = "…", .check = "✓", .dot = " · "};
}

std::string join(const std::vector<std::string> &v, std::string_view sep)
{
    std::string out;
    for (const std::string &s : v)
        out += (out.empty() ? "" : std::string(sep)) + s;
    return out;
}

std::string missingText(const BandsState &b)
{
    std::vector<std::string> missing;
    for (int i = 0; i < b.count; ++i) {
        if (!b.slots.at(static_cast<std::size_t>(i)))
            missing.push_back(slotTitle(b, i));
    }
    if (missing.size() == static_cast<std::size_t>(b.count))
        return "set the bands: type 0-9 g s n p, or step with ↑↓";
    std::string list;
    for (std::size_t i = 0; i < missing.size(); ++i) {
        if (i > 0)
            list += i + 1 == missing.size() ? " and " : ", ";
        list += missing[i];
    }
    return std::format("needs the {} band{}", list, missing.size() == 1 ? "" : "s");
}

std::string candidateLabel(const BandCandidate &c, BandScheme mainScheme)
{
    const std::string_view dir = c.reversed ? "reversed" : "as entered";
    if (c.scheme == mainScheme)
        return std::string(dir);
    return std::format("{}, {}", schemeName(c.scheme), dir);
}

} // namespace

Result bandsResult(const BandsState &b, bool ascii)
{
    const FormatOptions fo{.ascii = ascii};
    const Words w = words(ascii);
    Result r;
    const auto bands = enteredBands(b);
    if (!bands) {
        const bool empty = std::ranges::none_of(b.slots, [](const auto &c) { return c.has_value(); });
        r.status = empty ? Result::Status::Empty : Result::Status::Incomplete;
        r.headline = missingText(b);
        return r;
    }
    const auto decoded = decodeBands(*bands, b.part);
    if (!decoded) {
        r.status = Result::Status::Invalid;
        r.headline = decoded.error();
        return r;
    }
    const BandReading *best = decoded->best();
    if (best == nullptr) {
        r.status = Result::Status::Invalid;
        r.headline = std::format("not a valid {} colour code", partName(b.part));
        for (const BandCandidate &c : decoded->candidates) {
            const std::string label = b.part == Part::Resistor
                ? std::string(c.reversed ? "reversed" : "as entered")
                : candidateLabel(c, c.scheme == BandScheme::Iec60062 ? BandScheme::Iec60062 : BandScheme::Mil15305);
            r.lines.push_back(std::format("{}: {} (band {})", label, c.reading.error().message,
                                          c.reading.error().band + 1));
        }
        return r;
    }

    const Unit unit = unitFor(best->part);
    r.status = Result::Status::Ok;
    if (best->zeroOhm) {
        r.headline = formatValue(best->value, unit, fo);
        r.copy = "0 Ω";
        r.lines = best->notes;
        return r;
    }
    r.headline = std::format("{} {}", formatValue(best->value, unit, fo),
                             formatTolerance(best->toleranceCentiPct, fo));
    r.copy = std::format("{} {}", formatValue(best->value, unit), formatTolerance(best->toleranceCentiPct));
    if (best->tempcoPpm) { // 6-band
        r.headline += std::format(" {} ppm/K", *best->tempcoPpm);
        r.copy += std::format(" {} ppm/K", *best->tempcoPpm);
    }
    const auto [lo, hi] = toleranceRange(best->value, best->toleranceCentiPct);
    r.range = std::format("{} {} {}", formatValue(lo, unit, fo), w.ellipsis, formatValue(hi, unit, fo));
    const ESeries expected = seriesForTolerance(best->toleranceCentiPct);
    r.seriesOk = best->inExpectedSeries;
    if (r.seriesOk)
        r.series = std::format("{} {}", seriesName(expected), w.check);
    else if (const auto near = nearestInSeries(best->value, expected))
        r.series = std::format("not in {}, nearest {}", seriesName(expected), formatValue(*near, unit, fo));
    else
        r.series = std::format("not in {}", seriesName(expected));

    if (decoded->candidates.front().reversed)
        r.lines.emplace_back("read from the other end: the bands were entered back to front");
    for (const std::string &n : best->notes)
        r.lines.push_back(n);
    for (std::size_t i = 1; i < decoded->candidates.size(); ++i) {
        const BandCandidate &c = decoded->candidates[i];
        const std::string label = candidateLabel(c, best->scheme);
        if (!c.reading) {
            r.lines.push_back(std::format("{}: not valid ({})", label, c.reading.error().message));
        } else {
            const BandReading &o = *c.reading;
            r.lines.push_back(std::format("{}: {} {}, less likely", label,
                                          formatValue(o.value, unitFor(o.part), fo),
                                          formatTolerance(o.toleranceCentiPct, fo)));
        }
    }
    r.markings = join(markingsFor(best->value, best->part), w.dot);
    if (b.part == Part::Resistor) {
        if (const auto asL = decodeBands(*bands, Part::Inductor); asL && asL->best())
            r.hint = std::format("as an inductor: {}", formatValue(asL->best()->value, Unit::Henry, fo));
    }
    return r;
}

Result markingResult(const MarkingState &m, bool ascii)
{
    const FormatOptions fo{.ascii = ascii};
    const Words w = words(ascii);
    Result r;
    if (std::ranges::all_of(m.text, [](char c) { return c == ' '; })) {
        r.status = Result::Status::Empty;
        r.headline = "type a marking (472, 4K7, 01C, 104J) or a value (4.7k, 10uH)";
        return r;
    }
    const auto decoded = decodeMarking(m.text, m.part, fo);
    if (!decoded) {
        r.status = Result::Status::Invalid;
        r.headline = decoded.error();
        return r;
    }
    const MarkingReading &best = decoded->front();
    const Unit unit = unitFor(best.part);
    r.status = Result::Status::Ok;
    r.headline = formatValue(best.value, unit, fo);
    r.copy = formatValue(best.value, unit);
    if (best.tolerance) {
        r.headline += " " + formatTolerance(*best.tolerance, unit, fo);
        r.copy += " " + formatTolerance(*best.tolerance, unit);
    }
    if (best.ratedVolts) {
        r.headline += " " + formatValue(*best.ratedVolts, Unit::Volt, fo);
        r.copy += " " + formatValue(*best.ratedVolts, Unit::Volt);
    }
    r.how = best.scheme == "value" ? std::string(partName(best.part))
                                   : std::format("{} {}", partName(best.part), best.scheme);
    if (best.scheme.contains(partName(best.part)))
        r.how = best.scheme;
    if (!best.explanation.empty())
        r.how += ": " + best.explanation;

    if (best.tolerance && !best.tolerance->absolute && best.tolerance->symmetric() && !best.zeroOhm) {
        const auto [lo, hi] = toleranceRange(best.value, best.tolerance->plusCentiPct);
        r.range = std::format("{} {} {}", formatValue(lo, unit, fo), w.ellipsis, formatValue(hi, unit, fo));
        const ESeries want = seriesForTolerance(best.tolerance->plusCentiPct);
        r.seriesOk = inSeries(best.value, want);
        r.series = r.seriesOk ? std::format("{} {}", seriesName(want), w.check)
                              : std::format("not in {}", seriesName(want));
    } else if (!best.zeroOhm) {
        for (const ESeries e : kAllSeries) {
            if (inSeries(best.value, e)) {
                r.series = std::format("{} {}", seriesName(e), w.check);
                r.seriesOk = true;
                break;
            }
        }
        if (!r.seriesOk) {
            if (const auto near = nearestInSeries(best.value, ESeries::E24))
                r.series = std::format("not standard, nearest E24 {}", formatValue(*near, unit, fo));
        }
    }

    r.lines = best.notes;
    if (decoded->size() > 1) {
        std::vector<std::string> also;
        for (std::size_t i = 1; i < decoded->size(); ++i) {
            const MarkingReading &o = (*decoded)[i];
            also.push_back(std::format("{} {}", formatValue(o.value, unitFor(o.part), fo),
                                       o.part == best.part ? o.scheme : std::string(partName(o.part))));
        }
        r.lines.push_back("also: " + join(also, w.dot));
    }
    if (!best.zeroOhm) {
        std::vector<std::string> marks = markingsFor(best.value, best.part);
        std::erase_if(marks, [&](const std::string &mk) { return isSameMarking(m.text, mk); });
        r.markings = join(marks, w.dot);
    }

    if (best.zeroOhm) {
        r.bands = std::vector{Colour::Black};
    } else {
        std::optional<Colour> tol;
        if (best.tolerance && !best.tolerance->absolute && best.tolerance->symmetric()) {
            const int t = best.tolerance->plusCentiPct;
            if (best.part == Part::Inductor)
                tol = t == 500 ? std::optional(Colour::Gold) : (t == 1000 ? std::optional(Colour::Silver) : std::nullopt);
            else
                tol = toleranceColour(t);
        }
        r.bands = bandsFor(best.value, best.part, 4, tol);
    }
    r.bandsPart = best.part;
    return r;
}

} // namespace ncc::ui
