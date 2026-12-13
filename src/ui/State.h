// SPDX-License-Identifier: MIT
#pragma once

// The TUI's whole state, and the pure function that changes it
// (docs/ux.md §2, §5, §8): State + Key → State. Everything the user can do
// from the keyboard is testable by feeding keys to update().

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/Bands.h"
#include "core/Colour.h"
#include "term/Keys.h"

namespace ncc::ui {

enum class Screen : std::uint8_t { Bands, Marking };
enum class Theme : std::uint8_t { Dark, Light, Colourblind, Mono };
enum class Overlay : std::uint8_t { None, Help, Palette };

[[nodiscard]] std::string_view themeName(Theme t) noexcept;
[[nodiscard]] std::optional<Theme> parseTheme(std::string_view s) noexcept;

inline constexpr int kMaxBands = 6;

struct BandsState {
    Part part = Part::Resistor;
    int  count = 4;
    std::array<std::optional<Colour>, kMaxBands> slots{};
    int  focus = 0;
    friend bool operator==(const BandsState &, const BandsState &) = default;
};

struct MarkingState {
    std::string         text;
    std::size_t         cursor = 0;   // byte offset into text, on a code-point boundary
    std::optional<Part> part;         // nullopt = auto
    friend bool operator==(const MarkingState &, const MarkingState &) = default;
};

struct State {
    Screen       screen = Screen::Bands;
    BandsState   bands;
    MarkingState marking;
    Overlay      overlay = Overlay::None;
    int          paletteIndex = 0;  // highlighted row in the palette overlay
    Theme        theme = Theme::Dark;
    std::string  flash;             // one-shot message ("copied 4.7 kΩ ±5%")
    bool         quit = false;
    friend bool operator==(const State &, const State &) = default;
};

// What update() asks the outside world to do.
struct Effects {
    std::optional<std::string> clipboard; // copy via OSC 52
};

[[nodiscard]] State update(State s, const term::Key &key, Effects &fx);

// --- band-slot model (shared by update() and the view) ---------------------

struct SlotRole {
    BandRole   role = BandRole::Digit;
    BandScheme scheme = BandScheme::Iec60062;
};

// The band counts a part can have, in `b` cycling order.
[[nodiscard]] std::span<const int> bandCounts(Part p) noexcept;

// What each slot means for the current part, count and (for inductors) the
// first band: a silver first band on an inductor means MIL-PRF-15305.
[[nodiscard]] std::vector<SlotRole> slotRoles(const BandsState &b);

// The colours ↑↓ and the palette offer for a slot, in palette order.
[[nodiscard]] std::vector<Colour> validColours(const BandsState &b, int slot);

// What a colour means in a slot role: "4", "×100", "±5%", "50 ppm/K",
// "decimal point", "MIL identifier".
[[nodiscard]] std::string colourMeaning(Colour c, SlotRole r, bool ascii = false);

// "1st digit", "multiplier", "tolerance", …
[[nodiscard]] std::string slotTitle(const BandsState &b, int slot);

// The entered bands, or nullopt while any slot is empty.
[[nodiscard]] std::optional<std::vector<Colour>> enteredBands(const BandsState &b);

// --- settings persisted between runs (docs/ux.md §5) ------------------------

[[nodiscard]] std::string saveSettings(const State &s);
[[nodiscard]] State loadSettings(State s, std::string_view text);

} // namespace ncc::ui
