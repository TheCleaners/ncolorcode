// SPDX-License-Identifier: MIT
#include "term/Grid.h"

#include <algorithm>
#include <format>
#include <stdexcept>

namespace ncc::term {

namespace {

std::size_t cpLength(unsigned char lead) noexcept
{
    if (lead < 0x80U) return 1;
    if ((lead & 0xE0U) == 0xC0U) return 2;
    if ((lead & 0xF0U) == 0xE0U) return 3;
    if ((lead & 0xF8U) == 0xF0U) return 4;
    return 1; // invalid: treat the byte as one cell
}

template <typename F>
void forEachCodePoint(std::string_view s, F &&f)
{
    std::size_t i = 0;
    while (i < s.size()) {
        const std::size_t n = std::min(cpLength(static_cast<unsigned char>(s[i])), s.size() - i);
        if (!f(s.substr(i, n)))
            return;
        i += n;
    }
}

std::string cup(int x, int y) { return std::format("\x1b[{};{}H", y + 1, x + 1); }

// Characters that are safe to put on the terminal as-is.
std::string_view printable(const std::string &ch)
{
    if (ch.empty() || static_cast<unsigned char>(ch[0]) < 0x20U || ch[0] == '\x7f')
        return " ";
    return ch;
}

std::string describe(const Style &s)
{
    const auto hex = [](const std::optional<Rgb> &c) {
        return c ? std::format("#{:02x}{:02x}{:02x}", c->r, c->g, c->b) : std::string("-");
    };
    std::string out = std::format("fg {} bg {}", hex(s.fg), hex(s.bg));
    if ((s.attrs & attr::Bold) != 0U)      out += " bold";
    if ((s.attrs & attr::Dim) != 0U)       out += " dim";
    if ((s.attrs & attr::Underline) != 0U) out += " underline";
    if ((s.attrs & attr::Reverse) != 0U)   out += " reverse";
    return out;
}

} // namespace

int textWidth(std::string_view utf8) noexcept
{
    int n = 0;
    forEachCodePoint(utf8, [&](std::string_view) { ++n; return true; });
    return n;
}

std::string_view truncateText(std::string_view utf8, int cells) noexcept
{
    std::size_t bytes = 0;
    int n = 0;
    forEachCodePoint(utf8, [&](std::string_view cp) {
        if (n >= cells)
            return false;
        bytes += cp.size();
        ++n;
        return true;
    });
    return utf8.substr(0, bytes);
}

Grid::Grid(int width, int height)
    : m_w(std::max(width, 0)), m_h(std::max(height, 0)),
      m_cells(static_cast<std::size_t>(m_w) * static_cast<std::size_t>(m_h))
{
}

const Cell &Grid::at(int x, int y) const
{
    if (!contains(x, y))
        throw std::out_of_range(std::format("cell ({}, {}) outside {}x{}", x, y, m_w, m_h));
    return m_cells[(static_cast<std::size_t>(y) * static_cast<std::size_t>(m_w)) + static_cast<std::size_t>(x)];
}

void Grid::set(int x, int y, std::string_view ch, const Style &style)
{
    if (!contains(x, y))
        return;
    Cell &c = m_cells[(static_cast<std::size_t>(y) * static_cast<std::size_t>(m_w)) + static_cast<std::size_t>(x)];
    c.ch = std::string(ch);
    c.style = style;
}

int Grid::put(int x, int y, std::string_view utf8, const Style &style, int maxX)
{
    const int limit = maxX < 0 ? m_w : std::min(maxX, m_w);
    forEachCodePoint(utf8, [&](std::string_view cp) {
        if (x >= limit)
            return false;
        set(x, y, cp, style);
        ++x;
        return true;
    });
    return x;
}

void Grid::fill(int x, int y, int w, int h, const Style &style)
{
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx)
            set(xx, yy, " ", style);
    }
}

void Grid::restyle(int x, int y, int w, int h, const Style &style)
{
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            if (contains(xx, yy))
                m_cells[(static_cast<std::size_t>(yy) * static_cast<std::size_t>(m_w)) + static_cast<std::size_t>(xx)].style = style;
        }
    }
}

std::string render(const Grid &g, Level level)
{
    std::string out = "\x1b[0m\x1b[2J";
    std::optional<Style> current;
    for (int y = 0; y < g.height(); ++y) {
        out += cup(0, y);
        for (int x = 0; x < g.width(); ++x) {
            const Cell &c = g.at(x, y);
            if (current != c.style) {
                out += level == Level::Plain ? std::string() : sgr(c.style, level);
                current = c.style;
            }
            out += printable(c.ch);
        }
    }
    out += kReset;
    return out;
}

std::string renderDiff(const Grid &prev, const Grid &next, Level level)
{
    if (prev.width() != next.width() || prev.height() != next.height())
        return render(next, level);
    std::string out;
    std::optional<Style> current;
    for (int y = 0; y < next.height(); ++y) {
        int cursorX = -1; // where the terminal cursor is on this row, if known
        for (int x = 0; x < next.width(); ++x) {
            const Cell &c = next.at(x, y);
            if (c == prev.at(x, y))
                continue;
            if (cursorX != x)
                out += cup(x, y);
            if (current != c.style) {
                out += level == Level::Plain ? std::string() : sgr(c.style, level);
                current = c.style;
            }
            out += printable(c.ch);
            cursorX = x + 1;
        }
    }
    if (!out.empty())
        out += kReset;
    return out;
}

std::string snapshot(const Grid &g)
{
    // Letters in order of first appearance, so unrelated changes don't
    // reshuffle the whole legend.
    std::vector<Style> styles;
    const auto letterFor = [&](const Style &s) {
        auto it = std::ranges::find(styles, s);
        if (it == styles.end()) {
            styles.push_back(s);
            it = styles.end() - 1;
        }
        static constexpr std::string_view kLetters =
            ".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        const auto i = static_cast<std::size_t>(it - styles.begin());
        return i < kLetters.size() ? kLetters[i] : '?';
    };
    letterFor(Style{}); // '.' is always the default style

    std::string text;
    std::string layer;
    for (int y = 0; y < g.height(); ++y) {
        std::string line;
        for (int x = 0; x < g.width(); ++x) {
            line += printable(g.at(x, y).ch);
            layer += letterFor(g.at(x, y).style);
        }
        // Trailing spaces are invisible in a diff; mark the right edge.
        text += line + "|\n";
        layer += '\n';
    }
    std::string legend;
    for (std::size_t i = 1; i < styles.size(); ++i)
        legend += std::format("{} {}\n", letterFor(styles[i]), describe(styles[i]));
    return std::format("{}x{}\n{}\n{}\n{}", g.width(), g.height(), text, layer, legend);
}

} // namespace ncc::term
