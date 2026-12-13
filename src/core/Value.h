// SPDX-License-Identifier: MIT
#pragma once

// Exact decimal component values and their SI formatting.
//
// Colour codes and printed markings are decimal by construction (digits ×
// 10^n), so values are kept as mantissa × 10^exp rather than double. That
// makes formatting exact ("4.7 kΩ", never "4.699999 kΩ") and E-series checks
// exact comparisons.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace ncc {

enum class Unit : std::uint8_t { Ohm, Henry, Farad, Volt };

struct Value {
    std::int64_t mantissa = 0; // normalised: no trailing zeros (0 => exp10 0)
    int          exp10    = 0;

    friend bool operator==(const Value &, const Value &) = default;
};

// Build a normalised value (strips trailing zeros from the mantissa).
[[nodiscard]] Value makeValue(std::int64_t mantissa, int exp10) noexcept;

[[nodiscard]] double toDouble(Value v) noexcept;

// Round a double to `sigDigits` significant digits as an exact Value.
[[nodiscard]] Value fromDouble(double x, int sigDigits);

// The ±tolerance range of `v`, exactly: v × (1 ∓ centiPct / 10000).
// centiPct is in hundredths of a percent (±5 % == 500).
[[nodiscard]] std::pair<Value, Value> toleranceRange(Value v, int centiPct) noexcept;

// Number of significant digits in the mantissa (0 for zero).
[[nodiscard]] int significantDigits(Value v) noexcept;

struct FormatOptions {
    bool ascii = false; // "u" for µ, "ohm" for Ω
};

[[nodiscard]] std::string_view unitSymbol(Unit u, FormatOptions opt = {}) noexcept;

// "4.7 kΩ", "100 nF", "0.47 Ω", "0 Ω": an SI prefix so the number is in
// [1, 1000), as many decimals as the value has and no trailing zeros.
[[nodiscard]] std::string formatValue(Value v, Unit u, FormatOptions opt = {});

// Tolerance in hundredths of a percent, as "±5%" / "±0.05%" ("+/-5%" in ASCII).
[[nodiscard]] std::string formatTolerance(int centiPct, FormatOptions opt = {});

} // namespace ncc
