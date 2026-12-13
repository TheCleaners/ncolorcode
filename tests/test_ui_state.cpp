// SPDX-License-Identifier: MIT
//
// Behaviour of the TUI as State + Key → State (docs/ux.md §8).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "term/Keys.h"
#include "ui/App.h"
#include "ui/Results.h"
#include "ui/State.h"

using namespace ncc;
using term::Key;
using term::KeyCode;
using enum Colour;

namespace {

struct Run {
    ui::State state;
    std::vector<std::string> clipboard;
};

Run press(ui::State s, std::initializer_list<Key> keys)
{
    Run r;
    for (const Key &k : keys) {
        ui::Effects fx;
        s = ui::update(std::move(s), k, fx);
        if (fx.clipboard)
            r.clipboard.push_back(*fx.clipboard);
    }
    r.state = std::move(s);
    return r;
}

Run type(ui::State s, std::string_view chars)
{
    Run r;
    for (const char c : chars) {
        ui::Effects fx;
        s = ui::update(std::move(s), Key::ch(std::string(1, c)), fx);
        if (fx.clipboard)
            r.clipboard.push_back(*fx.clipboard);
    }
    r.state = std::move(s);
    return r;
}

std::vector<std::optional<Colour>> slots(const ui::State &s)
{
    return {s.bands.slots.begin(), s.bands.slots.begin() + s.bands.count};
}

using Slots = std::vector<std::optional<Colour>>;
Key kUp() { return Key::of(KeyCode::Up); }
Key kDown() { return Key::of(KeyCode::Down); }
Key kLeft() { return Key::of(KeyCode::Left); }
Key kEnter() { return Key::of(KeyCode::Enter); }
Key kEsc() { return Key::of(KeyCode::Escape); }
Key kTab() { return Key::of(KeyCode::Tab); }
Key kBs() { return Key::of(KeyCode::Backspace); }

} // namespace

TEST_CASE("typing 4 7 2 g gives 4.7 kΩ ±5%", "[ui][state]")
{
    const auto r = type(ui::State{}, "472g");
    CHECK(slots(r.state) == Slots{Yellow, Violet, Red, Gold});
    CHECK(r.state.bands.focus == 3); // stays on the last slot
    const auto res = ui::bandsResult(r.state.bands);
    CHECK(res.status == ui::Result::Status::Ok);
    CHECK(res.headline == "4.7 kΩ ±5%");
}

TEST_CASE("arrows move and step only through valid colours", "[ui][state]")
{
    // Focus the multiplier slot and step down from empty: black first.
    auto r = press(ui::State{}, {Key::of(KeyCode::Right), Key::of(KeyCode::Right), kDown()});
    CHECK(r.state.bands.slots[2] == Black);
    // Up from black wraps to the last valid multiplier (pink).
    r = press(r.state, {kUp()});
    CHECK(r.state.bands.slots[2] == Pink);
    // A digit slot never offers gold.
    r = press(ui::State{}, {kUp()});
    CHECK(r.state.bands.slots[0] == White);
    // The tolerance slot offers none (no band) but not white.
    const auto valid = ui::validColours(ui::BandsState{}, 3);
    CHECK(std::ranges::find(valid, None) != valid.end());
    CHECK(std::ranges::find(valid, White) == valid.end());
}

TEST_CASE("vim keys and backspace", "[ui][state]")
{
    auto r = type(ui::State{}, "47l");
    CHECK(r.state.bands.focus == 3);
    // Backspace on an empty slot moves left first, then clears.
    r = press(r.state, {kBs()});
    CHECK(r.state.bands.focus == 2);
    r = press(r.state, {kBs()});
    CHECK(r.state.bands.focus == 1);
    CHECK(slots(r.state) == Slots{Yellow, std::nullopt, std::nullopt, std::nullopt});
}

TEST_CASE("x flips the bands and the focus", "[ui][state]")
{
    const auto r = type(ui::State{}, "472gx");
    CHECK(slots(r.state) == Slots{Gold, Red, Violet, Yellow});
    CHECK(r.state.bands.focus == 0);
}

