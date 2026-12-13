// SPDX-License-Identifier: MIT
//
// Golden snapshots of the TUI (docs/ux.md §8): each case drives the state
// with keys, draws it at a size and colour level, and compares the grid's
// text + style layers with tests/golden/<name>.txt.
//
// After an intended change, regenerate with
//   NCOLORCODE_UPDATE_GOLDEN=1 ctest --preset debug -R golden
// and review the diff of tests/golden/ like any other change.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#include "term/Grid.h"
#include "term/Keys.h"
#include "ui/State.h"
#include "ui/View.h"

using namespace ncc;
using term::Key;
using term::KeyCode;
using term::Level;

namespace {

// "4 7 2 g" style key strings: single characters, plus <Tab>, <Enter>,
// <Esc>, <Up>, <Down>, <Left>, <Right>, <F1>, <F2>, <F3>, <BS>.
ui::State press(ui::State s, std::string_view keys)
{
    std::size_t i = 0;
    while (i < keys.size()) {
        Key k;
        if (keys[i] == '<') {
            const auto end = keys.find('>', i);
            const std::string_view name = keys.substr(i + 1, end - i - 1);
            i = end + 1;
            if (name == "Tab") k = Key::of(KeyCode::Tab);
            else if (name == "Enter") k = Key::of(KeyCode::Enter);
            else if (name == "Esc") k = Key::of(KeyCode::Escape);
            else if (name == "Up") k = Key::of(KeyCode::Up);
            else if (name == "Down") k = Key::of(KeyCode::Down);
            else if (name == "Left") k = Key::of(KeyCode::Left);
            else if (name == "Right") k = Key::of(KeyCode::Right);
            else if (name == "BS") k = Key::of(KeyCode::Backspace);
            else if (name == "F1") k = Key::f(1);
            else if (name == "F2") k = Key::f(2);
            else if (name == "F3") k = Key::f(3);
            else if (name == "sp") k = Key::ch(" ");
            else FAIL("unknown key " << name);
        } else {
            k = Key::ch(keys.substr(i, 1));
            ++i;
        }
        ui::Effects fx;
        s = ui::update(std::move(s), k, fx);
    }
    return s;
}

std::string readAll(const std::filesystem::path &p)
{
    const std::ifstream in(p);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void checkGolden(const std::string &name, const term::Grid &g)
{
    const std::filesystem::path path = std::filesystem::path(NCOLORCODE_GOLDEN_DIR) / (name + ".txt");
    const std::string actual = term::snapshot(g);
    const char *update = std::getenv("NCOLORCODE_UPDATE_GOLDEN"); // NOLINT(concurrency-mt-unsafe)
    if (update != nullptr && std::string_view(update) == "1") {
        std::ofstream(path) << actual;
        SUCCEED("updated " << path);
        return;
    }
    REQUIRE(std::filesystem::exists(path));
    const std::string expected = readAll(path);
    INFO("golden " << path << " differs; if the change is intended, rerun with NCOLORCODE_UPDATE_GOLDEN=1");
    CHECK(actual == expected);
}

term::Grid draw(const ui::State &s, int w, int h, Level level = Level::TrueColor, bool ascii = false)
{
    return ui::view(s, w, h, ui::ViewEnv{.level = level, .ascii = ascii});
}

} // namespace

TEST_CASE("golden: bands, empty, 80x24", "[ui][golden]")
{
    checkGolden("bands_empty_80x24", draw(ui::State{}, 80, 24));
}

TEST_CASE("golden: bands, 4.7k, full tier at each colour level", "[ui][golden]")
{
    const auto s = press(ui::State{}, "472g");
    checkGolden("bands_472g_80x24_truecolor", draw(s, 80, 24, Level::TrueColor));
    checkGolden("bands_472g_80x24_256", draw(s, 80, 24, Level::Ansi256));
    checkGolden("bands_472g_80x24_16", draw(s, 80, 24, Level::Ansi16));
    checkGolden("bands_472g_80x24_mono", draw(s, 80, 24, Level::Mono));
    checkGolden("bands_472g_80x24_ascii", draw(s, 80, 24, Level::Mono, true));
}

TEST_CASE("golden: bands, partly entered, medium tier", "[ui][golden]")
{
    checkGolden("bands_47_70x22", draw(press(ui::State{}, "47"), 70, 22));
}

TEST_CASE("golden: bands, 5 bands, compact tier", "[ui][golden]")
{
    checkGolden("bands_5band_50x16", draw(press(ui::State{}, "b<Left><Left><Left><Left>10221"), 50, 16));
}

TEST_CASE("golden: bands, 6 bands reversed, full tier", "[ui][golden]")
{
    // Entered back to front: brown red black black brown + tempco brown.
    checkGolden("bands_6band_reversed_100x30", draw(press(ui::State{}, "bb1100211"), 100, 30));
}

TEST_CASE("golden: MIL-PRF-15305 inductor", "[ui][golden]")
{
    checkGolden("bands_mil_inductor_80x24", draw(press(ui::State{}, "Lbs6g8s"), 80, 24));
}

TEST_CASE("golden: invalid bands", "[ui][golden]")
{
    checkGolden("bands_invalid_80x24", draw(press(ui::State{}, "gggg"), 80, 24));
}

TEST_CASE("golden: palette overlay", "[ui][golden]")
{
    checkGolden("bands_palette_80x24", draw(press(ui::State{}, "47<Enter>"), 80, 24));
}

TEST_CASE("golden: help overlay", "[ui][golden]")
{
    checkGolden("help_80x24", draw(press(ui::State{}, "?"), 80, 24));
}

TEST_CASE("golden: themes", "[ui][golden]")
{
    checkGolden("bands_472g_light", draw(press(ui::State{}, "472gt"), 80, 24));
    checkGolden("bands_472g_colourblind", draw(press(ui::State{}, "472gtt"), 80, 24));
}

TEST_CASE("golden: marking screen", "[ui][golden]")
{
    checkGolden("marking_empty_80x24", draw(press(ui::State{}, "<Tab>"), 80, 24));
    checkGolden("marking_2A104K_80x24", draw(press(ui::State{}, "<Tab>2A104K"), 80, 24));
    checkGolden("marking_4K7_64x20", draw(press(ui::State{}, "<Tab>4K7"), 64, 20));
    checkGolden("marking_01C_48x14", draw(press(ui::State{}, "<Tab>01C"), 48, 14));
    checkGolden("marking_bad_80x24", draw(press(ui::State{}, "<Tab>xyz"), 80, 24));
}

TEST_CASE("golden: terminal too small", "[ui][golden]")
{
    checkGolden("too_small_36x10", draw(ui::State{}, 36, 10));
}
