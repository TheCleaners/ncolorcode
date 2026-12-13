// SPDX-License-Identifier: MIT
#include "cli/Cli.h"

#include <expected>
#include <format>
#include <optional>
#include <vector>

#include "core/Bands.h"
#include "core/Colour.h"
#include "core/ESeries.h"
#include "core/Value.h"
#include "core/Version.h"
#include "ui/Palette.h"

namespace ncc::cli {

namespace {

using term::Level;
using term::Style;
using term::styled;

struct Glyphs {
    std::string_view ellipsis;
    std::string_view check;
    std::string_view lead;
    std::string_view arrow;
};

Glyphs glyphs(bool ascii) noexcept
{
    if (ascii)
        return {.ellipsis = "...", .check = "ok", .lead = "--", .arrow = "->"};
    return {.ellipsis = "…", .check = "✓", .lead = "━━", .arrow = "→"};
}

struct Options {
    term::ColorMode               color = term::ColorMode::Auto;
    std::optional<Part>           part;
    bool                          help = false;
    bool                          version = false;
    std::vector<std::string_view> positional;
};

std::optional<Part> parsePart(std::string_view s) noexcept
{
    if (s == "r" || s == "resistor")  return Part::Resistor;
    if (s == "l" || s == "inductor")  return Part::Inductor;
    if (s == "c" || s == "capacitor") return Part::Capacitor;
    return std::nullopt;
}

std::optional<term::ColorMode> parseColorMode(std::string_view s) noexcept
{
    if (s == "auto")   return term::ColorMode::Auto;
    if (s == "always") return term::ColorMode::Always;
    if (s == "never")  return term::ColorMode::Never;
    return std::nullopt;
}

std::expected<Options, std::string> parseArgs(std::span<const std::string_view> args)
{
    Options o;
    bool onlyPositional = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view a = args[i];
        if (onlyPositional || a.size() < 2 || !a.starts_with('-')) {
            o.positional.push_back(a);
            continue;
        }
        // An option's value: "--opt=value" or the next argument.
        const auto valueOf = [&](std::string_view name) -> std::expected<std::string_view, std::string> {
            if (a.size() > name.size() && a[name.size()] == '=')
                return a.substr(name.size() + 1);
            if (i + 1 < args.size())
                return args[++i];
            return std::unexpected(std::format("{} needs a value", name));
        };
        if (a == "--") {
            onlyPositional = true;
        } else if (a == "-h" || a == "--help") {
            o.help = true;
        } else if (a == "-V" || a == "--version") {
            o.version = true;
        } else if (a == "--color" || a.starts_with("--color=")) {
            const auto v = valueOf("--color");
            if (!v)
                return std::unexpected(v.error());
            const auto mode = parseColorMode(*v);
            if (!mode)
                return std::unexpected(std::format("--color must be auto, always or never, not '{}'", *v));
            o.color = *mode;
        } else if (a == "-t" || a == "--type" || a.starts_with("--type=")) {
            const auto v = valueOf(a == "-t" ? "-t" : "--type");
            if (!v)
                return std::unexpected(v.error());
            const auto part = parsePart(*v);
            if (!part)
                return std::unexpected(std::format("--type must be r, l or c, not '{}'", *v));
            o.part = part;
        } else {
            return std::unexpected(std::format("unknown option '{}'", a));
        }
    }
    return o;
}

// "ye-vt-rd-gd" and "ye vt rd gd" both become {ye, vt, rd, gd}.
std::vector<std::string_view> splitTokens(std::span<const std::string_view> positional)
{
    std::vector<std::string_view> out;
    for (std::string_view arg : positional) {
        while (!arg.empty()) {
            const auto cut = arg.find_first_of("-,/+");
            const std::string_view tok = arg.substr(0, cut);
            if (!tok.empty())
                out.push_back(tok);
            if (cut == std::string_view::npos)
                break;
            arg.remove_prefix(cut + 1);
        }
    }
    return out;
}

std::string usage(std::string_view prog, bool ascii)
{
    const Glyphs g = glyphs(ascii);
    const FormatOptions fo{.ascii = ascii};
    std::string s;
    s += std::format("Usage: {} [OPTIONS] BAND...\n", prog);
    s += "Decode electronic component colour bands.\n\n";
    s += std::format("  {} yellow violet red gold      {} {} {}\n", prog, g.arrow,
                     formatValue(makeValue(47, 2), Unit::Ohm, fo), formatTolerance(500, fo));
    s += std::format("  {} ye-vt-rd-gd                 IEC 60757 codes, any separator\n", prog);
    s += std::format("  {} -t l brown black red gold   read as an inductor\n\n", prog);
    s += "Options:\n"
         "  -t, --type r|l|c   part type: resistor (default), inductor, capacitor\n"
         "      --color=WHEN   auto (default), always or never; NO_COLOR is honoured\n"
         "  -h, --help         show this help\n"
         "  -V, --version      show the version\n\n"
         "Colours: black brown red orange yellow green blue violet grey white\n"
         "         gold silver pink none\n"
         "     or: BK BN RD OG YE GN BU VT GY WH GD SR PK\n\n"
         "Exit status: 0 decoded, 1 not a valid code, 2 usage error.\n"
         "Printed markings (472, 4K7, 104J...), value lookup and the interactive\n"
         "TUI are still being built.\n";
    return s;
}

// The resistor drawn in one line: leads, body, and each band showing its
// IEC code (so the paint is never the only cue). Sets `width` to its cells.
std::string swatch(std::span<const Colour> bands, Level lvl, const Glyphs &g, int &width)
{
    const int n = static_cast<int>(bands.size());
    // Real parts leave a wider gap before the tolerance band.
    const int tolIndex = (n == 4 || n == 5) ? n - 1 : (n == 6 ? n - 2 : -1);
    const term::Rgb body = ui::bodyRgb(n);
    const Style bodyStyle{.fg = std::nullopt, .bg = body, .attrs = 0};
    const Style leadStyle{.fg = ui::kLeadRgb, .bg = std::nullopt, .attrs = 0};

    std::string s = styled(g.lead, leadStyle, lvl);
    width = 2;
    const auto bodyCells = [&](int cells) {
        const std::string spaces(static_cast<std::size_t>(cells), ' ');
        s += lvl == Level::Mono ? spaces : styled(spaces, bodyStyle, lvl);
        width += cells;
    };
    bodyCells(1);
    for (int i = 0; i < n; ++i) {
        if (i > 0)
            bodyCells(i == tolIndex ? 3 : 1);
        const Colour c = bands[static_cast<std::size_t>(i)];
        const term::Rgb bg = ui::bandRgb(c);
        const Style st = lvl == Level::Mono
            ? Style{.fg = std::nullopt, .bg = std::nullopt, .attrs = term::attr::Reverse | term::attr::Bold}
            : Style{.fg = term::contrastText(bg), .bg = bg, .attrs = term::attr::Bold};
        s += styled(std::format(" {} ", info(c).code), st, lvl);
        width += 4;
    }
    bodyCells(1);
    s += styled(g.lead, leadStyle, lvl);
    width += 2;
    return s;
}

std::string seriesMark(const BandReading &r, const Glyphs &g, const FormatOptions &fo)
{
    const ESeries expected = seriesForTolerance(r.toleranceCentiPct);
    if (r.inExpectedSeries)
        return std::format("{} {}", seriesName(expected), g.check);
    if (const auto near = nearestInSeries(r.value, expected))
        return std::format("not in {}, nearest {}", seriesName(expected),
                           formatValue(*near, unitFor(r.part), fo));
    return std::format("not in {}", seriesName(expected));
}

std::string valueAndTolerance(const BandReading &r, const FormatOptions &fo)
{
    return std::format("{} {}", formatValue(r.value, unitFor(r.part), fo),
                       formatTolerance(r.toleranceCentiPct, fo));
}

std::string describeCandidate(const BandCandidate &c, const FormatOptions &fo)
{
    const std::string_view label = c.reversed ? "reversed" : "as entered";
    if (!c.reading)
        return std::format("{}: not valid ({})", label, c.reading.error().message);
    const BandReading &r = *c.reading;
    if (!r.inExpectedSeries)
        return std::format("{}: {}, less likely (not in {})", label, valueAndTolerance(r, fo),
                           seriesName(seriesForTolerance(r.toleranceCentiPct)));
    return std::format("{}: {}, less likely", label, valueAndTolerance(r, fo));
}

Output decodeAndPrint(std::span<const Colour> bands, const Options &opt, const Environment &env)
{
    const Part part = opt.part.value_or(Part::Resistor);
    const auto decoded = decodeBands(bands, part);
    if (!decoded)
        return {.out = {}, .err = std::format("{}: {}\n", env.prog, decoded.error()), .exitCode = 1};

    const BandDecode &d = *decoded;
    const BandReading *best = d.best();
    if (best == nullptr) {
        std::string err = std::format("{}: not a valid colour code\n", env.prog);
        for (const BandCandidate &c : d.candidates)
            err += std::format("  {}: {} (band {})\n", c.reversed ? "reversed" : "as entered",
                               c.reading.error().message, c.reading.error().band + 1);
        return {.out = {}, .err = std::move(err), .exitCode = 1};
    }

    const Level lvl = env.levelFor(opt.color);
    const Glyphs g = glyphs(env.ascii);
    const FormatOptions fo{.ascii = env.ascii};
    const Unit unit = unitFor(best->part);

    // Main line pieces.
    std::string value;
    std::string detail;
    if (best->zeroOhm) {
        value = formatValue(best->value, unit, fo);
    } else {
        value = valueAndTolerance(*best, fo);
        const auto [lo, hi] = toleranceRange(best->value, best->toleranceCentiPct);
        detail = std::format("({} {} {})  {}", formatValue(lo, unit, fo), g.ellipsis,
                             formatValue(hi, unit, fo), seriesMark(*best, g, fo));
    }

    // Secondary lines: direction, notes, other readings, inductor hint.
    std::vector<std::string> extra;
    if (d.candidates.front().reversed)
        extra.emplace_back("read from the other end: the bands were entered back to front");
    for (const std::string &note : best->notes)
        extra.push_back(note);
    for (std::size_t i = 1; i < d.candidates.size(); ++i)
        extra.push_back(describeCandidate(d.candidates[i], fo));
    if (!opt.part && part == Part::Resistor && !best->zeroOhm) {
        if (const auto asL = decodeBands(bands, Part::Inductor); asL && asL->best())
            extra.push_back(std::format("as an inductor: {}",
                                        formatValue(asL->best()->value, Unit::Henry, fo)));
    }

    Output o;
    if (lvl == Level::Plain) {
        std::string names;
        for (const Colour c : bands)
            names += std::format("{}{}", names.empty() ? "" : " ", info(c).name);
        o.out = value;
        if (!detail.empty())
            o.out += "  " + detail;
        o.out += std::format("  [{}]\n", names);
        for (const std::string &e : extra)
            o.out += "  " + e + "\n";
        return o;
    }

    int width = 0;
    const std::string sw = swatch(bands, lvl, g, width);
    const Style bold{.fg = std::nullopt, .bg = std::nullopt, .attrs = term::attr::Bold};
    const Style dim{.fg = std::nullopt, .bg = std::nullopt, .attrs = term::attr::Dim};
    o.out = "  " + sw + "  " + styled(value, bold, lvl);
    if (!detail.empty())
        o.out += "  " + detail;
    o.out += '\n';
    const std::string indent(static_cast<std::size_t>(2 + width + 2), ' ');
    for (const std::string &e : extra)
        o.out += indent + styled(e, dim, lvl) + "\n";
    return o;
}

} // namespace

