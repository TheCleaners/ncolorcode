// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

#include "term/Colour.h"

using namespace ncc::term;

namespace {

EnvLookup fakeEnv(std::map<std::string, std::string, std::less<>> vars)
{
    return [vars = std::move(vars)](std::string_view name) -> std::optional<std::string> {
        if (const auto it = vars.find(name); it != vars.end())
            return it->second;
        return std::nullopt;
    };
}

} // namespace

TEST_CASE("colour level detection", "[term]")
{
    const auto tc = fakeEnv({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}});
    CHECK(detectLevel(ColorMode::Auto, true, tc) == Level::TrueColor);
    CHECK(detectLevel(ColorMode::Auto, false, tc) == Level::Plain);    // piped
    CHECK(detectLevel(ColorMode::Always, false, tc) == Level::TrueColor);
    CHECK(detectLevel(ColorMode::Never, true, tc) == Level::Plain);

    CHECK(detectLevel(ColorMode::Auto, true, fakeEnv({{"TERM", "xterm-256color"}})) == Level::Ansi256);
    CHECK(detectLevel(ColorMode::Auto, true, fakeEnv({{"TERM", "xterm-direct"}})) == Level::TrueColor);
    CHECK(detectLevel(ColorMode::Auto, true, fakeEnv({{"TERM", "linux"}})) == Level::Ansi16);
    CHECK(detectLevel(ColorMode::Auto, true, fakeEnv({{"TERM", "dumb"}})) == Level::Mono);
    CHECK(detectLevel(ColorMode::Auto, true, fakeEnv({})) == Level::Mono);
}

TEST_CASE("NO_COLOR and the override variable", "[term]")
{
    CHECK(detectLevel(ColorMode::Auto, true,
                      fakeEnv({{"TERM", "xterm-256color"}, {"NO_COLOR", "1"}})) == Level::Mono);
    // An empty NO_COLOR doesn't count (no-color.org).
    CHECK(detectLevel(ColorMode::Auto, true,
                      fakeEnv({{"TERM", "xterm-256color"}, {"NO_COLOR", ""}})) == Level::Ansi256);
    CHECK(detectLevel(ColorMode::Auto, false,
                      fakeEnv({{"NCOLORCODE_COLOR", "256"}})) == Level::Ansi256);
    CHECK(detectLevel(ColorMode::Never, true,
                      fakeEnv({{"NCOLORCODE_COLOR", "truecolor"}})) == Level::Plain);
}

TEST_CASE("palette downgrades", "[term]")
{
    CHECK(nearest256(rgb(0xff0000)) == 196);
    CHECK(nearest256(rgb(0x808080)) == 244);  // grey ramp: 8 + 10 × 12 = 128
    CHECK(nearest256(rgb(0x000000)) == 16);
    CHECK(nearest256(rgb(0xffffff)) == 231);
    CHECK(nearest16(rgb(0xff0000)) == 9);
    CHECK(nearest16(rgb(0x000000)) == 0);
    CHECK(nearest16(rgb(0x00cd00)) == 2);
}

TEST_CASE("contrast text", "[term]")
{
    CHECK(contrastText(rgb(0xf5d000)) == Rgb{0, 0, 0});        // yellow → black text
    CHECK(contrastText(rgb(0x1c1c1c)) == Rgb{255, 255, 255});  // black → white text
}

TEST_CASE("SGR per level", "[term]")
{
    const Style s{.fg = rgb(0x102030), .bg = std::nullopt, .attrs = attr::Bold};
    CHECK(sgr(s, Level::TrueColor) == "\x1b[0;1;38;2;16;32;48m");
    CHECK(sgr(s, Level::Mono) == "\x1b[0;1m");
    CHECK(sgr(s, Level::Plain).empty());
    CHECK(sgr({.fg = std::nullopt, .bg = rgb(0xff0000), .attrs = 0}, Level::Ansi256) == "\x1b[0;48;5;196m");
    CHECK(sgr({.fg = rgb(0xff0000), .bg = std::nullopt, .attrs = 0}, Level::Ansi16) == "\x1b[0;91m");
    CHECK(styled("x", s, Level::Plain) == "x");
    CHECK(styled("x", s, Level::Mono) == "\x1b[0;1mx\x1b[0m");
}
