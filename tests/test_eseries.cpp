// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

#include "core/ESeries.h"

using namespace ncc;

TEST_CASE("series sizes and nesting", "[eseries]")
{
    CHECK(seriesValues(ESeries::E6).size() == 6);
    CHECK(seriesValues(ESeries::E12).size() == 12);
    CHECK(seriesValues(ESeries::E24).size() == 24);
    CHECK(seriesValues(ESeries::E48).size() == 48);
    CHECK(seriesValues(ESeries::E96).size() == 96);
    CHECK(seriesValues(ESeries::E192).size() == 192);

    // E6 ⊂ E12 ⊂ E24 and E48 ⊂ E96 ⊂ E192.
    const auto subset = [](ESeries small, ESeries big) {
        return std::ranges::all_of(seriesValues(small), [&](int v) {
            return std::ranges::binary_search(seriesValues(big), v);
        });
    };
    CHECK(subset(ESeries::E6, ESeries::E12));
    CHECK(subset(ESeries::E12, ESeries::E24));
    CHECK(subset(ESeries::E48, ESeries::E96));
    CHECK(subset(ESeries::E96, ESeries::E192));
}

TEST_CASE("E192 follows the formula except the fixed 920", "[eseries]")
{
    const auto e192 = seriesValues(ESeries::E192);
    for (std::size_t i = 0; i < e192.size(); ++i) {
        const auto formula = static_cast<int>(
            std::lround(100.0 * std::pow(10.0, static_cast<double>(i) / 192.0)));
        CAPTURE(i);
        CHECK(e192[i] == (formula == 919 ? 920 : formula));
    }
}

TEST_CASE("membership works in any decade", "[eseries]")
{
    CHECK(inSeries(makeValue(47, 2), ESeries::E6));        // 4.7 k
    CHECK(inSeries(makeValue(47, -1), ESeries::E24));      // 4.7
    CHECK(inSeries(makeValue(1, 0), ESeries::E6));         // 1 (= 10 × 10^-1)
    CHECK(inSeries(makeValue(1, 6), ESeries::E192));       // 1 M
    CHECK_FALSE(inSeries(makeValue(475, 1), ESeries::E24)); // 4.75 k
    CHECK(inSeries(makeValue(475, 1), ESeries::E96));
    CHECK(inSeries(makeValue(92, 1), ESeries::E192));      // 920
    CHECK_FALSE(inSeries(makeValue(919, 0), ESeries::E192));
    CHECK_FALSE(inSeries(makeValue(4701, 0), ESeries::E192)); // too many digits
    CHECK_FALSE(inSeries(Value{}, ESeries::E6));
}

TEST_CASE("seriesForTolerance", "[eseries]")
{
    CHECK(seriesForTolerance(2000) == ESeries::E6);
    CHECK(seriesForTolerance(1000) == ESeries::E12);
    CHECK(seriesForTolerance(500) == ESeries::E24);
    CHECK(seriesForTolerance(200) == ESeries::E48);
    CHECK(seriesForTolerance(100) == ESeries::E96);
    CHECK(seriesForTolerance(50) == ESeries::E192);
}

TEST_CASE("nearestInSeries", "[eseries]")
{
    CHECK(nearestInSeries(makeValue(48, 2), ESeries::E24) == makeValue(47, 2));
    CHECK(nearestInSeries(makeValue(48, 2), ESeries::E96) == makeValue(475, 1));
    CHECK(nearestInSeries(makeValue(96, 0), ESeries::E6) == makeValue(1, 2));   // wraps to next decade
    CHECK(nearestInSeries(makeValue(47, 2), ESeries::E12) == makeValue(47, 2)); // already a member
    CHECK_FALSE(nearestInSeries(Value{}, ESeries::E12));
}
