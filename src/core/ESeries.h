// SPDX-License-Identifier: MIT
#pragma once

// IEC 60063 preferred-number series (E6 … E192).

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "core/Value.h"

namespace ncc {

enum class ESeries : std::uint8_t { E6, E12, E24, E48, E96, E192 };

inline constexpr std::array<ESeries, 6> kAllSeries{
    ESeries::E6, ESeries::E12, ESeries::E24, ESeries::E48, ESeries::E96, ESeries::E192};

[[nodiscard]] std::string_view seriesName(ESeries s) noexcept;

// The series' values for one decade as integer mantissas: 2 digits for
// E6–E24 (10 … 82), 3 digits for E48–E192 (100 … 988).
[[nodiscard]] std::span<const int> seriesValues(ESeries s) noexcept;

// True if `v` (any decade) is a member of the series.
[[nodiscard]] bool inSeries(Value v, ESeries s) noexcept;

// Bitmask of the series that contain `v` (bit i == kAllSeries[i]).
[[nodiscard]] unsigned seriesMembership(Value v) noexcept;

// The series a part of this tolerance is normally drawn from:
// ≥20 % → E6, 10 % → E12, 5 % → E24, 2 % → E48, 1 % → E96, tighter → E192.
[[nodiscard]] ESeries seriesForTolerance(int centiPct) noexcept;

// Nearest member of the series to `v`, by ratio (log distance). nullopt for
// zero or negative values.
[[nodiscard]] std::optional<Value> nearestInSeries(Value v, ESeries s);

} // namespace ncc
