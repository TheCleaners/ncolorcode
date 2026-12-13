// SPDX-License-Identifier: MIT
#include "core/ESeries.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ncc {

namespace {

constexpr std::array<int, 6> kE6{10, 15, 22, 33, 47, 68};
constexpr std::array<int, 12> kE12{10, 12, 15, 18, 22, 27, 33, 39, 47, 56, 68, 82};
// E24 keeps its historical values (27, 30, 33 … 82), which differ from the
// 10^(i/24) formula; IEC 60063 fixes them.
constexpr std::array<int, 24> kE24{10, 11, 12, 13, 15, 16, 18, 20, 22, 24, 27, 30,
                                   33, 36, 39, 43, 47, 51, 56, 62, 68, 75, 82, 91};

// E192 = round(100 × 10^(i/192)), except index 185 which IEC 60063 fixes at
// 920 (the formula gives 919). E96 and E48 are every 2nd / 4th E192 value.
constexpr std::array<int, 192> kE192{
    100, 101, 102, 104, 105, 106, 107, 109, 110, 111, 113, 114, 115, 117, 118, 120,
    121, 123, 124, 126, 127, 129, 130, 132, 133, 135, 137, 138, 140, 142, 143, 145,
    147, 149, 150, 152, 154, 156, 158, 160, 162, 164, 165, 167, 169, 172, 174, 176,
    178, 180, 182, 184, 187, 189, 191, 193, 196, 198, 200, 203, 205, 208, 210, 213,
    215, 218, 221, 223, 226, 229, 232, 234, 237, 240, 243, 246, 249, 252, 255, 258,
    261, 264, 267, 271, 274, 277, 280, 284, 287, 291, 294, 298, 301, 305, 309, 312,
    316, 320, 324, 328, 332, 336, 340, 344, 348, 352, 357, 361, 365, 370, 374, 379,
    383, 388, 392, 397, 402, 407, 412, 417, 422, 427, 432, 437, 442, 448, 453, 459,
    464, 470, 475, 481, 487, 493, 499, 505, 511, 517, 523, 530, 536, 542, 549, 556,
    562, 569, 576, 583, 590, 597, 604, 612, 619, 626, 634, 642, 649, 657, 665, 673,
    681, 690, 698, 706, 715, 723, 732, 741, 750, 759, 768, 777, 787, 796, 806, 816,
    825, 835, 845, 856, 866, 876, 887, 898, 909, 920, 931, 942, 953, 965, 976, 988,
};

template <std::size_t N, std::size_t Stride>
constexpr std::array<int, N> strided()
{
    std::array<int, N> out{};
    for (std::size_t i = 0; i < N; ++i)
        out.at(i) = kE192.at(i * Stride);
    return out;
}

constexpr std::array<int, 96> kE96 = strided<96, 2>();
constexpr std::array<int, 48> kE48 = strided<48, 4>();

// Express `v` with exactly `digits` significant digits (value = m × 10^e,
// 10^(digits-1) ≤ m < 10^digits). nullopt if that would drop non-zero digits.
std::optional<int> mantissaWithDigits(Value v, int digits) noexcept
{
    if (v.mantissa <= 0)
        return std::nullopt;
    const int have = significantDigits(v);
    if (have > digits)
        return std::nullopt;
    std::int64_t m = v.mantissa;
    for (int i = have; i < digits; ++i)
        m *= 10;
    return static_cast<int>(m);
}

int digitsFor(ESeries s) noexcept
{
    return s <= ESeries::E24 ? 2 : 3;
}

} // namespace

std::string_view seriesName(ESeries s) noexcept
{
    switch (s) {
    case ESeries::E6:   return "E6";
    case ESeries::E12:  return "E12";
    case ESeries::E24:  return "E24";
    case ESeries::E48:  return "E48";
    case ESeries::E96:  return "E96";
    case ESeries::E192: return "E192";
    }
    return {};
}

std::span<const int> seriesValues(ESeries s) noexcept
{
    switch (s) {
    case ESeries::E6:   return kE6;
    case ESeries::E12:  return kE12;
    case ESeries::E24:  return kE24;
    case ESeries::E48:  return kE48;
    case ESeries::E96:  return kE96;
    case ESeries::E192: return kE192;
    }
    return {};
}

bool inSeries(Value v, ESeries s) noexcept
{
    const auto m = mantissaWithDigits(v, digitsFor(s));
    if (!m)
        return false;
    const auto vals = seriesValues(s);
    return std::ranges::binary_search(vals, *m);
}

unsigned seriesMembership(Value v) noexcept
{
    unsigned mask = 0;
    for (std::size_t i = 0; i < kAllSeries.size(); ++i) {
        if (inSeries(v, kAllSeries.at(i)))
            mask |= 1U << i;
    }
    return mask;
}

ESeries seriesForTolerance(int centiPct) noexcept
{
    if (centiPct >= 2000) return ESeries::E6;
    if (centiPct >= 1000) return ESeries::E12;
    if (centiPct >= 500)  return ESeries::E24;
    if (centiPct >= 200)  return ESeries::E48;
    if (centiPct >= 100)  return ESeries::E96;
    return ESeries::E192;
}

std::optional<Value> nearestInSeries(Value v, ESeries s)
{
    if (v.mantissa <= 0)
        return std::nullopt;
    const double x = toDouble(v);
    const int digits = digitsFor(s);
    // Decade such that x / 10^decade lies in [10^(digits-1), 10^digits).
    const int decade = static_cast<int>(std::floor(std::log10(x))) - (digits - 1);

    // Candidates: every member of this decade plus the first of the next.
    Value best{};
    double bestDist = 0.0;
    bool have = false;
    const auto consider = [&](int m, int e) {
        const Value c = makeValue(m, e);
        const double d = std::abs(std::log(toDouble(c) / x));
        if (!have || d < bestDist) {
            best = c;
            bestDist = d;
            have = true;
        }
    };
    for (const int m : seriesValues(s))
        consider(m, decade);
    consider(seriesValues(s).front(), decade + 1);
    return best;
}

} // namespace ncc
