// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "core/Colour.h"

using namespace ncc;

TEST_CASE("digits 0-9 map to black … white in order", "[colour]")
{
    for (int d = 0; d <= 9; ++d) {
        const auto c = colourForDigit(d);
        REQUIRE(c);
        CHECK(info(*c).digit == d);
        CHECK(info(*c).multiplierExp == d); // multiplier ×10^d uses the same colour
    }
    CHECK_FALSE(colourForDigit(-1));
    CHECK_FALSE(colourForDigit(10));
}

TEST_CASE("IEC 60062:2016 tolerance and tempco values", "[colour]")
{
    CHECK(info(Colour::Brown).toleranceCentiPct == 100);
    CHECK(info(Colour::Brown).toleranceLetter == 'F');
    CHECK(info(Colour::Gold).toleranceCentiPct == 500);
    CHECK(info(Colour::Gold).toleranceLetter == 'J');
    CHECK(info(Colour::Silver).toleranceCentiPct == 1000);
    CHECK(info(Colour::Orange).toleranceCentiPct == 5);   // ±0.05 % (2016)
    CHECK(info(Colour::Yellow).toleranceCentiPct == 2);   // ±0.02 % (2016)
    CHECK(info(Colour::Grey).toleranceCentiPct == 1);     // ±0.01 % (2016)
    CHECK(info(Colour::None).toleranceCentiPct == 2000);
    CHECK_FALSE(info(Colour::Black).toleranceCentiPct);
    CHECK_FALSE(info(Colour::White).toleranceCentiPct);

    CHECK(info(Colour::Black).tempcoPpm == 250);
    CHECK(info(Colour::Yellow).tempcoPpm == 25);
    CHECK(info(Colour::Grey).tempcoPpm == 1);
    CHECK_FALSE(info(Colour::White).tempcoPpm);

    CHECK(info(Colour::Gold).multiplierExp == -1);
    CHECK(info(Colour::Silver).multiplierExp == -2);
    CHECK(info(Colour::Pink).multiplierExp == -3);
}

TEST_CASE("parseColour accepts names, IEC codes and safe aliases", "[colour]")
{
    const auto [text, expected] = GENERATE(table<const char *, Colour>({
        {"violet", Colour::Violet}, {"Violet", Colour::Violet}, {"VT", Colour::Violet},
        {"purple", Colour::Violet}, {"grey", Colour::Grey}, {"gray", Colour::Grey},
        {"GY", Colour::Grey}, {"bk", Colour::Black}, {"BN", Colour::Brown},
        {"sr", Colour::Silver}, {"gd", Colour::Gold}, {"none", Colour::None},
    }));
    CAPTURE(text);
    CHECK(parseColour(text) == expected);
}

TEST_CASE("parseColour rejects ambiguous abbreviations", "[colour]")
{
    const char *text = GENERATE("gr", "bl", "b", "", "reed", "4");
    CAPTURE(text);
    CHECK_FALSE(parseColour(text));
}
