// SPDX-License-Identifier: MIT
#pragma once

// Terminal colour capability and SGR (escape-sequence) styling.
//
// Pure functions: detection takes the environment as an argument so it is
// unit-testable, and SGR generation returns strings. Nothing here writes to
// the terminal.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace ncc::term {

// How much colour the output may use (docs/ux.md §6).
enum class Level : std::uint8_t {
    Plain,     // no escape sequences at all (pipes, files, --color=never)
    Mono,      // attributes only (bold, dim, reverse): NO_COLOR, TERM=dumb
    Ansi16,
    Ansi256,
    TrueColor,
};

[[nodiscard]] std::string_view levelName(Level l) noexcept;
[[nodiscard]] std::optional<Level> parseLevel(std::string_view s) noexcept;

enum class ColorMode : std::uint8_t { Auto, Always, Never };

// Look up an environment variable; nullopt when unset.
using EnvLookup = std::function<std::optional<std::string>(std::string_view)>;

[[nodiscard]] EnvLookup processEnv();

// Decide the colour level for an output stream.
//   NCOLORCODE_COLOR=<level> forces a level (overrides everything but Never).
//   Never, or Auto on a non-tty, gives Plain.
//   NO_COLOR (non-empty) or TERM=dumb gives Mono.
//   COLORTERM=truecolor|24bit or TERM=*-direct gives TrueColor.
//   TERM=*256color* gives Ansi256; any other TERM gives Ansi16.
[[nodiscard]] Level detectLevel(ColorMode mode, bool isTty, const EnvLookup &env);

struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    friend bool operator==(const Rgb &, const Rgb &) = default;
};

[[nodiscard]] constexpr Rgb rgb(std::uint32_t hex) noexcept
{
    return {static_cast<std::uint8_t>(hex >> 16U), static_cast<std::uint8_t>(hex >> 8U),
            static_cast<std::uint8_t>(hex)};
}

// Nearest xterm-256 palette index (16 … 255: colour cube or grey ramp).
[[nodiscard]] int nearest256(Rgb c) noexcept;
// Nearest of the 16 basic ANSI colours (0 … 15, xterm defaults).
[[nodiscard]] int nearest16(Rgb c) noexcept;

// Black or white, whichever reads better on `bg`.
[[nodiscard]] Rgb contrastText(Rgb bg) noexcept;

namespace attr {
inline constexpr unsigned Bold      = 1U << 0U;
inline constexpr unsigned Dim       = 1U << 1U;
inline constexpr unsigned Reverse   = 1U << 2U;
inline constexpr unsigned Underline = 1U << 3U;
} // namespace attr

struct Style {
    std::optional<Rgb> fg;   // nullopt = terminal default
    std::optional<Rgb> bg;
    unsigned           attrs = 0;
    friend bool operator==(const Style &, const Style &) = default;
};

// The SGR sequence that sets `s` from a reset state ("\x1b[0;1;38;2;…m"),
// downgraded to `level`. Empty for Plain.
[[nodiscard]] std::string sgr(const Style &s, Level level);

// `text` wrapped in `s` and a trailing reset (just `text` for Plain).
[[nodiscard]] std::string styled(std::string_view text, const Style &s, Level level);

inline constexpr std::string_view kReset = "\x1b[0m";

} // namespace ncc::term
