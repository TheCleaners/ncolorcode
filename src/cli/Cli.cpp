// SPDX-License-Identifier: MIT
#include "cli/Cli.h"

#include <algorithm>
#include <expected>
#include <format>
#include <optional>
#include <vector>

#include "core/Bands.h"
#include "core/Colour.h"
#include "core/ESeries.h"
#include "core/Marking.h"
#include "core/Value.h"
#include "core/Version.h"
#include "ui/Palette.h"

namespace ncc::cli {

namespace {

Output ok(std::string out)
{
    Output o;
    o.out = std::move(out);
    return o;
}

Output fail(std::string err, int code)
{
    Output o;
    o.err = std::move(err);
    o.exitCode = code;
    return o;
}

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
    int                           bandCount = 4; // value → bands: 4 if the value allows, else 5
    bool                          help = false;
    bool                          version = false;
    bool                          interactive = false;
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
        } else if (a == "-i" || a == "--interactive") {
            o.interactive = true;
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
        } else if (a == "-b" || a == "--bands" || a.starts_with("--bands=")) {
            const auto v = valueOf(a == "-b" ? "-b" : "--bands");
            if (!v)
                return std::unexpected(v.error());
            if (*v != "4" && *v != "5")
                return std::unexpected(std::format("--bands must be 4 or 5, not '{}'", *v));
            o.bandCount = (*v == "4") ? 4 : 5;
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
    s += std::format("Usage: {}                     open the interactive app (on a terminal)\n", prog);
    s += std::format("       {} [OPTIONS] BAND...\n", prog);
    s += std::format("       {} [OPTIONS] MARKING|VALUE\n", prog);
    s += "Decode electronic component colour bands and printed markings.\n\n";
    s += std::format("  {} yellow violet red gold      {} {} {}\n", prog, g.arrow,
                     formatValue(makeValue(47, 2), Unit::Ohm, fo), formatTolerance(500, fo));
    s += std::format("  {} ye-vt-rd-gd                 IEC 60757 codes, any separator\n", prog);
    s += std::format("  {} -t l brown black red gold   read as an inductor\n", prog);
    s += std::format("  {} sr bu gd gy sr              MIL-PRF-15305 inductor (wide silver first)\n", prog);
    s += std::format("  {} 472 · 4K7 · 01C · 2A104K    printed markings\n", prog);
    s += std::format("  {} 4.7k · 10uH · 100nF         a value: its markings and bands\n\n", prog);
    s += "Options:\n"
         "  -t, --type r|l|c   part type: resistor, inductor, capacitor (default: auto)\n"
         "  -b, --bands 4|5    bands to show for a value (default: 4 when it fits)\n"
         "  -i, --interactive  open the interactive app with the arguments filled in\n"
         "      --color=WHEN   auto (default), always or never; NO_COLOR is honoured\n"
         "  -h, --help         show this help\n"
         "  -V, --version      show the version\n\n"
         "Colours: black brown red orange yellow green blue violet grey white\n"
         "         gold silver pink none\n"
         "     or: BK BN RD OG YE GN BU VT GY WH GD SR PK\n\n"
         "Exit status: 0 decoded, 1 not a valid code, 2 usage error.\n";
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

std::string candidateLabel(const BandCandidate &c, std::optional<BandScheme> mainScheme)
{
    const std::string_view dir = c.reversed ? "reversed" : "as entered";
    if (mainScheme && c.scheme == *mainScheme)
        return std::string(dir);
    return std::format("{}, {}", schemeName(c.scheme), dir);
}

std::string describeCandidate(const BandCandidate &c, BandScheme mainScheme, const FormatOptions &fo)
{
    const std::string label = candidateLabel(c, mainScheme);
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
    Part part = opt.part.value_or(Part::Resistor);
    auto decoded = decodeBands(bands, part);
    // Auto: a sequence that's only valid as an inductor (a MIL-PRF-15305
    // silver identifier, say) is shown as one instead of failing.
    // Likewise when the resistor reading starts with a black digit and the
    // inductor one doesn't: red violet brown black is 270 µH ±20 %.
    const auto leadingBlack = [](const BandReading *r) {
        return r != nullptr && std::ranges::any_of(r->notes, [](const std::string &n) {
            return n.starts_with("starts with a black");
        });
    };
    bool fellBackToInductor = false;
    const BandReading *asR = decoded ? decoded->best() : nullptr;
    if (!opt.part && (asR == nullptr || leadingBlack(asR))) {
        if (auto asL = decodeBands(bands, Part::Inductor); asL && asL->best() && !leadingBlack(asL->best())) {
            decoded = std::move(asL);
            part = Part::Inductor;
            fellBackToInductor = true;
        }
    }
    if (!decoded)
        return fail(std::format("{}: {}\n", env.prog, decoded.error()), 1);

    const BandDecode &d = *decoded;
    const BandReading *best = d.best();
    if (best == nullptr) {
        std::string err = std::format("{}: not a valid {} colour code\n", env.prog, partName(part));
        const std::optional<BandScheme> only = part == Part::Resistor
            ? std::optional(BandScheme::Iec60062) : std::nullopt;
        for (const BandCandidate &c : d.candidates)
            err += std::format("  {}: {} (band {})\n", candidateLabel(c, only),
                               c.reading.error().message, c.reading.error().band + 1);
        return fail(std::move(err), 1);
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
    if (fellBackToInductor)
        extra.emplace_back(asR == nullptr ? "not a valid resistor code, so read as an inductor"
                                          : "read as an inductor: as a resistor it would start with a black (0) digit");
    if (d.candidates.front().reversed)
        extra.emplace_back("read from the other end: the bands were entered back to front");
    for (const std::string &note : best->notes)
        extra.push_back(note);
    for (std::size_t i = 1; i < d.candidates.size(); ++i)
        extra.push_back(describeCandidate(d.candidates[i], best->scheme, fo));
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

// The tolerance band colour for a reading, in the scheme bandsFor() uses.
std::optional<Colour> toleranceBand(const MarkingReading &r)
{
    if (!r.tolerance || r.tolerance->absolute || !r.tolerance->symmetric())
        return std::nullopt;
    const int t = r.tolerance->plusCentiPct;
    if (r.part == Part::Inductor) {
        switch (t) {
        case 500:  return Colour::Gold;
        case 1000: return Colour::Silver;
        case 2000: return Colour::Black;
        default:   return std::nullopt;
        }
    }
    return toleranceColour(t);
}

// "E24 ✓" against the tolerance's series, or, with no tolerance, the
// smallest series that holds the value; a nearest-E24 hint otherwise.
std::string markingSeries(const MarkingReading &r, const Glyphs &g, const FormatOptions &fo)
{
    if (r.zeroOhm || r.value.mantissa <= 0)
        return {};
    if (r.tolerance && !r.tolerance->absolute && r.tolerance->symmetric()) {
        const ESeries want = seriesForTolerance(r.tolerance->plusCentiPct);
        if (inSeries(r.value, want))
            return std::format("{} {}", seriesName(want), g.check);
        if (const auto near = nearestInSeries(r.value, want))
            return std::format("not in {}, nearest {}", seriesName(want), formatValue(*near, unitFor(r.part), fo));
    }
    for (const ESeries e : kAllSeries) {
        if (inSeries(r.value, e))
            return std::format("{} {}", seriesName(e), g.check);
    }
    if (const auto near = nearestInSeries(r.value, ESeries::E24))
        return std::format("not a standard value, nearest E24 {}", formatValue(*near, unitFor(r.part), fo));
    return {};
}

Output markingAndPrint(std::string_view text, const Options &opt, const Environment &env)
{
    const FormatOptions fo{.ascii = env.ascii};
    const auto decoded = decodeMarking(text, opt.part, fo);
    if (!decoded)
        return fail(std::format("{}: {} (try --help)\n", env.prog, decoded.error()), 2);

    const Level lvl = env.levelFor(opt.color);
    const Glyphs g = glyphs(env.ascii);
    const std::vector<MarkingReading> &all = *decoded;
    const MarkingReading &r = all.front();
    const Unit unit = unitFor(r.part);

    // Main line: value, tolerance, rating, then how it was read.
    std::string value = formatValue(r.value, unit, fo);
    if (r.tolerance)
        value += " " + formatTolerance(*r.tolerance, unit, fo);
    if (r.ratedVolts)
        value += std::format(" {}", formatValue(*r.ratedVolts, Unit::Volt, fo));
    std::string how = r.scheme == "value" ? std::string(partName(r.part)) : r.scheme;
    if (r.scheme != "value" && all.size() > 1 && !r.scheme.contains(partName(r.part)))
        how = std::format("{} {}", partName(r.part), r.scheme);
    if (!r.explanation.empty())
        how += ": " + r.explanation;
    const std::string series = markingSeries(r, g, fo);

    std::vector<std::string> extra(r.notes);
    if (all.size() > 1) {
        std::string also;
        for (std::size_t i = 1; i < all.size(); ++i) {
            const MarkingReading &o = all[i];
            also += std::format("{}{} {}", also.empty() ? "" : ", ", partName(o.part),
                                formatValue(o.value, unitFor(o.part), fo));
            if (o.scheme != r.scheme && o.scheme != "value" && (o.part == r.part || o.scheme == "plain number"))
                also += std::format(" ({})", o.scheme);
        }
        extra.push_back("also: " + also);
    }
    if (!r.zeroOhm) {
        const auto marks = markingsFor(r.value, r.part);
        std::string same;
        for (const std::string &m : marks) {
            if (!isSameMarking(text, m))
                same += std::format("{}{}", same.empty() ? "" : ", ", m);
        }
        if (!same.empty())
            extra.push_back("same value: " + same);
    }
    const auto bands = r.zeroOhm ? std::optional(std::vector{Colour::Black})
                                 : bandsFor(r.value, r.part, opt.bandCount, toleranceBand(r));

    Output o;
    if (lvl == Level::Plain) {
        o.out = value + "  " + how;
        if (!series.empty())
            o.out += "  " + series;
        o.out += '\n';
        for (const std::string &e : extra)
            o.out += "  " + e + "\n";
        if (bands) {
            std::string names;
            for (const Colour c : *bands)
                names += std::format("{}{}", names.empty() ? "" : " ", info(c).name);
            o.out += std::format("  bands: {}{}\n", names,
                                 toleranceBand(r) || r.zeroOhm ? "" : " (+ tolerance band)");
        }
        return o;
    }

    const Style bold{.fg = std::nullopt, .bg = std::nullopt, .attrs = term::attr::Bold};
    const Style dim{.fg = std::nullopt, .bg = std::nullopt, .attrs = term::attr::Dim};
    o.out = "  " + styled(value, bold, lvl) + "  " + how;
    if (!series.empty())
        o.out += "  " + series;
    o.out += '\n';
    for (const std::string &e : extra)
        o.out += "  " + styled(e, dim, lvl) + "\n";
    if (bands) {
        int width = 0;
        o.out += "  " + swatch(*bands, lvl, g, width);
        if (!toleranceBand(r) && !r.zeroOhm)
            o.out += "  " + styled("+ tolerance band", dim, lvl);
        o.out += '\n';
    }
    return o;
}

} // namespace

Output run(std::span<const std::string_view> args, const Environment &env)
{
    const auto opts = parseArgs(args);
    if (!opts)
        return fail(std::format("{}: {} (try --help)\n", env.prog, opts.error()), 2);
    if (opts->help)
        return ok(usage(env.prog, env.ascii));
    if (opts->version)
        return ok(std::format("ncolorcode {}\n", version()));
    if (opts->positional.empty() && (opts->interactive || env.interactive)) {
        Output o;
        o.tui = ui::Launch{.bands = {}, .marking = {}, .part = opts->part};
        o.color = opts->color;
        return o;
    }
    if (opts->positional.empty())
        return ok(usage(env.prog, env.ascii));

    // Every token a colour: bands. Otherwise the arguments are one marking or
    // value ("2A 104K" may arrive as two).
    std::vector<Colour> bands;
    std::optional<std::string_view> notColour;
    std::optional<std::string_view> ambiguous;
    for (const std::string_view tok : splitTokens(opts->positional)) {
        if (const auto c = parseColour(tok))
            bands.push_back(*c);
        else if (ambiguousColourHint(tok) && !ambiguous)
            ambiguous = tok;
        else if (!notColour)
            notColour = tok;
    }
    std::string text;
    for (const std::string_view a : opts->positional)
        text += std::format("{}{}", text.empty() ? "" : " ", a);
    if (opts->interactive && !ambiguous) {
        Output o;
        o.tui = ui::Launch{.bands = notColour ? std::vector<Colour>{} : bands,
                           .marking = notColour ? text : std::string{},
                           .part = opts->part};
        o.color = opts->color;
        return o;
    }
    if (!notColour && !ambiguous)
        return decodeAndPrint(bands, *opts, env);
    if (ambiguous && !notColour)
        return fail(std::format("{}: '{}' is ambiguous: {}?\n", env.prog, *ambiguous,
                                   ambiguousColourHint(*ambiguous).value_or("")), 2);
    if (!bands.empty() && notColour) {
        // Mostly colours with a stray word: say which word, not "not a marking".
        if (!decodeMarking(text, opts->part))
            return fail(std::format("{}: '{}' isn't a colour (try --help)\n", env.prog, *notColour), 2);
    }
    return markingAndPrint(text, *opts, env);
}

} // namespace ncc::cli
