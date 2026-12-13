// SPDX-License-Identifier: MIT
#pragma once

// Printed markings and typed values (docs/ux.md §2.2, §4).
//
// decodeMarking() returns every plausible reading of a marking, best first:
// "472" is a 4.7 kΩ resistor code, but also a 4.7 nF capacitor code and a
// 4.7 mH inductor code. Sources for each scheme are cited in Marking.cpp.

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Bands.h"
#include "core/Value.h"

namespace ncc {

// A tolerance: symmetric or asymmetric percent, or an absolute amount
// (small capacitors: ±0.25 pF).
struct Tolerance {
    char  letter = '\0';
    int   minusCentiPct = 0;     // −20 % == 2000
    int   plusCentiPct = 0;      // +80 % == 8000
    std::optional<Value> absolute; // in base units (F), instead of percent

    [[nodiscard]] bool symmetric() const noexcept { return minusCentiPct == plusCentiPct; }
};

// "±5%", "+80/−20%", "±0.25 pF".
[[nodiscard]] std::string formatTolerance(const Tolerance &t, Unit u, FormatOptions opt = {});

// The IEC 60062 tolerance letter for this part and value. For capacitors
// under 10 pF, C/D/F/G are absolute (pF) tolerances. nullopt if the letter
// has no (unambiguous) meaning for this part.
[[nodiscard]] std::optional<Tolerance> toleranceForLetter(char letter, Part part, Value value);

struct MarkingReading {
    Part        part = Part::Resistor;
    Value       value;                 // in Ω, H or F
    std::string scheme;                // "3-digit code", "EIA-96 code", "letter code", "value"
    std::string explanation;           // "47 × 10² Ω", "01 = 100, C = ×100"
    std::optional<Tolerance> tolerance;
    std::optional<Value> ratedVolts;   // capacitors: from an EIA voltage code or "50V"
    bool        zeroOhm = false;
    std::vector<std::string> notes;
};

// Decode a printed marking or a typed value. `part` restricts the readings to
// one part type; otherwise all plausible ones are returned, best first.
// Fails when nothing reads the text at all.
[[nodiscard]] std::expected<std::vector<MarkingReading>, std::string>
decodeMarking(std::string_view text, std::optional<Part> part = std::nullopt,
              FormatOptions opt = {});

// Other ways the same value is marked, e.g. 4.7 kΩ → {"4K7", "472", "4701"};
// 10 kΩ → {"10K", "103", "1002", "01C"}; 100 nF → {"100n", "104"}.
[[nodiscard]] std::vector<std::string> markingsFor(Value v, Part part);

// Is `marking` just what the user typed (ignoring case, spaces and a
// trailing tolerance letter)? Used to keep "same value:" lists from
// repeating the input: "4K7J" already is "4K7".
[[nodiscard]] bool isSameMarking(std::string_view typed, std::string_view marking);

// The colour bands for a value: 4-band (2 digits) when the value allows it
// and `bandCount` is 4, else 5-band (3 digits). The tolerance band is added
// when `tolerance` names a colour; nullopt if the value can't be banded.
[[nodiscard]] std::optional<std::vector<Colour>>
bandsFor(Value v, Part part, int bandCount, std::optional<Colour> tolerance = std::nullopt);

// The tolerance band colour for a symmetric tolerance, if one exists.
[[nodiscard]] std::optional<Colour> toleranceColour(int centiPct) noexcept;

} // namespace ncc
