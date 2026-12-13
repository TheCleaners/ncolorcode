// SPDX-License-Identifier: MIT
#pragma once

// What the result card shows, worked out from the state but not yet laid
// out: the view decides where each piece goes and how it's styled.

#include <optional>
#include <string>
#include <vector>

#include "core/Bands.h"
#include "core/Colour.h"
#include "core/Value.h"
#include "ui/State.h"

namespace ncc::ui {

struct Result {
    enum class Status : std::uint8_t { Empty, Incomplete, Invalid, Ok };
    Status      status = Status::Empty;
    std::string headline;   // Ok: "4.7 kΩ ±5%"; otherwise what's missing or wrong
    std::string range;      // "4.465 kΩ … 4.935 kΩ"
    std::string series;     // "E24 ✓" / "not in E24, nearest 4.7 kΩ"
    bool        seriesOk = false;
    std::string how;        // marking: "3-digit resistor code: 47 × 10² Ω"
    std::vector<std::string> lines;  // notes, other readings, "also: …"
    std::string markings;   // "472 · 4701 · 4K7"
    std::string hint;       // "as an inductor: 4.7 mH"
    std::optional<std::vector<Colour>> bands; // marking: the same value as bands
    Part        bandsPart = Part::Resistor;
    std::string copy;       // clipboard text
};

[[nodiscard]] Result bandsResult(const BandsState &b, bool ascii = false);
[[nodiscard]] Result markingResult(const MarkingState &m, bool ascii = false);

} // namespace ncc::ui