TEST_CASE("b cycles band counts and drops extra bands", "[ui][state]")
{
    auto r = type(ui::State{}, "b");
    CHECK(r.state.bands.count == 5);
    r = type(r.state, "bb");
    CHECK(r.state.bands.count == 1); // zero-ohm link
    CHECK(ui::validColours(r.state.bands, 0) == std::vector{Black});
    r = type(r.state, "0");
    CHECK(ui::bandsResult(r.state.bands).headline == "0 Ω");
    r = type(r.state, "b");
    CHECK(r.state.bands.count == 3);
}

TEST_CASE("part keys keep the band count valid", "[ui][state]")
{
    auto r = type(ui::State{}, "bbL"); // 6 bands, then inductor
    CHECK(r.state.bands.part == Part::Inductor);
    CHECK(r.state.bands.count == 5);
    CHECK(ui::slotTitle(r.state.bands, 0) == "MIL band");
    r = type(r.state, "R");
    CHECK(r.state.bands.part == Part::Resistor);
    CHECK(r.state.bands.count == 5);
}

TEST_CASE("4-band inductor offers the MIL silver band first", "[ui][state]")
{
    auto r = type(ui::State{}, "L");
    const auto first = ui::validColours(r.state.bands, 0);
    CHECK(std::ranges::find(first, Silver) != first.end());
    r = type(r.state, "s");
    CHECK(ui::slotTitle(r.state.bands, 1) == "1st value");
}

TEST_CASE("palette: Enter opens, arrows choose, Enter sets", "[ui][state]")
{
    auto r = press(ui::State{}, {kEnter()});
    CHECK(r.state.overlay == ui::Overlay::Palette);
    r = press(r.state, {kDown(), kDown(), kEnter()});
    CHECK(r.state.overlay == ui::Overlay::None);
    CHECK(r.state.bands.slots[0] == Red);
    CHECK(r.state.bands.focus == 1);
    r = press(r.state, {kEnter(), kEsc()});
    CHECK(r.state.overlay == ui::Overlay::None);
    CHECK_FALSE(r.state.bands.slots[1]);
}

TEST_CASE("help overlay swallows keys until closed", "[ui][state]")
{
    auto r = type(ui::State{}, "?4");
    CHECK(r.state.overlay == ui::Overlay::Help);
    CHECK_FALSE(r.state.bands.slots[0]);
    r = press(r.state, {kEsc()});
    CHECK(r.state.overlay == ui::Overlay::None);
    r = press(r.state, {Key::f(1), Key::f(1)});
    CHECK(r.state.overlay == ui::Overlay::None);
}

TEST_CASE("Esc clears bands; q and Ctrl-C quit", "[ui][state]")
{
    const auto r = press(type(ui::State{}, "47").state, {kEsc()});
    CHECK(slots(r.state) == Slots(4, std::nullopt));
    CHECK(type(ui::State{}, "q").state.quit);
    CHECK(press(ui::State{}, {Key::ctrl('c')}).state.quit);
}

TEST_CASE("copy puts the value on the clipboard and flashes", "[ui][state]")
{
    auto r = type(ui::State{}, "472gy");
    REQUIRE(r.clipboard.size() == 1);
    CHECK(r.clipboard[0] == "4.7 kΩ ±5%");
    CHECK(r.state.flash == "sent to clipboard: 4.7 kΩ ±5%");
    // The flash goes away on the next key.
    CHECK(type(r.state, "h").state.flash.empty());
    // Nothing to copy yet.
    r = type(ui::State{}, "y");
    CHECK(r.clipboard.empty());
    CHECK(r.state.flash == "nothing to copy yet");
}

TEST_CASE("marking screen: letters are text, not commands", "[ui][state]")
{
    auto r = press(ui::State{}, {kTab()});
    CHECK(r.state.screen == ui::Screen::Marking);
    r = type(r.state, "qxy4K7");
    CHECK_FALSE(r.state.quit);
    CHECK(r.state.marking.text == "qxy4K7");
    r = press(r.state, {kLeft(), kLeft(), kLeft(), Key::ctrl('u')});
    CHECK(r.state.marking.text == "4K7");
    CHECK(r.state.marking.cursor == 0);
    r = press(r.state, {Key::ctrl('e'), kBs()});
    CHECK(r.state.marking.text == "4K");
    r = press(r.state, {kEsc()});
    CHECK(r.state.marking.text.empty());
}

