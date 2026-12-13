// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "core/Value.h"

using namespace ncc;

TEST_CASE("makeValue normalises trailing zeros", "[value]")
{
    CHECK(makeValue(4700, 0) == Value{47, 2});
    CHECK(makeValue(47, 2) == Value{47, 2});
    CHECK(makeValue(0, 5) == Value{});
    CHECK(significantDigits(makeValue(4700, 0)) == 2);
}

TEST_CASE("formatValue picks an SI prefix and keeps exact digits", "[value]")
{
    const auto [m, e, unit, expected] = GENERATE(table<long, int, Unit, const char *>({
        {47, 2, Unit::Ohm, "4.7 kΩ"},
        {22, 0, Unit::Ohm, "22 Ω"},
        {22, 4, Unit::Ohm, "220 kΩ"},
        {105, 1, Unit::Ohm, "1.05 kΩ"},
        {1, 9, Unit::Ohm, "1 GΩ"},
        {47, -2, Unit::Ohm, "470 mΩ"},
        {0, 0, Unit::Ohm, "0 Ω"},
        {1, -7, Unit::Farad, "100 nF"},
        {1, -5, Unit::Henry, "10 µH"},
        {1, -3, Unit::Henry, "1 mH"},
        {4465, 0, Unit::Ohm, "4.465 kΩ"},
        {1, -15, Unit::Farad, "0.001 pF"},   // below the smallest prefix
    }));
    CAPTURE(m, e);
    CHECK(formatValue(makeValue(m, e), unit) == expected);
}

TEST_CASE("ASCII formatting", "[value]")
{
    CHECK(formatValue(makeValue(47, 2), Unit::Ohm, {.ascii = true}) == "4.7 kohm");
    CHECK(formatValue(makeValue(1, -5), Unit::Henry, {.ascii = true}) == "10 uH");
}

TEST_CASE("toleranceRange is exact", "[value]")
{
    const auto [lo, hi] = toleranceRange(makeValue(47, 2), 500);
    CHECK(formatValue(lo, Unit::Ohm) == "4.465 kΩ");
    CHECK(formatValue(hi, Unit::Ohm) == "4.935 kΩ");
    const auto [lo2, hi2] = toleranceRange(makeValue(1, 4), 1);
    CHECK(formatValue(lo2, Unit::Ohm) == "9.999 kΩ");
    CHECK(formatValue(hi2, Unit::Ohm) == "10.001 kΩ");
}

TEST_CASE("fromDouble rounds to significant digits", "[value]")
{
    CHECK(fromDouble(4464.9999, 4) == makeValue(4465, 0));
    CHECK(fromDouble(0.000123456, 3) == makeValue(123, -6));
    CHECK(fromDouble(-2.5, 2) == makeValue(-25, -1));
    CHECK(fromDouble(0.0, 3) == Value{});
}

TEST_CASE("formatTolerance", "[value]")
{
    CHECK(formatTolerance(2000) == "±20%");
    CHECK(formatTolerance(500) == "±5%");
    CHECK(formatTolerance(50) == "±0.5%");
    CHECK(formatTolerance(25) == "±0.25%");
    CHECK(formatTolerance(5) == "±0.05%");
    CHECK(formatTolerance(1) == "±0.01%");
}
