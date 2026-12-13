// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "core/Marking.h"

using namespace ncc;
using enum Colour;

namespace {

std::vector<MarkingReading> decode(std::string_view text, std::optional<Part> part = std::nullopt)
{
    auto r = decodeMarking(text, part);
    REQUIRE(r);
    return *r;
}

std::string fmt(const MarkingReading &r)
{
    return formatValue(r.value, unitFor(r.part));
}

std::string tol(const MarkingReading &r)
{
    REQUIRE(r.tolerance);
    return formatTolerance(*r.tolerance, unitFor(r.part));
}

} // namespace

TEST_CASE("3-digit codes read as resistor, then capacitor, then inductor", "[marking]")
{
    const auto r = decode("472");
    REQUIRE(r.size() == 4);
    CHECK(r[0].part == Part::Resistor);
    CHECK(fmt(r[0]) == "4.7 kΩ");
    CHECK(r[0].explanation == "47 × 10² Ω");
    CHECK(r[1].part == Part::Capacitor);
    CHECK(fmt(r[1]) == "4.7 nF");
    CHECK(r[2].part == Part::Inductor);
    CHECK(fmt(r[2]) == "4.7 mH");
    CHECK(r[3].scheme == "plain number");
    CHECK(fmt(r[3]) == "472 \u03a9");

    const auto c = decode("104", Part::Capacitor);
    REQUIRE(c.size() == 1);
    CHECK(fmt(c[0]) == "100 nF");
}

TEST_CASE("capacitor codes: 8 and 9 multipliers, 7 unused", "[marking]")
{
    CHECK(fmt(decode("109", Part::Capacitor)[0]) == "1 pF");
    CHECK(fmt(decode("478", Part::Capacitor)[0]) == "0.47 pF"); // 47 × 0.01 pF
    CHECK_FALSE(decodeMarking("107", Part::Capacitor));
}

TEST_CASE("capacitor code with tolerance letter and voltage", "[marking]")
{
    const auto a = decode("104K");
    REQUIRE_FALSE(a.empty());
    CHECK(a[0].part == Part::Capacitor);
    CHECK(fmt(a[0]) == "100 nF");
    CHECK(tol(a[0]) == "±10%");

    const auto b = decode("2A104K");
    CHECK(b[0].part == Part::Capacitor);
    REQUIRE(b[0].ratedVolts);
    CHECK(formatValue(*b[0].ratedVolts, Unit::Volt) == "100 V");

    const auto c = decode("2A 104K");
    CHECK(c[0].ratedVolts == b[0].ratedVolts);

    const auto d = decode("104K 50V");
    REQUIRE(d[0].ratedVolts);
    CHECK(formatValue(*d[0].ratedVolts, Unit::Volt) == "50 V");

    const auto e = decode("1H473J");
    CHECK(fmt(e[0]) == "47 nF");
    CHECK(formatValue(*e[0].ratedVolts, Unit::Volt) == "50 V");
    CHECK(tol(e[0]) == "±5%");
}

TEST_CASE("small capacitors use absolute pF tolerances", "[marking]")
{
    const auto t = toleranceForLetter('C', Part::Capacitor, makeValue(47, -13)); // 4.7 pF
    REQUIRE(t);
    CHECK(formatTolerance(*t, Unit::Farad) == "±0.25 pF");
    const auto big = toleranceForLetter('C', Part::Capacitor, makeValue(1, -7));
    CHECK(formatTolerance(*big, Unit::Farad) == "±0.25%");
    const auto z = toleranceForLetter('Z', Part::Capacitor, makeValue(1, -7));
    CHECK(formatTolerance(*z, Unit::Farad) == "+80/−20%");
    CHECK_FALSE(toleranceForLetter('P', Part::Capacitor, makeValue(1, -7))); // EIA vs IEC conflict
}

TEST_CASE("4-digit and EIA-96 resistor codes", "[marking]")
{
    CHECK(fmt(decode("4702")[0]) == "47 kΩ");
    CHECK(fmt(decode("1000")[0]) == "100 Ω");

    const auto e = decode("01C");
    CHECK(e[0].scheme == "EIA-96 code");
    CHECK(fmt(e[0]) == "10 kΩ");
    CHECK(tol(e[0]) == "±1%");
    CHECK(fmt(decode("68X")[0]) == "49.9 Ω");
    CHECK(fmt(decode("96F")[0]) == "97.6 MΩ");
    CHECK(fmt(decode("10s")[0]) == "12.4 Ω");
}

TEST_CASE("47R is a letter code first, EIA-96 second", "[marking]")
{
    const auto r = decode("47R");
    REQUIRE(r.size() >= 2);
    CHECK(fmt(r[0]) == "47 Ω");
    const bool hasEia = std::ranges::any_of(r, [](const MarkingReading &m) { return m.scheme == "EIA-96 code"; });
    CHECK(hasEia);
}

TEST_CASE("IEC 60062 letter codes", "[marking]")
{
    const auto [text, part, expected] = GENERATE(table<const char *, Part, const char *>({
        {"4K7", Part::Resistor, "4.7 kΩ"},
        {"47K", Part::Resistor, "47 kΩ"},
        {"470R", Part::Resistor, "470 Ω"},
        {"R47", Part::Resistor, "470 mΩ"},
        {"1M0", Part::Resistor, "1 MΩ"},
        {"15M0", Part::Resistor, "15 MΩ"},
        {"2L2", Part::Resistor, "2.2 mΩ"},
        {"2n2", Part::Capacitor, "2.2 nF"},
        {"4u7", Part::Capacitor, "4.7 µF"},
        {"4µ" "7", Part::Capacitor, "4.7 µF"},
        {"p47", Part::Capacitor, "0.47 pF"},
        {"4R7", Part::Inductor, "4.7 µH"},
    }));
    CAPTURE(text);
    const auto r = decode(text, part);
    REQUIRE_FALSE(r.empty());
    CHECK(fmt(r[0]) == expected);
}