TEST_CASE("marking editing is UTF-8 aware", "[ui][state]")
{
    auto r = press(ui::State{}, {kTab(), Key::ch("4"), Key::ch("µ"), Key::ch("7"), kLeft(), kBs()});
    CHECK(r.state.marking.text == "47");
    CHECK(r.state.marking.cursor == 1);
}

TEST_CASE("Enter on Marking shows the value as bands", "[ui][state]")
{
    auto r = press(ui::State{}, {kTab()});
    r = type(r.state, "4K7J");
    r = press(r.state, {kEnter()});
    CHECK(r.state.screen == ui::Screen::Bands);
    CHECK(slots(r.state) == Slots{Yellow, Violet, Red, Gold});
    CHECK(r.state.bands.part == Part::Resistor);

    // An inductor value switches the part.
    r = press(ui::State{}, {kTab()});
    r = type(r.state, "10uH");
    r = press(r.state, {kEnter()});
    CHECK(r.state.bands.part == Part::Inductor);
    CHECK(slots(r.state) == Slots{Brown, Black, Black});

    // A capacitor has no bands: stay, and say so.
    r = press(ui::State{}, {kTab()});
    r = type(r.state, "104");
    r = press(r.state, {Key::f(3), Key::f(3), Key::f(3)}); // auto → R → L → C
    CHECK(r.state.marking.part == Part::Capacitor);
    r = press(r.state, {kEnter()});
    CHECK(r.state.screen == ui::Screen::Marking);
    CHECK(r.state.flash == "no colour bands for this value");
}

TEST_CASE("F2 and t cycle themes", "[ui][state]")
{
    auto r = press(ui::State{}, {Key::f(2)});
    CHECK(r.state.theme == ui::Theme::Light);
    r = type(r.state, "ttt");
    CHECK(r.state.theme == ui::Theme::Dark);
}

TEST_CASE("settings round-trip and bad lines are ignored", "[ui][state]")
{
    ui::State s = type(ui::State{}, "Lbt").state; // inductor, 5 bands, light
    s.screen = ui::Screen::Marking;
    const std::string saved = ui::saveSettings(s);
    const ui::State back = ui::loadSettings(ui::State{}, saved);
    CHECK(back.theme == ui::Theme::Light);
    CHECK(back.screen == ui::Screen::Marking);
    CHECK(back.bands.part == Part::Inductor);
    CHECK(back.bands.count == 5);

    const ui::State junk = ui::loadSettings(ui::State{}, "theme = neon\nbands = 9\nnonsense\n= x\n");
    CHECK(junk == ui::State{});
}

TEST_CASE("command-line pre-fill wins over settings", "[ui][state]")
{
    const ui::State s = ui::initialState(
        ui::Launch{.bands = {Brown, Black, Red, Gold}, .marking = {}, .part = std::nullopt},
        "screen = marking\nbands = 5\n");
    CHECK(s.screen == ui::Screen::Bands);
    CHECK(s.bands.count == 4);
    CHECK(ui::bandsResult(s.bands).headline == "1 kΩ ±5%");

    const ui::State m = ui::initialState(ui::Launch{.bands = {}, .marking = "472", .part = Part::Capacitor}, "");
    CHECK(m.screen == ui::Screen::Marking);
    CHECK(m.marking.cursor == 3);
    CHECK(m.marking.part == Part::Capacitor);
}

TEST_CASE("m and F4 toggle the mouse, and the setting is saved", "[ui]")
{
    ui::State s;
    REQUIRE(s.mouse);
    ui::Effects fx;
    s = ui::update(s, term::Key::ch("m"), fx);
    CHECK_FALSE(s.mouse);
    CHECK(s.flash == "mouse off: drag selects text");
    CHECK(ui::saveSettings(s).find("mouse = off") != std::string::npos);
    s.screen = ui::Screen::Marking;
    s = ui::update(s, term::Key::f(4), fx);
    CHECK(s.mouse);
    CHECK(s.marking.text.empty()); // F4 isn't typed into the field
    CHECK_FALSE(ui::loadSettings(ui::State{}, "mouse = off\n").mouse);
}
