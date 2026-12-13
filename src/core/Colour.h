// SPDX-License-Identifier: MIT
#pragma once

// The IEC 60062:2016 colour code: what each band colour means in each band
// role. Pure data; no rendering (RGB lives in the UI themes).

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ncc {

enum class Colour : std::uint8_t {
    Black, Brown, Red, Orange, Yellow, Green, Blue, Violet, Grey, White,
    Gold, Silver, Pink,
    None, // "no band": only meaningful as a missing tolerance band (±20%)
};

inline constexpr int kColourCount = static_cast<int>(Colour::None) + 1;

struct ColourInfo {
    Colour           colour;
    std::string_view name;        // "violet"
    std::string_view code;        // IEC 60757 two-letter code: "VT"
    std::optional<int> digit;     // significant figure 0..9
    std::optional<int> multiplierExp; // multiplier = 10^exp (-3..9)
    // Tolerance in hundredths of a percent (±5 % == 500) and its letter code.
    std::optional<int> toleranceCentiPct;
    char             toleranceLetter; // '\0' when the colour has no tolerance
    std::optional<int> tempcoPpm; // temperature coefficient, ±ppm/K
};

[[nodiscard]] const ColourInfo &info(Colour c) noexcept;

// All colours in table order (black … white, gold, silver, pink, none).
[[nodiscard]] const std::array<Colour, kColourCount> &allColours() noexcept;

// Parse a colour from a full name, common alias (gray, purple) or IEC 60757
// code (case-insensitive). Returns nullopt for anything else.
[[nodiscard]] std::optional<Colour> parseColour(std::string_view text) noexcept;

// For abbreviations that charts disagree on ("gr", "bl"), a hint naming the
// candidates, e.g. "green (GN) or grey (GY)". nullopt otherwise.
[[nodiscard]] std::optional<std::string_view> ambiguousColourHint(std::string_view text) noexcept;

// The colour whose significant figure is `digit` (0..9).
[[nodiscard]] std::optional<Colour> colourForDigit(int digit) noexcept;

} // namespace ncc
