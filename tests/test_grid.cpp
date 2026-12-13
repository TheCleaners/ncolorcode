// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "term/Grid.h"
#include "term/Terminal.h"

using namespace ncc::term;

TEST_CASE("text width and truncation count code points", "[grid]")
{
    CHECK(textWidth("4.7 kΩ") == 6);
    CHECK(textWidth("") == 0);
    CHECK(truncateText("±µΩx", 2) == "±µ");
    CHECK(truncateText("ab", 5) == "ab");
}

TEST_CASE("put writes one code point per cell and clips", "[grid]")
{
    Grid g(5, 2);
    const Style bold{.fg = std::nullopt, .bg = std::nullopt, .attrs = attr::Bold};
    CHECK(g.put(1, 0, "µH!!!", bold) == 5);
    CHECK(g.at(1, 0).ch == "µ");
    CHECK(g.at(2, 0).ch == "H");
    CHECK(g.at(4, 0).style == bold);
    CHECK(g.put(0, 1, "abcdef", Style{}, 3) == 3);
    CHECK(g.at(3, 1).ch == " ");
    g.put(-1, 5, "outside", Style{}); // ignored, no crash
}

TEST_CASE("renderDiff only touches changed cells", "[grid]")
{
    const Grid a(10, 3);
    Grid b = a;
    CHECK(renderDiff(a, b, Level::TrueColor).empty());
    b.put(2, 1, "hi", Style{.fg = rgb(0xff0000), .bg = std::nullopt, .attrs = 0});
    const std::string out = renderDiff(a, b, Level::TrueColor);
    CHECK(out == "\x1b[2;3H\x1b[0;38;2;255;0;0mhi\x1b[0m");
    // A size change redraws everything.
    CHECK(renderDiff(a, Grid(4, 2), Level::Ansi16).starts_with("\x1b[0m\x1b[2J"));
}

TEST_CASE("control characters never reach the terminal", "[grid]")
{
    Grid g(3, 1);
    g.put(0, 0, "a\x1b" "b", Style{});
    CHECK(render(g, Level::Plain).find("\x1b" "b") == std::string::npos);
}

TEST_CASE("snapshot has text, style layer and legend", "[grid]")
{
    Grid g(4, 1);
    g.put(0, 0, "ab", Style{.fg = rgb(0x00ff00), .bg = std::nullopt, .attrs = attr::Bold});
    CHECK(snapshot(g) == "4x1\nab  |\n\naa..\n\na fg #00ff00 bg - bold\n");
}

TEST_CASE("OSC 52 clipboard sequence is base64", "[grid]")
{
    CHECK(osc52("4.7k") == "\x1b]52;c;NC43aw==\x07");
    CHECK(osc52("abc") == "\x1b]52;c;YWJj\x07");
    CHECK(osc52("ab") == "\x1b]52;c;YWI=\x07");
}
