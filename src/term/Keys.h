// SPDX-License-Identifier: MIT
#pragma once

// Terminal input decoding: raw bytes from a terminal in raw mode → keys.
//
// Pure and incremental: feed() whatever read() returned, then call next()
// until it returns nothing. A lone ESC is ambiguous (the Escape key, or the
// start of a sequence whose remaining bytes haven't arrived yet), so next()
// holds it back unless told the input has gone quiet (`quiet == true`); the
// event loop passes that after a short timeout.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ncc::term {

enum class KeyCode : std::uint8_t {
    Char,       // printable text in Key::text (one UTF-8 code point)
    Ctrl,       // Ctrl + letter, lowercase letter in Key::text ("y" for Ctrl-Y)
    Enter, Tab, BackTab, Backspace, Delete, Insert, Escape,
    Up, Down, Left, Right, Home, End, PageUp, PageDown,
    F,          // function key, number in Key::fn
    Mouse,      // SGR mouse report, see Key::mouse
};

struct MouseEvent {
    int  button = 0;     // 0 left, 1 middle, 2 right, 64 wheel up, 65 wheel down
    int  x = 0, y = 0;   // 0-based cell
    bool press = true;   // false on release
    friend bool operator==(const MouseEvent &, const MouseEvent &) = default;
};

struct Key {
    KeyCode     code = KeyCode::Char;
    std::string text;    // Char: the character; Ctrl: the letter
    int         fn = 0;  // F: 1 … 12
    bool        alt = false;
    MouseEvent  mouse;

    friend bool operator==(const Key &, const Key &) = default;

    [[nodiscard]] static Key ch(std::string_view utf8) { return {.code = KeyCode::Char, .text = std::string(utf8), .fn = 0, .alt = false, .mouse = {}}; }
    [[nodiscard]] static Key ctrl(char letter) { return {.code = KeyCode::Ctrl, .text = std::string(1, letter), .fn = 0, .alt = false, .mouse = {}}; }
    [[nodiscard]] static Key of(KeyCode c) { return {.code = c, .text = {}, .fn = 0, .alt = false, .mouse = {}}; }
    [[nodiscard]] static Key f(int n) { return {.code = KeyCode::F, .text = {}, .fn = n, .alt = false, .mouse = {}}; }

    [[nodiscard]] bool is(std::string_view c) const noexcept { return code == KeyCode::Char && !alt && text == c; }
};

// For test names and debugging: "a", "Ctrl-Y", "Up", "F1", "Alt-x".
[[nodiscard]] std::string keyName(const Key &k);

class KeyDecoder {
public:
    void feed(std::string_view bytes) { m_buf.append(bytes); }

    // The next complete key, or nothing if more bytes are needed. With
    // `quiet`, an incomplete escape sequence is flushed: a lone ESC becomes
    // the Escape key and anything unrecognisable is dropped.
    [[nodiscard]] std::optional<Key> next(bool quiet = false);

    // True while an incomplete sequence is buffered (the caller should poll
    // with a short timeout and then call next(true)).
    [[nodiscard]] bool pending() const noexcept { return !m_buf.empty(); }

private:
    std::optional<Key> csi(bool quiet);
    std::optional<Key> ss3(bool quiet);
    std::optional<Key> utf8(std::size_t at, bool alt);

    std::string m_buf;
};

} // namespace ncc::term
