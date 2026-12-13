// SPDX-License-Identifier: MIT
#include "core/Bands.h"

#include <algorithm>
#include <array>
#include <format>

#include "core/ESeries.h"

namespace ncc {

namespace {

using enum BandRole;

constexpr std::array<BandRole, 3> kLayout3{Digit, Digit, Multiplier};
constexpr std::array<BandRole, 4> kLayout4{Digit, Digit, Multiplier, Tolerance};
constexpr std::array<BandRole, 5> kLayout5{Digit, Digit, Digit, Multiplier, Tolerance};
constexpr std::array<BandRole, 6> kLayout6{Digit, Digit, Digit, Multiplier, Tolerance, Tempco};

constexpr int kNoBandTolerance = 2000; // ±20 %

std::string roleError(Colour c, BandRole r)
{
    const auto name = info(c).name;
    switch (r) {
    case Digit:      return std::format("{} can't be a digit band", name);
    case Multiplier: return std::format("{} can't be a multiplier band", name);
    case Tolerance:  return std::format("{} isn't a tolerance colour", name);
    case Tempco:     return std::format("{} isn't a temperature-coefficient colour", name);
    }
    return {};
}

// Exponent offset of the part's base unit: Ω for resistors, µH for inductors.
int baseExp(Part p) noexcept
{
    return p == Part::Inductor ? -6 : 0;
}

std::expected<BandReading, BandError>
readAs(std::span<const Colour> seq, std::span<const BandRole> layout, Part part,
       bool reversed)
{
    const int n = static_cast<int>(seq.size());
    // Map a position in `seq` back to the band index the user entered.
    const auto entered = [&](int i) { return reversed ? n - 1 - i : i; };

    BandReading r;
    r.part = part;
    std::int64_t mantissa = 0;
    int digitCount = 0;
    int exp = 0;
    std::optional<int> tol;

    for (int i = 0; i < n; ++i) {
        const Colour c = seq[static_cast<std::size_t>(i)];
        const BandRole role = layout[static_cast<std::size_t>(i)];
        if (!colourValidFor(c, role))
            return std::unexpected(BandError{entered(i), roleError(c, role)});
        // Validity was checked above, so the value_or fallbacks are never used;
        // they keep every optional access locally checked.
        const ColourInfo &ci = info(c);
        switch (role) {
        case Digit:
            mantissa = mantissa * 10 + ci.digit.value_or(0);
            ++digitCount;
            break;
        case Multiplier:
            exp = ci.multiplierExp.value_or(0);
            break;
        case Tolerance:
            tol = ci.toleranceCentiPct;
            r.toleranceLetter = ci.toleranceLetter;
            r.toleranceImplied = (c == Colour::None);
            if (c == Colour::Grey || c == Colour::Yellow) {
                r.notes.push_back(std::format(
                    "{} = {} per IEC 60062:2016; parts made before 2016 may use "
                    "{} differently, so check the datasheet",
                    ci.name, formatTolerance(ci.toleranceCentiPct.value_or(0)), ci.name));
            }
            break;
        case Tempco:
            r.tempcoPpm = ci.tempcoPpm;
            break;
        }
    }

    if (!tol) {
        r.toleranceLetter = 'M';
        r.toleranceImplied = true;
    }
    if (r.toleranceImplied)
        r.notes.emplace_back("no tolerance band: ±20%");
    r.toleranceCentiPct = tol.value_or(kNoBandTolerance);

    // A leading black digit is legal arithmetic but never printed on a real
    // part; keep the reading, flag it, and let scoring push it down.
    if (digitCount > 0 && seq.front() == Colour::Black)
        r.notes.emplace_back("starts with a black (0) digit, which real parts don't do");

    r.value = makeValue(mantissa, exp + baseExp(part));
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
    if (seq.front() == Colour::Black)
        s -= 3;
    if (seq.back() == Colour::Gold || seq.back() == Colour::Silver)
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

std::string_view roleName(BandRole r) noexcept
{
    switch (r) {
    case Digit:      return "digit";
    case Multiplier: return "multiplier";
    case Tolerance:  return "tolerance";
    case Tempco:     return "temp. coefficient";
    }
    return {};
}

std::span<const BandRole> bandLayout(int bandCount) noexcept
{
    switch (bandCount) {
    case 3: return kLayout3;
    case 4: return kLayout4;
    case 5: return kLayout5;
    case 6: return kLayout6;
    default: return {};
    }
}

bool colourValidFor(Colour c, BandRole r) noexcept
{
    const ColourInfo &ci = info(c);
    switch (r) {
    case Digit:      return ci.digit.has_value();
    case Multiplier: return ci.multiplierExp.has_value() && c != Colour::None;
    case Tolerance:  return ci.toleranceCentiPct.has_value();
    case Tempco:     return ci.tempcoPpm.has_value();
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
            out.candidates.push_back({false, std::move(r), 0});
            return out;
        }
        return std::unexpected("a single band only means something as black: a zero-ohm link");
    }
    if (part == Part::Inductor && n == 6)
        return std::unexpected("6-band codes are only used on resistors");
    const auto layout = bandLayout(n);
    if (layout.empty())
        return std::unexpected(std::format(
            "{} bands: colour codes have 3, 4, 5 or 6 bands", n));

    std::vector<Colour> rev(bands.rbegin(), bands.rend());
    const bool symmetric = std::ranges::equal(bands, rev);

    for (const bool reversed : {false, true}) {
        if (reversed && symmetric)
            break; // the same reading again adds nothing
        const std::span<const Colour> seq = reversed ? std::span<const Colour>(rev) : bands;
        BandCandidate cand{reversed, readAs(seq, layout, part, reversed), 0};
        if (cand.reading)
            cand.score = score(*cand.reading, seq);
        out.candidates.push_back(std::move(cand));
    }

    // Valid before invalid, then by score; stable so the entered direction
    // wins ties.
    std::ranges::stable_sort(out.candidates, [](const BandCandidate &a, const BandCandidate &b) {
        if (a.reading.has_value() != b.reading.has_value())
            return a.reading.has_value();
        return a.score > b.score;
    });
    return out;
}

} // namespace ncc
