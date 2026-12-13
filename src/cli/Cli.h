// SPDX-License-Identifier: MIT
#pragma once

// The one-shot command line (docs/ux.md §4), as a pure function: arguments
// in, text and an exit code out. main() supplies the environment-dependent
// bits (colour level, UTF-8 or ASCII) and writes the result.

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "term/Colour.h"
#include "ui/App.h"

namespace ncc::cli {

struct Output {
    std::string out;   // stdout
    std::string err;   // stderr
    int         exitCode = 0; // 0 decoded, 1 not valid, 2 usage error
    // Set when the arguments ask for the interactive app instead: main()
    // runs it with these pre-fills and colour mode.
    std::optional<ui::Launch> tui;
    term::ColorMode           color = term::ColorMode::Auto;
};

struct Environment {
    std::string_view prog = "ncolorcode"; // argv[0] basename, for messages
    bool ascii = false;                   // non-UTF-8 locale
    bool interactive = false;             // stdin and stdout are terminals
    // Colour level for stdout, given the --color mode the arguments asked for.
    std::function<term::Level(term::ColorMode)> levelFor =
        [](term::ColorMode) { return term::Level::Plain; };
};

// `args` excludes argv[0].
[[nodiscard]] Output run(std::span<const std::string_view> args, const Environment &env);

} // namespace ncc::cli
