// SPDX-License-Identifier: MIT
#pragma once

// Colour-band decoding for resistors and inductors (docs/ux.md §2.1, §3).
//
// Three schemes, each with its own colour table:
//   Iec60062     resistors (IEC 60062:2016)
//   EiaInductor  inductors, value in µH: digit, digit, multiplier, tolerance
//                (EIA convention; Bourns series 5300/77F/78F/79F/8230)
//   Mil15305     MIL-PRF-15305 coils: wide silver identifier, three value
//                bands where gold in band 1 or 2 is a decimal point, tolerance
//
// decodeBands() tries every plausible reading of a band sequence (schemes ×
// both reading directions) and returns them ranked, valid readings first.
// Invalid readings are kept with the reason, so the UI can say
// "reversed: not valid (gold can't be a digit band)".

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/Colour.h"
#include "core/Value.h"

namespace ncc {

enum class Part : std::uint8_t { Resistor, Inductor, Capacitor };

[[nodiscard]] std::string_view partName(Part p) noexcept;
[[nodiscard]] Unit unitFor(Part p) noexcept;

enum class BandScheme : std::uint8_t { Iec60062, EiaInductor, Mil15305 };

[[nodiscard]] std::string_view schemeName(BandScheme s) noexcept;

enum class BandRole : std::uint8_t {
    Digit,        // significant figure
    Multiplier,
    Tolerance,
    Tempco,
    Identifier,   // MIL: the wide silver band
    DigitOrPoint, // MIL: significant figure, or gold = decimal point
};

[[nodiscard]] std::string_view roleName(BandRole r) noexcept;

// The role of each band for a scheme and band count; empty when that count
// isn't defined for the scheme. Iec60062: 3–6; EiaInductor: 3–4;
// Mil15305: 4 (no tolerance band, ±20 %) or 5.
[[nodiscard]] std::span<const BandRole> bandLayout(BandScheme s, int bandCount) noexcept;

// Can this colour appear in this role, in this scheme? (Drives the palette.)
[[nodiscard]] bool colourValidFor(Colour c, BandRole r, BandScheme s) noexcept;

// Scheme-specific meanings (nullopt when the colour has none in that role).
[[nodiscard]] std::optional<int> multiplierExp(Colour c, BandScheme s) noexcept;
[[nodiscard]] std::optional<int> toleranceCentiPct(Colour c, BandScheme s) noexcept;

struct BandReading {
    Part        part = Part::Resistor;
    BandScheme  scheme = BandScheme::Iec60062;
    Value       value;                 // in Ω or H
    int         toleranceCentiPct = 0; // ±5 % == 500
    char        toleranceLetter = '\0';
    bool        toleranceImplied = false; // no tolerance band: ±20 %
    std::optional<int> tempcoPpm;
    bool        zeroOhm = false;       // single black band
    unsigned    series = 0;            // seriesMembership(value)
    bool        inExpectedSeries = false; // member of seriesForTolerance()
    std::vector<std::string> notes;    // shown as-is under the result
};

struct BandError {
    int         band = 0;              // 0-based, in the order the user entered
    std::string message;               // "gold can't be a digit band"
};

struct BandCandidate {
    bool       reversed = false;       // read from the other end
    BandScheme scheme = BandScheme::Iec60062;
    std::expected<BandReading, BandError> reading;
    int        score = 0;              // higher is more plausible (valid only)
};

struct BandDecode {
    std::vector<BandCandidate> candidates; // best first; invalid ones last

    [[nodiscard]] const BandReading *best() const noexcept
    {
        return (!candidates.empty() && candidates.front().reading)
            ? &*candidates.front().reading
            : nullptr;
    }
};

// Decode a complete band sequence as entered (band 1 first). Fails outright
// (no candidates) when the band count can't be decoded at all.
[[nodiscard]] std::expected<BandDecode, std::string>
decodeBands(std::span<const Colour> bands, Part part);

} // namespace ncc
