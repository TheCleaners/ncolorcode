// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

#include "core/Bands.h"
#include "core/ESeries.h"

using namespace ncc;
using enum Colour;

namespace {

BandDecode decode(std::vector<Colour> bands, Part part = Part::Resistor)
{
    auto d = decodeBands(bands, part);
    REQUIRE(d);
    return *d;
}

std::string fmt(const BandReading &r)
{
    return formatValue(r.value, unitFor(r.part));
}

bool hasNoteContaining(const BandReading &r, std::string_view text)
{
    return std::ranges::any_of(r.notes, [&](const std::string &n) {
        return n.find(text) != std::string::npos;
    });
}

} // namespace

TEST_CASE("4-band resistor, reversed reading invalid", "[bands]")
{
    const auto d = decode({Yellow, Violet, Red, Gold});
    REQUIRE(d.best());
    CHECK(fmt(*d.best()) == "4.7 kΩ");
    CHECK(d.best()->toleranceCentiPct == 500);
    CHECK(d.best()->toleranceLetter == 'J');
    CHECK(d.best()->inExpectedSeries);
    CHECK_FALSE(d.candidates.front().reversed);

    REQUIRE(d.candidates.size() == 2);
    const auto &rev = d.candidates.back();
    CHECK(rev.reversed);
    REQUIRE_FALSE(rev.reading);
    CHECK(rev.reading.error().message == "gold can't be a digit band");
    CHECK(rev.reading.error().band == 3); // the 4th band as entered
}

TEST_CASE("5-band: both directions valid, E96 member wins", "[bands]")
{
    // brown black black red brown = 100 × 100 = 10 kΩ ±1 % (E96 ✓)
    // reversed: brown red black black brown = 120 Ω ±1 % (E192 only)
    const auto d = decode({Brown, Black, Black, Red, Brown});
    REQUIRE(d.candidates.size() == 2);
    REQUIRE(d.candidates[0].reading);
    REQUIRE(d.candidates[1].reading);
    CHECK_FALSE(d.candidates[0].reversed);
    CHECK(fmt(*d.candidates[0].reading) == "10 kΩ");
    CHECK(fmt(*d.candidates[1].reading) == "120 Ω");
    CHECK(d.candidates[0].score > d.candidates[1].score);
}

TEST_CASE("the more plausible direction wins even when entered backwards", "[bands]")
{
    // Entered from the wrong end: brown red black black brown.
    const auto d = decode({Brown, Red, Black, Black, Brown});
    REQUIRE(d.best());
    CHECK(d.candidates.front().reversed);
    CHECK(fmt(*d.best()) == "10 kΩ");
}

TEST_CASE("3-band implies ±20%", "[bands]")
{
    const auto d = decode({Red, Red, Orange});
    REQUIRE(d.best());
    CHECK(fmt(*d.best()) == "22 kΩ");
    CHECK(d.best()->toleranceCentiPct == 2000);
    CHECK(d.best()->toleranceImplied);
    CHECK(hasNoteContaining(*d.best(), "no tolerance band"));
}

TEST_CASE("'none' in the tolerance slot equals a 3-band part", "[bands]")
{
    const auto d = decode({Red, Red, Orange, None});
    REQUIRE(d.best());
    CHECK(fmt(*d.best()) == "22 kΩ");
    CHECK(d.best()->toleranceImplied);
}

TEST_CASE("6-band carries the temperature coefficient", "[bands]")
{
    const auto d = decode({Brown, Black, Black, Red, Brown, Red});
    REQUIRE(d.best());
    CHECK(fmt(*d.best()) == "10 kΩ");
    CHECK(d.best()->tempcoPpm == 50);
}

TEST_CASE("fractional multipliers", "[bands]")
{
    CHECK(fmt(*decode({Yellow, Violet, Gold, Gold}).best()) == "4.7 Ω");
    CHECK(fmt(*decode({Yellow, Violet, Silver, Gold}).best()) == "470 mΩ");
}

TEST_CASE("zero-ohm link", "[bands]")
{
    const auto d = decode({Black});
    REQUIRE(d.best());
    CHECK(d.best()->zeroOhm);
    CHECK(fmt(*d.best()) == "0 Ω");
    CHECK_FALSE(decodeBands(std::vector{Red}, Part::Resistor));
    CHECK_FALSE(decodeBands(std::vector{Black}, Part::Inductor));
}

TEST_CASE("inductors use microhenries", "[bands]")
{
    const auto d = decode({Brown, Black, Red, Gold}, Part::Inductor);
    REQUIRE(d.best());
    CHECK(fmt(*d.best()) == "1 mH");
    CHECK(fmt(*decode({Yellow, Violet, Gold, Silver}, Part::Inductor).best()) == "4.7 µH");
    CHECK_FALSE(decodeBands(std::vector{Brown, Black, Black, Red, Brown, Red}, Part::Inductor));
}

TEST_CASE("symmetric sequences yield one candidate", "[bands]")
{
    const auto d = decode({Red, Red, Red, Red});
    CHECK(d.candidates.size() == 1);
    CHECK(fmt(*d.best()) == "2.2 kΩ");
}

TEST_CASE("a leading black digit is flagged and ranked down", "[bands]")
{
    // black brown red brown: 01 × 100 = 100 Ω, legal arithmetic, never real.
    // reversed: brown red brown black → invalid (black isn't a tolerance).
    const auto d = decode({Black, Brown, Red, Brown});
    REQUIRE(d.best());
    CHECK(hasNoteContaining(*d.best(), "black (0) digit"));
}

TEST_CASE("pre-2016 caveat on grey and yellow tolerance", "[bands]")
{
    const auto d = decode({Brown, Black, Black, Red, Grey});
    REQUIRE(d.best());
    CHECK(hasNoteContaining(*d.best(), "before 2016"));
}

TEST_CASE("band counts and parts that can't be decoded", "[bands]")
{
    CHECK_FALSE(decodeBands(std::vector{Red, Red}, Part::Resistor));
    CHECK_FALSE(decodeBands(std::vector<Colour>(7, Red), Part::Resistor));
    CHECK_FALSE(decodeBands(std::vector<Colour>{}, Part::Resistor));
    CHECK_FALSE(decodeBands(std::vector{Red, Red, Red, Gold}, Part::Capacitor));
}

TEST_CASE("palette validity per role", "[bands]")
{
    CHECK_FALSE(colourValidFor(Gold, BandRole::Digit));
    CHECK(colourValidFor(Gold, BandRole::Multiplier));
    CHECK(colourValidFor(Pink, BandRole::Multiplier));
    CHECK_FALSE(colourValidFor(Pink, BandRole::Tolerance));
    CHECK_FALSE(colourValidFor(None, BandRole::Multiplier));
    CHECK(colourValidFor(None, BandRole::Tolerance));
    CHECK_FALSE(colourValidFor(White, BandRole::Tolerance));
    CHECK_FALSE(colourValidFor(White, BandRole::Tempco));
    CHECK(colourValidFor(Black, BandRole::Tempco));
}
