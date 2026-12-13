// SPDX-License-Identifier: MIT
#include "term/Keys.h"

#include <charconv>
#include <format>
#include <vector>

// Sequences handled (xterm and its descendants, the Linux console, tmux):
//   CSI A B C D H F            arrows, Home, End (with optional ";mod")
//   CSI n ~                    1/7 Home, 2 Insert, 3 Delete, 4/8 End, 5/6 PgUp/PgDn,
//                              11–15, 17–21, 23–24 F1–F12
//   CSI P Q R S (with mods)    F1–F4
//   CSI Z                      Shift-Tab
//   CSI < b ; x ; y M|m        SGR mouse (mode 1006)
//   CSI [ A–E                  Linux console F1–F5
//   SS3 P Q R S, A–D, H F      F1–F4, arrows, Home/End (application mode)
//   ESC <char>                 Alt + char

namespace ncc::term {

namespace {

constexpr char kEsc = '\x1b';

std::size_t utf8Length(unsigned char lead) noexcept
{
    if (lead < 0x80U) return 1;
    if ((lead & 0xE0U) == 0xC0U) return 2;
    if ((lead & 0xF0U) == 0xE0U) return 3;
    if ((lead & 0xF8U) == 0xF0U) return 4;
    return 0; // continuation or invalid lead byte
}

std::vector<int> params(std::string_view s)
{
    std::vector<int> out;
    while (true) {
        const auto cut = s.find(';');
        const std::string_view p = s.substr(0, cut);
        int v = 0;
        std::from_chars(p.data(), p.data() + p.size(), v);
        out.push_back(v);
        if (cut == std::string_view::npos)
            break;
        s.remove_prefix(cut + 1);
    }
    return out;
}

std::optional<Key> tildeKey(int n)
{
    switch (n) {
    case 1: case 7: return Key::of(KeyCode::Home);
    case 2:         return Key::of(KeyCode::Insert);
    case 3:         return Key::of(KeyCode::Delete);
    case 4: case 8: return Key::of(KeyCode::End);
    case 5:         return Key::of(KeyCode::PageUp);
    case 6:         return Key::of(KeyCode::PageDown);
    case 11: case 12: case 13: case 14: case 15: return Key::f(n - 10);
    case 17: case 18: case 19: case 20: case 21: return Key::f(n - 11);
    case 23: case 24: return Key::f(n - 12);
    default:        return std::nullopt;
    }
}

std::optional<Key> letterKey(char c)
{
    switch (c) {
    case 'A': return Key::of(KeyCode::Up);
    case 'B': return Key::of(KeyCode::Down);
    case 'C': return Key::of(KeyCode::Right);
    case 'D': return Key::of(KeyCode::Left);
    case 'H': return Key::of(KeyCode::Home);
    case 'F': return Key::of(KeyCode::End);
    case 'P': return Key::f(1);
    case 'Q': return Key::f(2);
    case 'R': return Key::f(3);
    case 'S': return Key::f(4);
    case 'Z': return Key::of(KeyCode::BackTab);
    default:  return std::nullopt;
    }
}

} // namespace

std::string keyName(const Key &k)
{
    std::string base;
    switch (k.code) {
    case KeyCode::Char:      base = k.text; break;
    case KeyCode::Ctrl:      base = "Ctrl-" + k.text; break;
    case KeyCode::Enter:     base = "Enter"; break;
    case KeyCode::Tab:       base = "Tab"; break;
    case KeyCode::BackTab:   base = "Shift-Tab"; break;
    case KeyCode::Backspace: base = "Backspace"; break;
    case KeyCode::Delete:    base = "Delete"; break;
    case KeyCode::Insert:    base = "Insert"; break;
    case KeyCode::Escape:    base = "Esc"; break;
    case KeyCode::Up:        base = "Up"; break;
    case KeyCode::Down:      base = "Down"; break;
    case KeyCode::Left:      base = "Left"; break;
    case KeyCode::Right:     base = "Right"; break;
    case KeyCode::Home:      base = "Home"; break;
    case KeyCode::End:       base = "End"; break;
    case KeyCode::PageUp:    base = "PageUp"; break;
    case KeyCode::PageDown:  base = "PageDown"; break;
    case KeyCode::F:         base = std::format("F{}", k.fn); break;
    case KeyCode::Mouse:
        base = std::format("Mouse{}({},{}){}", k.mouse.button, k.mouse.x, k.mouse.y, k.mouse.press ? "" : "up");
        break;
    }
    return k.alt ? "Alt-" + base : base;
}

std::optional<Key> KeyDecoder::utf8(std::size_t at, bool alt)
{
    const auto lead = static_cast<unsigned char>(m_buf[at]);
    const std::size_t len = utf8Length(lead);
    if (len == 0) { // stray continuation byte: drop it
        m_buf.erase(0, at + 1);
        return std::nullopt;
    }
    if (m_buf.size() < at + len)
        return std::nullopt; // wait for the rest
    Key k = Key::ch(std::string_view(m_buf).substr(at, len));
    k.alt = alt;
    m_buf.erase(0, at + len);
    return k;
}

std::optional<Key> KeyDecoder::csi(bool quiet)
{
    // ESC [ params intermediates final(0x40–0x7E)
    std::size_t i = 2;
    // Linux console F1–F5: ESC [ [ A … E
    if (m_buf.size() >= 3 && m_buf[2] == '[') {
        if (m_buf.size() < 4) {
            if (quiet) m_buf.clear();
            return std::nullopt;
        }
        const char c = m_buf[3];
        m_buf.erase(0, 4);
        if (c >= 'A' && c <= 'E')
            return Key::f(c - 'A' + 1);
        return std::nullopt;
    }
    while (i < m_buf.size() && (m_buf[i] < 0x40 || m_buf[i] > 0x7E))
        ++i;
    if (i >= m_buf.size()) {
        if (quiet) m_buf.clear(); // a broken sequence: drop it
        return std::nullopt;
    }
    const char final = m_buf[i];
    const std::string body = m_buf.substr(2, i - 2);
    m_buf.erase(0, i + 1);

    if (body.starts_with('<') && (final == 'M' || final == 'm')) {
        const auto p = params(std::string_view(body).substr(1));
        if (p.size() != 3)
            return std::nullopt;
        Key k = Key::of(KeyCode::Mouse);
        k.mouse = {.button = p[0], .x = p[1] - 1, .y = p[2] - 1, .press = final == 'M'};
        return k;
    }
    if (final == '~')
        return tildeKey(params(body).front());
    return letterKey(final); // modifiers ("1;5C") are ignored
}

std::optional<Key> KeyDecoder::ss3(bool quiet)
{
    if (m_buf.size() < 3) {
        if (quiet) {
            m_buf.erase(0, 2);
            return Key{.code = KeyCode::Char, .text = "O", .fn = 0, .alt = true, .mouse = {}};
        }
        return std::nullopt;
    }
    const char c = m_buf[2];
    m_buf.erase(0, 3);
    return letterKey(c);
}

std::optional<Key> KeyDecoder::next(bool quiet)
{
    while (!m_buf.empty()) {
        const auto c = static_cast<unsigned char>(m_buf[0]);
        if (c == static_cast<unsigned char>(kEsc)) {
            if (m_buf.size() == 1) {
                if (!quiet)
                    return std::nullopt;
                m_buf.clear();
                return Key::of(KeyCode::Escape);
            }
            if (m_buf[1] == '[') {
                // A dropped or unknown sequence yields nothing; keep going.
                const std::size_t before = m_buf.size();
                if (auto k = csi(quiet))
                    return k;
                if (m_buf.size() == before)
                    return std::nullopt; // incomplete
                continue;
            }
            if (m_buf[1] == 'O') {
                const std::size_t before = m_buf.size();
                if (auto k = ss3(quiet))
                    return k;
                if (m_buf.size() == before)
                    return std::nullopt;
                continue;
            }
            if (m_buf[1] == kEsc) { // ESC ESC: the first one is Escape
                m_buf.erase(0, 1);
                return Key::of(KeyCode::Escape);
            }
            // Alt + key
            const auto b1 = static_cast<unsigned char>(m_buf[1]);
            if (b1 < 0x20U || b1 == 0x7FU) {
                m_buf.erase(0, 1);
                return Key::of(KeyCode::Escape);
            }
            const std::size_t before = m_buf.size();
            if (auto k = utf8(1, true))
                return k;
            if (m_buf.size() == before) {
                if (!quiet)
                    return std::nullopt;
                m_buf.erase(0, 1);
                return Key::of(KeyCode::Escape);
            }
            continue;
        }
        if (c == '\r' || c == '\n') {
            m_buf.erase(0, 1);
            // CR LF from a paste counts once.
            if (c == '\r' && !m_buf.empty() && m_buf[0] == '\n')
                m_buf.erase(0, 1);
            return Key::of(KeyCode::Enter);
        }
        if (c == '\t') { m_buf.erase(0, 1); return Key::of(KeyCode::Tab); }
        if (c == 0x7FU || c == 0x08U) { m_buf.erase(0, 1); return Key::of(KeyCode::Backspace); }
        if (c >= 0x01U && c <= 0x1AU) {
            m_buf.erase(0, 1);
            return Key::ctrl(static_cast<char>('a' + (c - 1U)));
        }
        if (c < 0x20U) { // NUL, Ctrl-\ ] ^ _: ignored
            m_buf.erase(0, 1);
            continue;
        }
        const std::size_t before = m_buf.size();
        if (auto k = utf8(0, false))
            return k;
        if (m_buf.size() == before) {
            if (!quiet)
                return std::nullopt;
            m_buf.clear(); // a truncated character that will never complete
        }
    }
    return std::nullopt;
}

} // namespace ncc::term
