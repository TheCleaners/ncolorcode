// SPDX-License-Identifier: MIT
#pragma once

// Draws the TUI (docs/ux.md §2, §6, §7) into an in-memory grid. Pure: the
// same state, size and environment always give the same cells, which is what
// the golden snapshot tests rely on.

#include <vector>

#include "term/Colour.h"
#include "term/Grid.h"
#include "ui/State.h"

namespace ncc::ui {

struct ViewEnv {
    term::Level level = term::Level::TrueColor;
    bool        ascii = false; // non-UTF-8 locale: ASCII-only glyphs
};

// Layout tiers (docs/ux.md §7).
enum class Tier : std::uint8_t { Full, Medium, Compact, TooSmall };
[[nodiscard]] Tier tierFor(int width, int height) noexcept;

// The drawn screen and what is clickable on it.
struct Frame {
    term::Grid       grid;
    std::vector<Hit> hits;
};

[[nodiscard]] Frame frame(const State &s, int width, int height, const ViewEnv &env);
[[nodiscard]] term::Grid view(const State &s, int width, int height, const ViewEnv &env);

} // namespace ncc::ui
