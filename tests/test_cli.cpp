// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <initializer_list>
#include <vector>

#include "cli/Cli.h"

using namespace ncc;

namespace {

cli::Output runWith(std::initializer_list<std::string_view> args,
                    term::Level level = term::Level::Plain, bool ascii = false)
{
    const std::vector<std::string_view> v(args);
    cli::Environment env;
    env.prog = "nco";
    env.ascii = ascii;
    env.levelFor = [level](term::ColorMode mode) {
        return mode == term::ColorMode::Never ? term::Level::Plain : level;
    };
    return cli::run(v, env);
}

bool contains(const std::string &hay, std::string_view needle)
{
    return hay.find(needle) != std::string::npos;
}

} // namespace

TEST_CASE("bands to value, plain output", "[cli]")
{
    const auto o = runWith({"yellow", "violet", "red", "gold"});
    CHECK(o.exitCode == 0);
    CHECK(o.err.empty());
    CHECK(o.out ==
          "4.7 kΩ ±5%  (4.465 kΩ … 4.935 kΩ)  E24 ✓  "
          "[yellow violet red gold]\n"
          "  reversed: not valid (gold can't be a digit band)\n"
          "  as an inductor: 4.7 mH\n");
}

TEST_CASE("codes, separators and case all work", "[cli]")
{
    const auto a = runWith({"ye-vt-rd-gd"});
    const auto b = runWith({"YE", "VT", "RD", "GD"});
    const auto c = runWith({"Yellow,violet,red,gold"});
    CHECK(a.exitCode == 0);
    CHECK(a.out == b.out);
    CHECK(a.out == c.out);
}

TEST_CASE("ASCII output for non-UTF-8 locales", "[cli]")
{
    const auto o = runWith({"ye", "vt", "rd", "gd"}, term::Level::Plain, true);
    CHECK(o.out.starts_with("4.7 kohm +/-5%  (4.465 kohm ... 4.935 kohm)  E24 ok"));
}

TEST_CASE("bands entered back to front", "[cli]")
{
    const auto o = runWith({"brown", "red", "black", "black", "brown"});
    CHECK(o.exitCode == 0);
    CHECK(o.out.starts_with("10 kΩ ±1%"));
    CHECK(contains(o.out, "read from the other end"));
    CHECK(contains(o.out, "as entered: 120 Ω ±1%, less likely (not in E96)"));
}

TEST_CASE("non-standard value gets a nearest-value hint", "[cli]")
{
    // yellow grey red gold = 4.8 kΩ ±5 %: not an E24 value.
    const auto o = runWith({"ye", "gy", "rd", "gd"});
    CHECK(contains(o.out, "not in E24, nearest 4.7 kΩ"));
}

TEST_CASE("type option reads an inductor and drops the hint", "[cli]")
{
    const auto o = runWith({"-t", "l", "bn", "bk", "rd", "gd"});
    CHECK(o.exitCode == 0);
    CHECK(o.out.starts_with("1 mH ±5%"));
    CHECK_FALSE(contains(o.out, "as an inductor"));
    CHECK(runWith({"--type=inductor", "bn", "bk", "rd", "gd"}).out == o.out);
}

TEST_CASE("zero-ohm link", "[cli]")
{
    const auto o = runWith({"black"});
    CHECK(o.exitCode == 0);
    CHECK(o.out.starts_with("0 Ω  [black]"));
    CHECK(contains(o.out, "zero-ohm link"));
}

TEST_CASE("invalid codes exit 1 with reasons", "[cli]")
{
    const auto o = runWith({"gold", "gold", "gold", "gold"});
    CHECK(o.exitCode == 1);
    CHECK(o.out.empty());
    CHECK(contains(o.err, "not a valid resistor colour code"));
    CHECK(contains(o.err, "gold can't be a digit band (band 1)"));

    CHECK(runWith({"red", "red"}).exitCode == 1);
}

TEST_CASE("usage errors exit 2", "[cli]")
{
    const auto amb = runWith({"gr", "bk", "rd"});
    CHECK(amb.exitCode == 2);
    CHECK(contains(amb.err, "'gr' is ambiguous: green (GN) or grey (GY)?"));

    CHECK(runWith({"--bogus"}).exitCode == 2);
    CHECK(runWith({"--color=sometimes", "rd"}).exitCode == 2);
    CHECK(runWith({"-t"}).exitCode == 2);
    CHECK(runWith({"red", "banana", "red"}).exitCode == 2);
    const auto junk = runWith({"xyz"});
    CHECK(junk.exitCode == 2);
    CHECK(contains(junk.err, "'xyz' isn't a marking or value I can read"));
    CHECK(contains(runWith({"red", "banana", "red"}).err, "'banana' isn't a colour"));
    CHECK(runWith({"-b", "6", "4.7k"}).exitCode == 2);
}

TEST_CASE("printed marking, plain output", "[cli][marking]")
{
    const auto o = runWith({"472"});
    CHECK(o.exitCode == 0);
    CHECK(o.out ==
          "4.7 k\u03a9  3-digit resistor code: 47 \u00d7 10\u00b2 \u03a9  E6 \u2713\n"
          "  also: capacitor 4.7 nF, inductor 4.7 mH, resistor 472 \u03a9 (plain number)\n"
          "  same value: 4K7, 4701\n"
          "  bands: yellow violet red (+ tolerance band)\n");
}

