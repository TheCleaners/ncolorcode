// SPDX-License-Identifier: MIT
#pragma once

// An in-memory screen: a grid of cells, each one character with a style.
//
// The UI draws a frame into a Grid. Turning grids into escape sequences
// (render, renderDiff) and into reviewable text (snapshot) are pure
// functions, so the whole look of the app is testable without a terminal.
//
// Every glyph the UI uses is one cell wide (box drawing, blocks, Latin,
// Greek, µ Ω ± ×), so a cell holds exactly one code point. East Asian wide
// characters are not supported.

#include <string>
#include <string_view>
#include <vector>

#include "term/Colour.h"

namespace ncc::term {

struct Cell {
    std::string ch = " ";   // one UTF-8 code point
    Style       style;
    friend bool operator==(const Cell &, const Cell &) = default;
};

// Number of code points (= cells) in a UTF-8 string.
[[nodiscard]] int textWidth(std::string_view utf8) noexcept;

// The first `cells` cells' worth of a UTF-8 string.
[[nodiscard]] std::string_view truncateText(std::string_view utf8, int cells) noexcept;

class Grid {
public:
    Grid() = default;
    Grid(int width, int height);

    [[nodiscard]] int width() const noexcept { return m_w; }
    [[nodiscard]] int height() const noexcept { return m_h; }

    [[nodiscard]] const Cell &at(int x, int y) const;
    [[nodiscard]] bool contains(int x, int y) const noexcept { return x >= 0 && y >= 0 && x < m_w && y < m_h; }

    // Write text from (x, y), clipped at `maxX` (exclusive; default: the
    // right edge). Returns the column after the last cell written.
    int put(int x, int y, std::string_view utf8, const Style &style, int maxX = -1);

    // Set one cell (ignored when outside the grid).
    void set(int x, int y, std::string_view ch, const Style &style);

    // Fill a rectangle with spaces in `style`.
    void fill(int x, int y, int w, int h, const Style &style);

    // Change only the style of a rectangle, keeping the characters.
    void restyle(int x, int y, int w, int h, const Style &style);

    friend bool operator==(const Grid &, const Grid &) = default;

private:
    int m_w = 0;
    int m_h = 0;
    std::vector<Cell> m_cells;
};

// Escape sequences that draw `g` from scratch (clears the screen first).
[[nodiscard]] std::string render(const Grid &g, Level level);

// Escape sequences that turn the screen from `prev` into `next`. Falls back
// to render() when the sizes differ.
[[nodiscard]] std::string renderDiff(const Grid &prev, const Grid &next, Level level);

// A reviewable text form for golden tests: the characters, then a style
// layer with one letter per cell, then a legend of the letters.
[[nodiscard]] std::string snapshot(const Grid &g);

} // namespace ncc::term
