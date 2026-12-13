// SPDX-License-Identifier: MIT
#pragma once

// The interactive app: the event loop around update() and view().

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Bands.h"
#include "core/Colour.h"
#include "term/Colour.h"
#include "ui/State.h"

namespace ncc::ui {

// What the command line pre-fills (nco -i …).
struct Launch {
    std::vector<Colour> bands;    // non-empty: open Bands with these
    std::string         marking;  // non-empty: open Marking with this text
    std::optional<Part> part;
};

// Saved settings first, then whatever the command line asked for.
[[nodiscard]] State initialState(const Launch &l, std::string_view settingsText);

// $XDG_CONFIG_HOME/ncolorcode/config, or ~/.config/ncolorcode/config.
[[nodiscard]] std::optional<std::filesystem::path> configPath(const term::EnvLookup &env);

struct AppEnv {
    term::Level level = term::Level::TrueColor;
    bool        ascii = false;
    std::optional<std::filesystem::path> config;
};

// Run until the user quits. Returns the process exit code; errors (no tty)
// are reported on stderr.
int run(const Launch &l, const AppEnv &env);

} // namespace ncc::ui
