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
    CHECK(contains(o.err, "not a valid colour code"));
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
    const auto marking = runWith({"472"});
    CHECK(marking.exitCode == 2);
    CHECK(contains(marking.err, "aren't supported yet"));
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