Output run(std::span<const std::string_view> args, const Environment &env)
{
    const auto opts = parseArgs(args);
    if (!opts)
        return {.out = {}, .err = std::format("{}: {} (try --help)\n", env.prog, opts.error()), .exitCode = 2};
    if (opts->help)
        return {.out = usage(env.prog, env.ascii), .err = {}, .exitCode = 0};
    if (opts->version)
        return {.out = std::format("ncolorcode {}\n", version()), .err = {}, .exitCode = 0};
    if (opts->positional.empty())
        return {.out = usage(env.prog, env.ascii), .err = {}, .exitCode = 0};

    std::vector<Colour> bands;
    for (const std::string_view tok : splitTokens(opts->positional)) {
        if (const auto c = parseColour(tok)) {
            bands.push_back(*c);
            continue;
        }
        if (const auto hint = ambiguousColourHint(tok))
            return {.out = {}, .err = std::format("{}: '{}' is ambiguous: {}?\n", env.prog, tok, *hint), .exitCode = 2};
        if (opts->positional.size() == 1)
            return {.out = {},
                    .err = std::format("{}: '{}' isn't a colour; printed markings and values aren't "
                                       "supported yet\n", env.prog, tok),
                    .exitCode = 2};
        return {.out = {}, .err = std::format("{}: '{}' isn't a colour (try --help)\n", env.prog, tok), .exitCode = 2};
    }
    return decodeAndPrint(bands, *opts, env);
}

} // namespace ncc::cli
