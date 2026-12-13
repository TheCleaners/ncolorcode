// SPDX-License-Identifier: MIT
#include "core/Colour.h"

#include <algorithm>
#include <cctype>

namespace ncc {

namespace {

using std::nullopt;

// IEC 60062:2016, table 1 (resistor colour code). Tolerances are in
// hundredths of a percent so every entry is exact (±0.01 % == 1).
// Pre-2016 parts may use grey for ±0.05 % and yellow as a gold substitute;
// the decoder reports that as a note rather than changing this table.
constexpr std::array<ColourInfo, kColourCount> kTable{{
    {Colour::Black,  "black",  "BK", 0, 0,  nullopt, '\0', 250},
    {Colour::Brown,  "brown",  "BN", 1, 1,  100,     'F',  100},
    {Colour::Red,    "red",    "RD", 2, 2,  200,     'G',  50},
    {Colour::Orange, "orange", "OG", 3, 3,  5,       'W',  15},
    {Colour::Yellow, "yellow", "YE", 4, 4,  2,       'P',  25},
    {Colour::Green,  "green",  "GN", 5, 5,  50,      'D',  20},
    {Colour::Blue,   "blue",   "BU", 6, 6,  25,      'C',  10},
    {Colour::Violet, "violet", "VT", 7, 7,  10,      'B',  5},
    {Colour::Grey,   "grey",   "GY", 8, 8,  1,       'L',  1},
    {Colour::White,  "white",  "WH", 9, 9,  nullopt, '\0', nullopt},
    {Colour::Gold,   "gold",   "GD", nullopt, -1, 500,  'J', nullopt},
    {Colour::Silver, "silver", "SR", nullopt, -2, 1000, 'K', nullopt},
    {Colour::Pink,   "pink",   "PK", nullopt, -3, nullopt, '\0', nullopt},
    {Colour::None,   "none",   "--", nullopt, nullopt, 2000, 'M', nullopt},
}};

constexpr std::array<Colour, kColourCount> kAll{
    Colour::Black, Colour::Brown, Colour::Red, Colour::Orange, Colour::Yellow,
    Colour::Green, Colour::Blue, Colour::Violet, Colour::Grey, Colour::White,
    Colour::Gold, Colour::Silver, Colour::Pink, Colour::None,
};

struct Alias {
    std::string_view text;
    Colour           colour;
};

// Spellings people actually type, beyond the names and IEC codes in kTable.
// Deliberately absent: ambiguous abbreviations such as "gr" (green or grey?)
// and "bl" (black or blue?); guessing would violate docs/ux.md §1.3.
constexpr std::array<Alias, 4> kAliases{{
    {"gray", Colour::Grey},
    {"purple", Colour::Violet},
    {"vi", Colour::Violet},   // older DIN-style abbreviation
    {"no", Colour::None},
}};

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept
{
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x))
            == std::tolower(static_cast<unsigned char>(y));
    });
}

} // namespace

const ColourInfo &info(Colour c) noexcept
{
    return kTable.at(static_cast<std::size_t>(c));
}

const std::array<Colour, kColourCount> &allColours() noexcept
{
    return kAll;
}

std::optional<Colour> parseColour(std::string_view text) noexcept
{
    for (const ColourInfo &ci : kTable) {
        if (equalsIgnoreCase(text, ci.name) || equalsIgnoreCase(text, ci.code))
            return ci.colour;
    }
    for (const Alias &a : kAliases) {
        if (equalsIgnoreCase(text, a.text))
            return a.colour;
    }
    return std::nullopt;
}

std::optional<std::string_view> ambiguousColourHint(std::string_view text) noexcept
{
    if (equalsIgnoreCase(text, "gr"))
        return "green (GN) or grey (GY)";
    if (equalsIgnoreCase(text, "bl"))
        return "black (BK) or blue (BU)";
    return std::nullopt;
}

std::optional<Colour> colourForDigit(int digit) noexcept
{
    if (digit < 0 || digit > 9)
        return std::nullopt;
    return kAll.at(static_cast<std::size_t>(digit));
}

} // namespace ncc
