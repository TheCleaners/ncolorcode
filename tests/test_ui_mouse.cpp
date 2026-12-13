// SPDX-License-Identifier: MIT
//
// Mouse behaviour (docs/ux.md §5): draw a frame, find text on it, click
// there, and check the state, exactly as a user would.

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <utility>

#include "term/Keys.h"
#include "ui/State.h"
#include "ui/View.h"

using namespace ncc;
using term::Key;
using term::MouseEvent;
using enum Colour;

namespace {

constexpr int kW = 80;
constexpr int kH = 24;

ui::Frame draw(const ui::State &s, int w = kW, int h = kH)
{
    return ui::frame(s, w, h, ui::ViewEnv{.level = term::Level::TrueColor, .ascii = false});
}

// Where `text` first appears on screen (cell coordinates).
std::optional<std::pair<int, int>> find(const term::Grid &g, std::string_view text)
{
    for (int y = 0; y < g.height(); ++y) {
        std::string row;
        std::vector<int> cellAt; // byte offset in row -> cell
        for (int x = 0; x < g.width(); ++x) {
            for (std::size_t i = 0; i < g.at(x, y).ch.size(); ++i)
                cellAt.push_back(x);
            row += g.at(x, y).ch;
        }
        if (const auto pos = row.find(text); pos != std::string::npos)
            return std::pair{cellAt[pos], y};
    }
    return std::nullopt;
}

ui::State clickOn(const ui::State &s, std::string_view text, int button = 0, int w = kW, int h = kH)
{
    const ui::Frame f = draw(s, w, h);
    const auto at = find(f.grid, text);
    INFO("looking for '" << text << "'");
    REQUIRE(at);
    return ui::click(s, MouseEvent{.button = button, .x = at->first, .y = at->second, .press = true}, f.hits);
}

ui::State keys(ui::State s, std::string_view chars)
{
    for (const char c : chars) {
        ui::Effects fx;
        s = ui::update(std::move(s), Key::ch(std::string(1, c)), fx);
    }
    return s;
}

} // namespace

TEST_CASE("mouse: tabs switch screens", "[ui][mouse]")
{
    auto s = clickOn(ui::State{}, "Marking");
    CHECK(s.screen == ui::Screen::Marking);
    s = clickOn(s, "Bands");
    CHECK(s.screen == ui::Screen::Bands);
}

TEST_CASE("mouse: part and band count", "[ui][mouse]")
{
    auto s = clickOn(ui::State{}, "5 6");
    CHECK(s.bands.count == 5);
    s = clickOn(s, "(L)Inductor");
    CHECK(s.bands.part == Part::Inductor);
    CHECK(s.bands.count == 5); // still valid for an inductor
}

TEST_CASE("mouse: click a slot to focus, again for the palette, then a colour", "[ui][mouse]")
{
    auto s = clickOn(ui::State{}, "2nd digit");
    CHECK(s.bands.focus == 1);
    CHECK(s.overlay == ui::Overlay::None);
    s = clickOn(s, "2nd digit");
    CHECK(s.overlay == ui::Overlay::Palette);
    s = clickOn(s, "red     2");
    CHECK(s.overlay == ui::Overlay::None);
    CHECK(s.bands.slots[1] == Red);
    CHECK(s.bands.focus == 2);
}

TEST_CASE("mouse: the wheel over a band steps its colour", "[ui][mouse]")
{
    auto s = clickOn(ui::State{}, "multiplier", 65); // wheel down
    CHECK(s.bands.focus == 2);
    CHECK(s.bands.slots[2] == Black);
    s = clickOn(s, "multiplier", 65);
    CHECK(s.bands.slots[2] == Brown);
    s = clickOn(s, "multiplier", 64); // wheel up
    CHECK(s.bands.slots[2] == Black);
}

TEST_CASE("mouse: bands in the drawing are clickable too", "[ui][mouse]")
{
    const auto s = keys(ui::State{}, "472g");
    // The label row under the drawing shows the codes; click "VT".
    const auto t = clickOn(s, "VT  RD");
    CHECK(t.bands.focus == 1);
}

TEST_CASE("mouse: overlays are modal and close on an outside click", "[ui][mouse]")
{
    auto s = keys(ui::State{}, "?");
    REQUIRE(s.overlay == ui::Overlay::Help);
    // The tab bar is outside the help box: clicking it only closes the help.
    s = clickOn(s, "ncolorcode");
    CHECK(s.overlay == ui::Overlay::None);
    CHECK(s.screen == ui::Screen::Bands);

    ui::Effects fx;
    s = ui::update(s, Key::of(term::KeyCode::Enter), fx);
    REQUIRE(s.overlay == ui::Overlay::Palette);
    s = clickOn(s, "Bands 3");
    CHECK(s.overlay == ui::Overlay::None);
    CHECK_FALSE(s.bands.slots[0]);
}

TEST_CASE("mouse: releases and other buttons do nothing", "[ui][mouse]")
{
    const ui::State s;
    const ui::Frame f = draw(s);
    const auto at = find(f.grid, "Marking");
    REQUIRE(at);
    CHECK(ui::click(s, MouseEvent{.button = 0, .x = at->first, .y = at->second, .press = false}, f.hits) == s);
    CHECK(ui::click(s, MouseEvent{.button = 2, .x = at->first, .y = at->second, .press = true}, f.hits) == s);
    CHECK(ui::click(s, MouseEvent{.button = 0, .x = 79, .y = 23, .press = true}, f.hits) == s);
}

TEST_CASE("mouse: marking field cursor and part", "[ui][mouse]")
{
    ui::State s;
    s.screen = ui::Screen::Marking;
    s.marking.text = "4µ7";
    s.marking.cursor = s.marking.text.size();
    // Click on the 7: the cursor lands before it, after "4" and the 2-byte µ.
    s = clickOn(s, "7");
    CHECK(s.marking.cursor == 3);
    s = clickOn(s, "part: auto");
    CHECK(s.marking.part == Part::Resistor);
}

TEST_CASE("mouse: medium tier slot lines", "[ui][mouse]")
{
    const auto s = clickOn(ui::State{}, "tolerance", 0, 70, 22);
    CHECK(s.bands.focus == 3);
}
