// SPDX-License-Identifier: MIT
#include "term/Colour.h"

#include <array>
#include <cstdlib>
#include <format>

namespace ncc::term {

namespace {

// xterm's default 16-colour palette.
constexpr std::array<Rgb, 16> kAnsi16{{
    {0, 0, 0},       {205, 0, 0},     {0, 205, 0},     {205, 205, 0},
    {0, 0, 238},     {205, 0, 205},   {0, 205, 205},   {229, 229, 229},
    {127, 127, 127}, {255, 0, 0},     {0, 255, 0},     {255, 255, 0},
    {92, 92, 255},   {255, 0, 255},   {0, 255, 255},   {255, 255, 255},
}};

constexpr std::array<int, 6> kCubeLevels{0, 95, 135, 175, 215, 255};

// Perceptually weighted squared distance ("redmean"), cheap and good enough
// to pick palette entries.
int distance(Rgb a, Rgb b) noexcept
{
    const int rm = (a.r + b.r) / 2;
    const int dr = a.r - b.r;
    const int dg = a.g - b.g;
    const int db = a.b - b.b;
    return ((512 + rm) * dr * dr / 256) + 4 * dg * dg + ((767 - rm) * db * db / 256);
}

int nearestCubeLevel(int v) noexcept
{
    int best = 0;
    for (int i = 1; i < 6; ++i) {
        if (std::abs(kCubeLevels.at(static_cast<std::size_t>(i)) - v)
            < std::abs(kCubeLevels.at(static_cast<std::size_t>(best)) - v))
            best = i;
    }
    return best;
}

bool contains(std::string_view hay, std::string_view needle) noexcept
{
    return hay.find(needle) != std::string_view::npos;
}

void appendColour(std::string &out, const Rgb &c, bool background, Level level)
{
    switch (level) {
    case Level::TrueColor:
        out += std::format(";{};2;{};{};{}", background ? 48 : 38, c.r, c.g, c.b);
        break;
    case Level::Ansi256:
        out += std::format(";{};5;{}", background ? 48 : 38, nearest256(c));
        break;
    case Level::Ansi16: {
        const int i = nearest16(c);
        const int base = (i < 8) ? (background ? 40 : 30) : (background ? 100 : 90);
        out += std::format(";{}", base + (i % 8));
        break;
    }
    case Level::Plain:
    case Level::Mono:
        break;
    }
}

} // namespace

std::string_view levelName(Level l) noexcept
{
    switch (l) {
    case Level::Plain:     return "plain";
    case Level::Mono:      return "mono";
    case Level::Ansi16:    return "16";
    case Level::Ansi256:   return "256";
    case Level::TrueColor: return "truecolor";
    }
    return {};
}

std::optional<Level> parseLevel(std::string_view s) noexcept
{
    if (s == "plain" || s == "none") return Level::Plain;
    if (s == "mono")                 return Level::Mono;
    if (s == "16" || s == "8")       return Level::Ansi16;
    if (s == "256")                  return Level::Ansi256;
    if (s == "truecolor" || s == "24bit") return Level::TrueColor;
    return std::nullopt;
}

EnvLookup processEnv()
{
    return [](std::string_view name) -> std::optional<std::string> {
        // getenv needs a NUL-terminated name.
        const std::string key(name);
        if (const char *v = std::getenv(key.c_str())) // NOLINT(concurrency-mt-unsafe): read-only, single-threaded startup
            return std::string(v);
        return std::nullopt;
    };
}

Level detectLevel(ColorMode mode, bool isTty, const EnvLookup &env)
{
    if (mode == ColorMode::Never)
        return Level::Plain;
    if (const auto forced = env("NCOLORCODE_COLOR")) {
        if (const auto l = parseLevel(*forced))
            return *l;
    }
    if (mode == ColorMode::Auto && !isTty)
        return Level::Plain;
    if (const auto nc = env("NO_COLOR"); nc && !nc->empty())
        return Level::Mono;

    const std::string term = env("TERM").value_or("");
    if (term == "dumb")
        return Level::Mono;
    if (const auto ct = env("COLORTERM"); ct && (*ct == "truecolor" || *ct == "24bit"))
        return Level::TrueColor;
    if (contains(term, "direct"))
        return Level::TrueColor;
    if (contains(term, "256color"))
        return Level::Ansi256;
    if (term.empty())
        return mode == ColorMode::Always ? Level::Ansi16 : Level::Mono;
    return Level::Ansi16;
}

int nearest256(Rgb c) noexcept
{
    const int ri = nearestCubeLevel(c.r);
    const int gi = nearestCubeLevel(c.g);
    const int bi = nearestCubeLevel(c.b);
    const auto lvl = [](int i) { return static_cast<std::uint8_t>(kCubeLevels.at(static_cast<std::size_t>(i))); };
    const Rgb cube{lvl(ri), lvl(gi), lvl(bi)};
    int best = 16 + 36 * ri + 6 * gi + bi;
    int bestD = distance(c, cube);

    // Grey ramp 232 … 255: 8, 18, … 238.
    for (int i = 0; i < 24; ++i) {
        const auto v = static_cast<std::uint8_t>(8 + 10 * i);
        const int d = distance(c, {v, v, v});
        if (d < bestD) {
            bestD = d;
            best = 232 + i;
        }
    }
    return best;
}

int nearest16(Rgb c) noexcept
{
    int best = 0;
    for (int i = 1; i < 16; ++i) {
        if (distance(c, kAnsi16.at(static_cast<std::size_t>(i)))
            < distance(c, kAnsi16.at(static_cast<std::size_t>(best))))
            best = i;
    }
    return best;
}

Rgb contrastText(Rgb bg) noexcept
{
    // Rec. 709 luma in 0 … 255 × 1000.
    const int luma = 2126 * bg.r + 7152 * bg.g + 722 * bg.b;
    return luma > 140 * 10000 ? Rgb{0, 0, 0} : Rgb{255, 255, 255};
}

std::string sgr(const Style &s, Level level)
{
    if (level == Level::Plain)
        return {};
    std::string out = "\x1b[0";
    if ((s.attrs & attr::Bold) != 0U)      out += ";1";
    if ((s.attrs & attr::Dim) != 0U)       out += ";2";
    if ((s.attrs & attr::Underline) != 0U) out += ";4";
    if ((s.attrs & attr::Reverse) != 0U)   out += ";7";
    if (s.fg) appendColour(out, *s.fg, false, level);
    if (s.bg) appendColour(out, *s.bg, true, level);
    out += 'm';
    return out;
}

std::string styled(std::string_view text, const Style &s, Level level)
{
    if (level == Level::Plain)
        return std::string(text);
    return sgr(s, level) + std::string(text) + std::string(kReset);
}

} // namespace ncc::term
