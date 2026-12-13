// SPDX-License-Identifier: MIT
#include "ui/App.h"

#include <cstdio>
#include <print>
#include <fstream>
#include <sstream>
#include <system_error>

#include "term/Grid.h"
#include "term/Keys.h"
#include "term/Terminal.h"
#include "ui/View.h"

namespace ncc::ui {

namespace {

// How long a lone ESC may wait for the rest of a sequence.
constexpr int kEscTimeoutMs = 30;

std::string readFile(const std::filesystem::path &p)
{
    const std::ifstream in(p);
    if (!in)
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(const std::filesystem::path &p, const std::string &text)
{
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::trunc);
    out << text;
}

} // namespace

State initialState(const Launch &l, std::string_view settingsText)
{
    State s = loadSettings(State{}, settingsText);
    if (!l.bands.empty()) {
        s.screen = Screen::Bands;
        BandsState b;
        b.part = l.part.value_or(Part::Resistor);
        b.count = static_cast<int>(std::min<std::size_t>(l.bands.size(), kMaxBands));
        for (int i = 0; i < b.count; ++i)
            b.slots.at(static_cast<std::size_t>(i)) = l.bands[static_cast<std::size_t>(i)];
        b.focus = b.count - 1;
        s.bands = b;
    } else if (!l.marking.empty()) {
        s.screen = Screen::Marking;
        s.marking.text = l.marking;
        s.marking.cursor = l.marking.size();
        s.marking.part = l.part;
    } else if (l.part) {
        s.bands.part = *l.part;
        s.marking.part = l.part;
    }
    return s;
}

std::optional<std::filesystem::path> configPath(const term::EnvLookup &env)
{
    if (const auto xdg = env("XDG_CONFIG_HOME"); xdg && !xdg->empty())
        return std::filesystem::path(*xdg) / "ncolorcode" / "config";
    if (const auto home = env("HOME"); home && !home->empty())
        return std::filesystem::path(*home) / ".config" / "ncolorcode" / "config";
    return std::nullopt;
}

int run(const Launch &l, const AppEnv &env)
{
    State s = initialState(l, env.config ? readFile(*env.config) : std::string{});
    auto opened = term::Terminal::open(s.mouse);
    if (!opened) {
        std::println(stderr, "ncolorcode: {}", opened.error());
        return 2;
    }
    term::Terminal &tty = **opened;
    const ViewEnv venv{.level = env.level <= term::Level::Mono ? term::Level::Mono : env.level, .ascii = env.ascii};

    term::KeyDecoder keys;
    term::Grid shown;
    std::vector<Hit> hits;
    bool fullRedraw = true;
    std::string bytes;

    while (!s.quit) {
        const auto [w, h] = tty.size();
        Frame next = frame(s, w, h, venv);
        tty.write(fullRedraw ? term::render(next.grid, venv.level) : term::renderDiff(shown, next.grid, venv.level));
        shown = std::move(next.grid);
        hits = std::move(next.hits);
        fullRedraw = false;

        const auto ev = tty.wait(keys.pending() ? kEscTimeoutMs : -1, bytes);
        bool quiet = false;
        switch (ev) {
        case term::Terminal::Event::Input:   keys.feed(bytes); break;
        case term::Terminal::Event::Timeout: quiet = true; break;
        case term::Terminal::Event::Resize:  fullRedraw = true; break;
        case term::Terminal::Event::Quit:
        case term::Terminal::Event::Closed:  s.quit = true; break;
        }
        while (!s.quit) {
            const auto k = keys.next(quiet);
            if (!k)
                break;
            Effects fx;
            if (k->code == term::KeyCode::Mouse)
                s = click(std::move(s), k->mouse, hits);
            else
                s = update(std::move(s), *k, fx);
            tty.setMouse(s.mouse);
            if (fx.clipboard)
                tty.write(term::osc52(*fx.clipboard));
        }
    }
    if (env.config)
        writeFile(*env.config, saveSettings(s));
    return 0;
}

} // namespace ncc::ui
