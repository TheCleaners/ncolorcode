// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "term/Keys.h"

using namespace ncc::term;

namespace {

std::vector<std::string> decode(std::string_view bytes, bool quiet = true)
{
    KeyDecoder d;
    d.feed(bytes);
    std::vector<std::string> out;
    while (const auto k = d.next(quiet))
        out.push_back(keyName(*k));
    return out;
}

using V = std::vector<std::string>;

} // namespace

TEST_CASE("plain characters and control keys", "[keys]")
{
    CHECK(decode("4 7g") == V{"4", " ", "7", "g"});
    CHECK(decode("\r\n\t\x7f\x08") == V{"Enter", "Tab", "Backspace", "Backspace"});
    CHECK(decode("\r\r") == V{"Enter", "Enter"});
    CHECK(decode("\x03\x19") == V{"Ctrl-c", "Ctrl-y"});
}

TEST_CASE("UTF-8 text is one key per character", "[keys]")
{
    CHECK(decode("4µ" "7Ω") == V{"4", "µ", "7", "Ω"});
}

TEST_CASE("CSI and SS3 sequences", "[keys]")
{
    CHECK(decode("\x1b[A\x1b[B\x1b[C\x1b[D") == V{"Up", "Down", "Right", "Left"});
    CHECK(decode("\x1bOA\x1bOH\x1bOF") == V{"Up", "Home", "End"});
    CHECK(decode("\x1b[H\x1b[F\x1b[1~\x1b[4~") == V{"Home", "End", "Home", "End"});
    CHECK(decode("\x1b[3~\x1b[2~\x1b[5~\x1b[6~") == V{"Delete", "Insert", "PageUp", "PageDown"});
    CHECK(decode("\x1bOP\x1bOQ\x1bOR\x1b[15~\x1b[24~") == V{"F1", "F2", "F3", "F5", "F12"});
    CHECK(decode("\x1b[[A") == V{"F1"}); // Linux console
    CHECK(decode("\x1b[Z") == V{"Shift-Tab"});
    CHECK(decode("\x1b[1;5C") == V{"Right"}); // modifiers ignored
}

TEST_CASE("lone ESC waits until the input goes quiet", "[keys]")
{
    KeyDecoder d;
    d.feed("\x1b");
    CHECK_FALSE(d.next(false));
    CHECK(d.pending());
    const auto k = d.next(true);
    REQUIRE(k);
    CHECK(k->code == KeyCode::Escape);
    CHECK_FALSE(d.pending());
}

TEST_CASE("sequences split across reads are joined", "[keys]")
{
    KeyDecoder d;
    d.feed("\x1b[");
    CHECK_FALSE(d.next(false));
    d.feed("1");
    CHECK_FALSE(d.next(false));
    d.feed("5~x");
    CHECK(keyName(*d.next(false)) == "F5");
    CHECK(keyName(*d.next(false)) == "x");

    d.feed("\xc2"); // half of µ
    CHECK_FALSE(d.next(false));
    d.feed("\xb5");
    CHECK(keyName(*d.next(false)) == "µ");
}

TEST_CASE("Alt and ESC ESC", "[keys]")
{
    CHECK(decode("\x1bx") == V{"Alt-x"});
    CHECK(decode("\x1b\x1b[A") == V{"Esc", "Up"});
}

TEST_CASE("SGR mouse reports", "[keys]")
{
    KeyDecoder d;
    d.feed("\x1b[<0;10;5M\x1b[<0;10;5m\x1b[<65;1;1M");
    const auto press = d.next();
    REQUIRE(press);
    CHECK(press->code == KeyCode::Mouse);
    CHECK(press->mouse == MouseEvent{.button = 0, .x = 9, .y = 4, .press = true});
    CHECK_FALSE(d.next()->mouse.press);
    CHECK(d.next()->mouse.button == 65);
}

TEST_CASE("junk is dropped, not fatal", "[keys]")
{
    CHECK(decode("\x1b[99~a") == V{"a"});
    CHECK(decode("\x80" "a") == V{"a"});
    CHECK(decode("\x1b[12", true).empty()); // broken sequence when quiet
}
