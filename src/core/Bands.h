// SPDX-License-Identifier: MIT
#pragma once

// Colour-band decoding for resistors and inductors (docs/ux.md §2.1, §3).
//
// decodeBands() tries every plausible reading of a band sequence (both
// reading directions; later also alternative layouts) and returns them ranked,
// valid readings first. Invalid readings are kept, with the reason, so the UI
// can say "reversed: not valid (gold can't be a digit band)".

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/Colour.h"
#include "core/Value.h"

namespace ncc {

enum class Part : std::uint8_t { Resistor, Inductor, Capacitor };

[[nodiscard]] std::string_view partName(Part p) noexcept;
[[nodiscard]] Unit unitFor(Part p) noexcept;

enum class BandRole : std::uint8_t { Digit, Multiplier, Tolerance, Tempco };

[[nodiscard]] std::string_view roleName(BandRole r) noexcept;

// The role of each band, for a given band count (3 … 6). Empty when the count
// has no standard layout.
[[nodiscard]] std::span<const BandRole> bandLayout(int bandCount) noexcept;

// Can this colour appear in this role at all? (Drives the TUI palette.)
[[nodiscard]] bool colourValidFor(Colour c, BandRole r) noexcept;

struct BandReading {
    Part        part = Part::Resistor;
    Value       value;                 // in Ω or H
    int         toleranceCentiPct = 0; // ±5 % == 500
    char        toleranceLetter = '\0';
    bool        toleranceImplied = false; // no tolerance band: ±20 %
    std::optional<int> tempcoPpm;
    bool        zeroOhm = false;       // single black band
    unsigned    series = 0;            // seriesMembership(value)
    bool        inExpectedSeries = false; // member of seriesForTolerance()
    std::vector<std::string> notes;    // shown as-is under the result
};

struct BandError {
    int         band = 0;              // 0-based, in the order the user entered
    std::string message;               // "gold can't be a digit band"
};

struct BandCandidate {
    bool reversed = false;             // read from the other end
    std::expected<BandReading, BandError> reading;
    int  score = 0;                    // higher is more plausible (valid only)
};

struct BandDecode {
    std::vector<BandCandidate> candidates; // best first; invalid ones last

    [[nodiscard]] const BandReading *best() const noexcept
    {
        return (!candidates.empty() && candidates.front().reading)
            ? &*candidates.front().reading
            : nullptr;
    }
};

// Decode a complete band sequence as entered (band 1 first). Fails outright
// (no candidates) when the band count can't be decoded at all.
[[nodiscard]] std::expected<BandDecode, std::string>
decodeBands(std::span<const Colour> bands, Part part);

} // namespace ncc
