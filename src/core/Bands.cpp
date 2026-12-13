// SPDX-License-Identifier: MIT
#include "core/Bands.h"

#include <algorithm>
#include <array>
#include <format>

#include "core/ESeries.h"

// Sources:
//   IEC 60062:2016 table 1 (resistors), see Colour.cpp.
//   EIA inductor code: Bourns "Color Code Marking (EIA STD)" (series 5300,
//     77F, 78F, 79F, 8230): multiplier silver ×0.01, gold ×0.1, black–orange
//     ×1–×1000; tolerance silver ±10 %, gold ±5 %. Common EIA charts add
//     yellow ×10000 and black ±20 %; no band = ±20 %.
//   MIL-PRF-15305 §3.22.3 and table II (also Bourns "Color Code Marking (MIL
//     STD)"): wide silver identifier; of the three value bands, gold in the
//     first or second is the decimal point (values < 10 µH), otherwise
//     digit, digit, multiplier (black–orange); tolerance brown 1 %, red 2 %,
//     orange 3 %, gold 5 %, silver 10 %, none (body colour) 20 %.

namespace ncc {

namespace {

using enum BandRole;

constexpr std::array<BandRole, 3> kIec3{Digit, Digit, Multiplier};
constexpr std::array<BandRole, 4> kIec4{Digit, Digit, Multiplier, Tolerance};
constexpr std::array<BandRole, 5> kIec5{Digit, Digit, Digit, Multiplier, Tolerance};
constexpr std::array<BandRole, 6> kIec6{Digit, Digit, Digit, Multiplier, Tolerance, Tempco};
constexpr std::array<BandRole, 4> kMil4{Identifier, DigitOrPoint, DigitOrPoint, DigitOrPoint};
constexpr std::array<BandRole, 5> kMil5{Identifier, DigitOrPoint, DigitOrPoint, DigitOrPoint, Tolerance};

constexpr int kNoBandTolerance = 2000; // ±20 %

char letterForTolerance(int centiPct) noexcept
{
    switch (centiPct) {
    case 100:  return 'F';
    case 200:  return 'G';
    case 300:  return 'H';
    case 500:  return 'J';
    case 1000: return 'K';
    case 2000: return 'M';
    default:   return '\0';
    }
}

std::string roleError(Colour c, BandRole r, BandScheme s)
{
    const auto name = info(c).name;
    switch (r) {
    case Digit:
        return std::format("{} can't be a digit band", name);
    case DigitOrPoint:
        return std::format("{} can't be a value band (digits, or gold as the decimal point)", name);
    case Multiplier:
        if (s == BandScheme::Mil15305)
            return std::format("{} isn't a MIL multiplier (black … orange)", name);
        if (s == BandScheme::EiaInductor)
            return std::format("{} can't be an inductor multiplier band", name);
        return std::format("{} can't be a multiplier band", name);
    case Tolerance:
        if (s == BandScheme::Mil15305)
            return std::format("{} isn't a MIL-PRF-15305 tolerance colour", name);
        if (s == BandScheme::EiaInductor)
            return std::format("{} isn't an inductor tolerance colour", name);
        return std::format("{} isn't a tolerance colour", name);
    case Tempco:
        return std::format("{} isn't a temperature-coefficient colour", name);
    case Identifier:
        return std::format("{} can't be the MIL identifier (a wide silver band)", name);
    }
    return {};
}

struct ReadContext {
    std::span<const Colour> seq;
    std::span<const BandRole> layout;
    Part part;
    BandScheme scheme;
    bool reversed;
};

std::expected<BandReading, BandError> readAs(const ReadContext &ctx)
{
    const int n = static_cast<int>(ctx.seq.size());
    const auto entered = [&](int i) { return ctx.reversed ? n - 1 - i : i; };
    const auto fail = [&](int i, std::string msg) {
        return std::unexpected(BandError{.band = entered(i), .message = std::move(msg)});
    };

    BandReading r;
    r.part = ctx.part;
    r.scheme = ctx.scheme;
    std::int64_t mantissa = 0;
    int exp = 0;
    std::optional<int> tol;
    std::optional<Colour> firstDigit;
    int firstDigitAt = 0; // index in seq, for the all-black error
    std::vector<std::pair<int, Colour>> milValue; // (index in seq, colour)

    for (int i = 0; i < n; ++i) {
        const Colour c = ctx.seq[static_cast<std::size_t>(i)];
        const BandRole role = ctx.layout[static_cast<std::size_t>(i)];
        if (!colourValidFor(c, role, ctx.scheme))
            return fail(i, roleError(c, role, ctx.scheme));
        // Validity was checked above, so the value_or fallbacks are never
        // used; they keep every optional access locally checked.
        const ColourInfo &ci = info(c);
        switch (role) {
        case Digit:
            if (!firstDigit) {
                firstDigit = c;
                firstDigitAt = i;
            }
            mantissa = mantissa * 10 + ci.digit.value_or(0);
            break;
        case Multiplier:
            exp = multiplierExp(c, ctx.scheme).value_or(0);
            break;
        case Tolerance:
            tol = toleranceCentiPct(c, ctx.scheme);
            r.toleranceLetter = ctx.scheme == BandScheme::Iec60062
                ? ci.toleranceLetter
                : letterForTolerance(tol.value_or(0));
            r.toleranceImplied = (c == Colour::None);
            if (ctx.scheme == BandScheme::Iec60062 && (c == Colour::Grey || c == Colour::Yellow)) {
                r.notes.push_back(std::format(
                    "{} = {} per IEC 60062:2016; parts made before 2016 may use "
                    "{} differently, so check the datasheet",
                    ci.name, formatTolerance(tol.value_or(0)), ci.name));
            }
            break;
        case Tempco:
            r.tempcoPpm = ci.tempcoPpm;
            break;
        case Identifier:
            break;
        case DigitOrPoint:
            milValue.emplace_back(i, c);
            break;
        }
    }

    if (ctx.scheme == BandScheme::Mil15305) {
        // Three value bands: gold in the 1st or 2nd is the decimal point.
        const auto gold = std::ranges::count(milValue, Colour::Gold, &std::pair<int, Colour>::second);
        if (gold > 1)
            return fail(milValue[1].first, "only one value band can be the gold decimal point");
        const auto colourAt = [&](std::size_t k) { return milValue[k].second; };
        const auto digitAt = [&](std::size_t k) { return info(colourAt(k)).digit.value_or(0); };
        if (colourAt(2) == Colour::Gold)
            return fail(milValue[2].first,
                        "gold is only a decimal point in the first or second value band");
        if (colourAt(0) == Colour::Gold) {          // .d1d2
            mantissa = digitAt(1) * 10 + digitAt(2);
            exp = -2;
            firstDigit = colourAt(1);
        } else if (colourAt(1) == Colour::Gold) {   // d1.d2
            mantissa = digitAt(0) * 10 + digitAt(2);
            exp = -1;
            firstDigit = colourAt(0);
        } else {                                    // d1 d2 × multiplier
            const auto m = multiplierExp(colourAt(2), BandScheme::Mil15305);
            if (!m)
                return fail(milValue[2].first, roleError(colourAt(2), Multiplier, BandScheme::Mil15305));
            mantissa = digitAt(0) * 10 + digitAt(1);
            exp = *m;
            firstDigit = colourAt(0);
        }
        firstDigitAt = milValue[colourAt(0) == Colour::Gold ? 1 : 0].first;
        r.notes.emplace_back("MIL-PRF-15305 code (wide silver identifier band)");
    } else if (ctx.scheme == BandScheme::EiaInductor) {
        r.notes.emplace_back("EIA inductor code (value in µH); some makers use their "
                             "own variants, so check the datasheet");
    }

    if (!tol) {
        r.toleranceLetter = 'M';
        r.toleranceImplied = true;
    }
    if (r.toleranceImplied)
        r.notes.emplace_back("no tolerance band: ±20%");
    r.toleranceCentiPct = tol.value_or(kNoBandTolerance);

    // All-black value bands give 0, which no part with a tolerance band is
    // marked as: a zero-ohm link is a single black band.
    if (mantissa == 0)
        return fail(firstDigitAt, "the value bands are all black (0), which isn't a value");

    // A leading black digit is legal arithmetic but never printed on a real
    // part; keep the reading, flag it, and let scoring push it down.
    if (firstDigit == Colour::Black && mantissa != 0)
        r.notes.emplace_back("starts with a black (0) digit, which real parts don't do");

    const int baseExp = ctx.part == Part::Inductor ? -6 : 0; // µH
    r.value = makeValue(mantissa, exp + baseExp);
    r.series = seriesMembership(r.value);
    r.inExpectedSeries = inSeries(r.value, seriesForTolerance(r.toleranceCentiPct));
    return r;
}

int score(const BandReading &r, std::span<const Colour> seq)
{
    int s = 0;
    if (r.inExpectedSeries)
        s += 4;
    else if (r.series != 0)
        s += 2;
    if (std::ranges::any_of(r.notes, [](const std::string &n) { return n.starts_with("starts with a black"); }))
        s -= 3;
    if (r.scheme == BandScheme::Mil15305)
        s += 3; // the identifier band is strong evidence
    else if (seq.back() == Colour::Gold || seq.back() == Colour::Silver)
        s += 1;
    return s;
}

} // namespace

std::string_view partName(Part p) noexcept
{
    switch (p) {
    case Part::Resistor:  return "resistor";
    case Part::Inductor:  return "inductor";
    case Part::Capacitor: return "capacitor";
    }
    return {};
}

Unit unitFor(Part p) noexcept
{
    switch (p) {
    case Part::Resistor:  return Unit::Ohm;
    case Part::Inductor:  return Unit::Henry;
    case Part::Capacitor: return Unit::Farad;
    }
    return Unit::Ohm;
}

std::string_view schemeName(BandScheme s) noexcept
{
    switch (s) {
    case BandScheme::Iec60062:    return "IEC 60062";
    case BandScheme::EiaInductor: return "EIA inductor code";
    case BandScheme::Mil15305:    return "MIL-PRF-15305";
    }
    return {};
}

std::string_view roleName(BandRole r) noexcept
{
    switch (r) {
    case Digit:        return "digit";
    case Multiplier:   return "multiplier";
    case Tolerance:    return "tolerance";
    case Tempco:       return "temp. coefficient";
    case Identifier:   return "MIL identifier";
    case DigitOrPoint: return "digit or point";
    }
    return {};
}

std::span<const BandRole> bandLayout(BandScheme s, int bandCount) noexcept
{
    switch (s) {
    case BandScheme::Iec60062:
        switch (bandCount) {
        case 3: return kIec3;
        case 4: return kIec4;
        case 5: return kIec5;
        case 6: return kIec6;
        default: return {};
        }
    case BandScheme::EiaInductor:
        switch (bandCount) {
        case 3: return kIec3;
        case 4: return kIec4;
        default: return {};
        }
    case BandScheme::Mil15305:
        switch (bandCount) {
        case 4: return kMil4;
        case 5: return kMil5;
        default: return {};
        }
    }
    return {};
}

std::optional<int> multiplierExp(Colour c, BandScheme s) noexcept
{
    switch (s) {
    case BandScheme::Iec60062:
        return c == Colour::None ? std::nullopt : info(c).multiplierExp;
    case BandScheme::EiaInductor:
        switch (c) {
        case Colour::Silver: return -2;
        case Colour::Gold:   return -1;
        case Colour::Black:  return 0;
        case Colour::Brown:  return 1;
        case Colour::Red:    return 2;
        case Colour::Orange: return 3;
        case Colour::Yellow: return 4;
        default:             return std::nullopt;
        }
    case BandScheme::Mil15305:
        switch (c) {
        case Colour::Black:  return 0;
        case Colour::Brown:  return 1;
        case Colour::Red:    return 2;
        case Colour::Orange: return 3;
        default:             return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<int> toleranceCentiPct(Colour c, BandScheme s) noexcept
{
    switch (s) {
    case BandScheme::Iec60062:
        return info(c).toleranceCentiPct;
    case BandScheme::EiaInductor:
        switch (c) {
        case Colour::Gold:   return 500;
        case Colour::Silver: return 1000;
        case Colour::Black:
        case Colour::None:   return 2000;
        default:             return std::nullopt;
        }
    case BandScheme::Mil15305:
        switch (c) {
        case Colour::Brown:  return 100;
        case Colour::Red:    return 200;
        case Colour::Orange: return 300;
        case Colour::Gold:   return 500;
        case Colour::Silver: return 1000;
        case Colour::None:   return 2000;
        default:             return std::nullopt;
        }
    }
    return std::nullopt;
}

bool colourValidFor(Colour c, BandRole r, BandScheme s) noexcept
{
    const ColourInfo &ci = info(c);
    switch (r) {
    case Digit:        return ci.digit.has_value();
    case DigitOrPoint: return ci.digit.has_value() || c == Colour::Gold;
    case Multiplier:   return multiplierExp(c, s).has_value();
    case Tolerance:    return toleranceCentiPct(c, s).has_value();
    case Tempco:       return s == BandScheme::Iec60062 && ci.tempcoPpm.has_value();
    case Identifier:   return c == Colour::Silver;
    }
    return false;
}

std::expected<BandDecode, std::string>
decodeBands(std::span<const Colour> bands, Part part)
{
    if (part == Part::Capacitor)
        return std::unexpected("capacitor colour codes aren't supported yet");

    const int n = static_cast<int>(bands.size());
    BandDecode out;

    // Zero-ohm link: a single black band.
    if (n == 1) {
        if (part == Part::Resistor && bands.front() == Colour::Black) {
            BandReading r;
            r.part = part;
            r.zeroOhm = true;
            r.notes.emplace_back("zero-ohm link (a wire jumper in a resistor body)");
            out.candidates.push_back({.reversed = false, .scheme = BandScheme::Iec60062,
                                      .reading = std::move(r), .score = 0});
            return out;
        }
        return std::unexpected("a single band only means something as black: a zero-ohm link");
    }

    std::vector<BandScheme> schemes;
    if (part == Part::Resistor) {
        if (bandLayout(BandScheme::Iec60062, n).empty())
            return std::unexpected(std::format("{} bands: resistor colour codes have 3, 4, 5 or 6 bands", n));
        schemes.push_back(BandScheme::Iec60062);
    } else {
        if (!bandLayout(BandScheme::EiaInductor, n).empty())
            schemes.push_back(BandScheme::EiaInductor);
        if (!bandLayout(BandScheme::Mil15305, n).empty())
            schemes.push_back(BandScheme::Mil15305);
        if (schemes.empty())
            return std::unexpected(std::format(
                "{} bands: inductor colour codes have 3 or 4 bands, or 4–5 starting with "
                "a wide silver MIL band", n));
    }

    const std::vector<Colour> rev(bands.rbegin(), bands.rend());
    const bool symmetric = std::ranges::equal(bands, rev);

    for (const BandScheme scheme : schemes) {
        for (const bool reversed : {false, true}) {
            if (reversed && symmetric)
                break; // the same reading again adds nothing
            const std::span<const Colour> seq = reversed ? std::span<const Colour>(rev) : bands;
            // Only consider MIL where the identifier position actually is silver;
            // otherwise every inductor would list two pointless MIL failures.
            if (scheme == BandScheme::Mil15305 && seq.front() != Colour::Silver)
                continue;
            const ReadContext ctx{.seq = seq, .layout = bandLayout(scheme, n), .part = part,
                                  .scheme = scheme, .reversed = reversed};
            BandCandidate cand{.reversed = reversed, .scheme = scheme, .reading = readAs(ctx), .score = 0};
            if (cand.reading)
                cand.score = score(*cand.reading, seq);
            out.candidates.push_back(std::move(cand));
        }
    }

    // Valid before invalid, then by score; stable so earlier schemes and the
    // entered direction win ties.
    std::ranges::stable_sort(out.candidates, [](const BandCandidate &a, const BandCandidate &b) {
        if (a.reading.has_value() != b.reading.has_value())
            return a.reading.has_value();
        return a.score > b.score;
    });
    return out;
}

} // namespace ncc