TEST_CASE("letter code with tolerance suffix", "[marking]")
{
    const auto r = decode("4K7J");
    CHECK(fmt(r[0]) == "4.7 kΩ");
    CHECK(tol(r[0]) == "±5%");
}

TEST_CASE("typed values", "[marking]")
{
    CHECK(fmt(decode("4.7k")[0]) == "4.7 kΩ");
    CHECK(fmt(decode("4.7 kΩ")[0]) == "4.7 kΩ");
    CHECK(fmt(decode("4.7kohm")[0]) == "4.7 kΩ");

    const auto uh = decode("10uH");
    REQUIRE(uh.size() == 1);
    CHECK(uh[0].part == Part::Inductor);
    CHECK(fmt(uh[0]) == "10 µH");
    CHECK(fmt(decode("10µH")[0]) == "10 µH");

    const auto nf = decode("100nF");
    REQUIRE(nf.size() == 1);
    CHECK(nf[0].part == Part::Capacitor);
    CHECK(fmt(nf[0]) == "100 nF");
    CHECK(fmt(decode("0.47")[0]) == "470 mΩ");
}

TEST_CASE("zero-ohm markings", "[marking]")
{
    for (const char *z : {"0", "000", "0000", "0R"}) {
        CAPTURE(z);
        const auto r = decode(z);
        CHECK(r[0].zeroOhm);
    }
}

TEST_CASE("unreadable markings fail with a reason", "[marking]")
{
    CHECK_FALSE(decodeMarking("xyz"));
    CHECK_FALSE(decodeMarking(""));
    CHECK_FALSE(decodeMarking("50V"));
    CHECK_FALSE(decodeMarking("4.7k", Part::Capacitor));
}

TEST_CASE("markingsFor lists the other forms of a value", "[marking]")
{
    using V = std::vector<std::string>;
    CHECK(markingsFor(makeValue(47, 2), Part::Resistor) == V{"4K7", "472", "4701"});
    CHECK(markingsFor(makeValue(1, 4), Part::Resistor) == V{"10K", "103", "1002", "01C"});
    CHECK(markingsFor(makeValue(47, -2), Part::Resistor) == V{"R47"});
    CHECK(markingsFor(makeValue(1, -7), Part::Capacitor) == V{"100n", "104"});
    CHECK(markingsFor(makeValue(1, -12), Part::Capacitor) == V{"1p", "109"});
    CHECK(markingsFor(makeValue(47, -7), Part::Inductor) == V{"4R7"});
    CHECK(markingsFor(makeValue(1, -4), Part::Inductor) == V{"101"});
}

TEST_CASE("bandsFor", "[marking]")
{
    using B = std::vector<Colour>;
    CHECK(bandsFor(makeValue(47, 2), Part::Resistor, 4, Gold) == B{Yellow, Violet, Red, Gold});
    CHECK(bandsFor(makeValue(475, 1), Part::Resistor, 4, Brown) == B{Yellow, Violet, Green, Brown, Brown});
    CHECK(bandsFor(makeValue(1, 0), Part::Resistor, 4) == B{Brown, Black, Gold});
    CHECK(bandsFor(makeValue(47, -7), Part::Inductor, 4, Silver) == B{Yellow, Violet, Gold, Silver});
    CHECK_FALSE(bandsFor(makeValue(1, -7), Part::Capacitor, 4));
    CHECK_FALSE(bandsFor(makeValue(1234, 0), Part::Resistor, 4)); // 4 significant digits
}

TEST_CASE("value -> bands -> value round trip", "[marking]")
{
    const auto [m, e] = GENERATE(table<long, int>({
        {47, 2}, {1, 0}, {22, -1}, {1, 6}, {475, 1}, {1, 4}, {33, 3}, {68, -2}, {909, 4},
    }));
    const Value v = makeValue(m, e);
    CAPTURE(m, e);
    const auto bands = bandsFor(v, Part::Resistor, 4, Gold);
    REQUIRE(bands);
    const auto d = decodeBands(*bands, Part::Resistor);
    REQUIRE(d);
    REQUIRE(d->best());
    CHECK(d->best()->value == v);
}

TEST_CASE("capital P and N mark the decimal point too", "[marking]")
{
    // "4N7" and "3P3" are how many film and ceramic capacitors are printed.
    const auto n = decode("4N7");
    CHECK(n[0].part == Part::Capacitor);
    CHECK(fmt(n[0]) == "4.7 nF");
    const auto p = decode("3P3");
    CHECK(fmt(p[0]) == "3.3 pF");
    const auto k = decode("2N2K");
    CHECK(fmt(k[0]) == "2.2 nF");
    CHECK(tol(k[0]) == "±10%");
    // Capital M stays mega: only m is milli.
    CHECK(decode("2M2")[0].part == Part::Resistor);
}

TEST_CASE("all-black value bands are not a value", "[bands]")
{
    // A zero-ohm link is one black band; with a tolerance band it's an error.
    const auto d = decodeBands(std::vector{Black, Black, Black, Brown}, Part::Resistor);
    REQUIRE(d);
    CHECK(d->best() == nullptr);
}