TEST_CASE("EIA-96 marking and capacitor with voltage code", "[cli][marking]")
{
    const auto e = runWith({"01C"});
    CHECK(e.out.starts_with("10 k\u03a9 \u00b11%  EIA-96 code: 01 = 100, C = \u00d7 10\u00b2  E96 \u2713\n"));
    CHECK(contains(e.out, "bands: brown black orange brown\n"));

    const auto c = runWith({"2A", "104K"});
    CHECK(c.out.starts_with("100 nF \u00b110% 100 V  3-digit capacitor code"));
    CHECK_FALSE(contains(c.out, "resistor"));
}

TEST_CASE("typed value shows its markings and bands", "[cli][marking]")
{
    const auto o = runWith({"-b", "5", "4.7k"});
    CHECK(o.out.starts_with("4.7 k\u03a9  resistor  E6 \u2713\n"));
    CHECK(contains(o.out, "same value: 4K7, 472, 4701\n"));
    CHECK(contains(o.out, "bands: yellow violet black brown (+ tolerance band)\n"));
    CHECK(runWith({"10uH"}).out.starts_with("10 \u00b5H  inductor"));
}

TEST_CASE("type option filters marking readings", "[cli][marking]")
{
    const auto o = runWith({"-t", "c", "472"});
    CHECK(o.out.starts_with("4.7 nF  3-digit capacitor code"));
    CHECK_FALSE(contains(o.out, "also:"));
}

TEST_CASE("MIL-PRF-15305 bands are read as an inductor automatically", "[cli][inductor]")
{
    const auto o = runWith({"sr", "bu", "gd", "gy", "sr"});
    CHECK(o.exitCode == 0);
    CHECK(o.out.starts_with("6.8 \u00b5H \u00b110%"));
    CHECK(contains(o.out, "not a valid resistor code, so read as an inductor"));
    CHECK(contains(o.out, "MIL-PRF-15305"));
}

TEST_CASE("leading-black resistor loses to a clean inductor reading", "[cli][inductor]")
{
    const auto o = runWith({"red", "violet", "brown", "black"});
    CHECK(o.out.starts_with("270 \u00b5H \u00b120%"));
    CHECK(contains(o.out, "as a resistor it would start with a black (0) digit"));
}

TEST_CASE("help and version", "[cli]")
{
    CHECK(runWith({}).out.starts_with("Usage: nco"));
    CHECK(runWith({"--help"}).out.starts_with("Usage: nco"));
    CHECK(runWith({"-V"}).out.starts_with("ncolorcode "));
}

TEST_CASE("styled output paints bands but keeps the codes", "[cli]")
{
    const auto o = runWith({"ye", "vt", "rd", "gd"}, term::Level::TrueColor);
    CHECK(o.exitCode == 0);
    CHECK(contains(o.out, "\x1b["));
    CHECK(contains(o.out, " YE "));
    CHECK(contains(o.out, " GD "));
    CHECK(contains(o.out, "4.7 kΩ ±5%"));
    // --color=never always wins.
    CHECK_FALSE(contains(runWith({"--color=never", "ye", "vt", "rd", "gd"}, term::Level::TrueColor).out, "\x1b["));
}

TEST_CASE("interactive option asks for the TUI with pre-fills", "[cli][tui]")
{
    const auto bands = runWith({"-i", "ye", "vt", "rd", "gd"});
    REQUIRE(bands.tui);
    CHECK(bands.tui->bands.size() == 4);
    CHECK(bands.tui->marking.empty());
    CHECK(bands.out.empty());
    CHECK(bands.tui->part == Part::Resistor);

    // The TUI opens on the part the CLI would read: MIL-PRF-15305 is an inductor.
    const auto mil = runWith({"-i", "sr", "bu", "gd", "gy", "sr"});
    REQUIRE(mil.tui);
    CHECK(mil.tui->part == Part::Inductor);
    // ...unless -t says otherwise.
    CHECK(runWith({"-i", "-t", "r", "sr", "bu", "gd", "gy", "sr"}).tui->part == Part::Resistor);

    const auto marking = runWith({"--interactive", "-t", "c", "2A", "104K"});
    REQUIRE(marking.tui);
    CHECK(marking.tui->marking == "2A 104K");
    CHECK(marking.tui->part == Part::Capacitor);

    const auto bare = runWith({"-i"});
    REQUIRE(bare.tui);
    CHECK(bare.tui->bands.empty());

    // Without -i and without a terminal, no arguments still prints usage.
    CHECK_FALSE(runWith({}).tui);
}

TEST_CASE("same value list doesn't repeat the input", "[cli][marking]")
{
    const auto o = runWith({"4K7J"});
    CHECK(contains(o.out, "same value: 472, 4701\n"));
}

TEST_CASE("6-band codes show the temperature coefficient", "[cli]")
{
    const auto o = runWith({"brown", "black", "black", "gold", "brown", "red"});
    CHECK(o.exitCode == 0);
    CHECK(o.out.starts_with("10 Ω ±1% 50 ppm/K  (9.9 Ω … 10.1 Ω)"));
}
