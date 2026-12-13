// SPDX-License-Identifier: MIT
#include "ui/View.h"

#include <algorithm>
#include <format>
#include <utility>

#include "core/Colour.h"
#include "ui/Palette.h"
#include "ui/Results.h"

namespace ncc::ui {

namespace {

using term::Grid;
using term::Level;
using term::Rgb;
using term::Style;
namespace attr = term::attr;

std::size_t sz(int i) { return static_cast<std::size_t>(std::max(i, 0)); }

// --- glyphs ------------------------------------------------------------------

struct Glyphs {
    std::string_view rule, lead, block, shade;
    std::string_view tl, tr, bl, br, h, v;      // square box
    std::string_view rtl, rtr, rbl, rbr;        // rounded box
    std::string_view capL, capR;                // body ends (top/bottom rows)
    std::string_view arrow, cursor, dot, up;
};

Glyphs glyphs(bool ascii)
{
    if (ascii) {
        return {.rule = "-", .lead = "=", .block = "#", .shade = ".",
                .tl = "+", .tr = "+", .bl = "+", .br = "+", .h = "-", .v = "|",
                .rtl = "+", .rtr = "+", .rbl = "+", .rbr = "+",
                .capL = " ", .capR = " ",
                .arrow = ">", .cursor = "_", .dot = " - ", .up = "^"};
    }
    return {.rule = "─", .lead = "━", .block = "█", .shade = "░",
            .tl = "┌", .tr = "┐", .bl = "└", .br = "┘", .h = "─", .v = "│",
            .rtl = "╭", .rtr = "╮", .rbl = "╰", .rbr = "╯",
            .capL = "▐", .capR = "▌",
            .arrow = "▸", .cursor = " ", .dot = " · ", .up = "▲"};
}

// --- theme -------------------------------------------------------------------

struct Paint {
    Style bar, barBold, tabActive, tabInactive;
    Style text, bold, dim, accent, ok, warn;
    Style border, focusBorder, focusTitle;
    Style overlay, overlayBorder, overlayHi;
    bool  colour = true;       // false: attributes only
    bool  codesOnBands = false; // draw the IEC code inside each band
    bool  shading = false;     // true colour: lit top, shaded bottom
};

Style fg(std::uint32_t hex, unsigned a = 0) { return {.fg = term::rgb(hex), .bg = std::nullopt, .attrs = a}; }
Style on(std::uint32_t fgHex, std::uint32_t bgHex, unsigned a = 0)
{
    return {.fg = term::rgb(fgHex), .bg = term::rgb(bgHex), .attrs = a};
}
Style plain(unsigned a = 0) { return {.fg = std::nullopt, .bg = std::nullopt, .attrs = a}; }

Paint paintFor(Theme t, Level level)
{
    Paint p;
    const bool mono = t == Theme::Mono || level <= Level::Mono;
    if (mono) {
        p.colour = false;
        p.codesOnBands = true;
        p.bar = plain(attr::Reverse);
        p.barBold = plain(attr::Reverse | attr::Bold);
        p.tabActive = plain(attr::Bold | attr::Underline);
        p.tabInactive = plain(attr::Reverse);
        p.text = plain();
        p.bold = plain(attr::Bold);
        p.dim = plain(attr::Dim);
        p.accent = plain(attr::Bold);
        p.ok = plain(attr::Bold);
        p.warn = plain(attr::Bold | attr::Underline);
        p.border = plain(attr::Dim);
        p.focusBorder = plain(attr::Bold);
        p.focusTitle = plain(attr::Reverse | attr::Bold);
        p.overlay = plain();
        p.overlayBorder = plain(attr::Bold);
        p.overlayHi = plain(attr::Reverse);
        return p;
    }
    p.codesOnBands = level == Level::Ansi16 || t == Theme::Colourblind;
    p.shading = level == Level::TrueColor;
    p.text = plain();
    p.bold = plain(attr::Bold);
    if (t == Theme::Light) {
        p.bar = on(0x1d2330, 0xdfe3ea);
        p.barBold = on(0x1d2330, 0xdfe3ea, attr::Bold);
        p.tabActive = on(0xffffff, 0x1f5bc9, attr::Bold);
        p.tabInactive = on(0x4b5563, 0xdfe3ea);
        p.dim = fg(0x6b7280);
        p.accent = fg(0x8a4b00, attr::Bold);
        p.ok = fg(0x1a7f37, attr::Bold);
        p.warn = fg(0xc2410c, attr::Bold);
        p.border = fg(0xa0a8b8);
        p.focusBorder = fg(0x1f5bc9, attr::Bold);
        p.focusTitle = on(0xffffff, 0x1f5bc9, attr::Bold);
        p.overlay = on(0x1d2330, 0xf3f4f6);
        p.overlayBorder = on(0x1f5bc9, 0xf3f4f6, attr::Bold);
        p.overlayHi = on(0xffffff, 0x1f5bc9, attr::Bold);
        return p;
    }
    p.bar = on(0xd8dde6, 0x2b2f3a);
    p.barBold = on(0xffffff, 0x2b2f3a, attr::Bold);
    p.tabActive = on(0x1b1b1b, 0xf0c46c, attr::Bold);
    p.tabInactive = on(0xaab0bc, 0x2b2f3a);
    p.dim = fg(0x8a8f98);
    p.accent = fg(0xf0c46c, attr::Bold);
    p.border = fg(0x5a6070);
    p.focusBorder = fg(0xf0c46c, attr::Bold);
    p.focusTitle = on(0x1b1b1b, 0xf0c46c, attr::Bold);
    p.overlay = on(0xe6e6e6, 0x23262e);
    p.overlayBorder = on(0xf0c46c, 0x23262e, attr::Bold);
    p.overlayHi = on(0x1b1b1b, 0xf0c46c, attr::Bold);
    if (t == Theme::Colourblind) { // blue/orange instead of green/red
        p.ok = fg(0x4ea1ff, attr::Bold);
        p.warn = fg(0xffb000, attr::Bold);
    } else {
        p.ok = fg(0x5fd38d, attr::Bold);
        p.warn = fg(0xff8f6b, attr::Bold);
    }
    return p;
}

Rgb shade(Rgb c, double f)
{
    const auto ch = [f](std::uint8_t v) {
        const double x = f >= 0 ? v + ((255.0 - v) * f) : v * (1.0 + f);
        return static_cast<std::uint8_t>(std::clamp(x, 0.0, 255.0));
    };
    return {ch(c.r), ch(c.g), ch(c.b)};
}

Rgb bodyColour(Part part, int count)
{
    if (part == Part::Inductor)
        return term::rgb(0x7fb069); // moulded inductors are usually green
    return bodyRgb(count);
}

// --- small drawing helpers -------------------------------------------------------

int centreX(int width, int w) { return std::max(0, (width - w) / 2); }

void hline(Grid &g, int x, int y, int w, std::string_view ch, const Style &st)
{
    for (int i = 0; i < w; ++i)
        g.set(x + i, y, ch, st);
}

void box(Grid &g, int x, int y, int w, int h, const Glyphs &gl, const Style &st, bool rounded)
{
    if (w < 2 || h < 2)
        return;
    g.set(x, y, rounded ? gl.rtl : gl.tl, st);
    g.set(x + w - 1, y, rounded ? gl.rtr : gl.tr, st);
    g.set(x, y + h - 1, rounded ? gl.rbl : gl.bl, st);
    g.set(x + w - 1, y + h - 1, rounded ? gl.rbr : gl.br, st);
    hline(g, x + 1, y, w - 2, gl.h, st);
    hline(g, x + 1, y + h - 1, w - 2, gl.h, st);
    for (int yy = y + 1; yy < y + h - 1; ++yy) {
        g.set(x, yy, gl.v, st);
        g.set(x + w - 1, yy, gl.v, st);
    }
}

// Text fitted into `w` cells, with an ellipsis when cut.
std::string fit(std::string_view s, int w, bool ascii)
{
    if (w <= 0)
        return {};
    if (term::textWidth(s) <= w)
        return std::string(s);
    const std::string_view ell = ascii ? "~" : "…";
    return std::string(term::truncateText(s, w - 1)) + std::string(ell);
}

Style bandStyle(Colour c, const Paint &p, double f = 0)
{
    if (!p.colour)
        return plain(attr::Reverse | attr::Bold);
    Rgb bg = bandRgb(c);
    if (f != 0)
        bg = shade(bg, f);
    return {.fg = term::contrastText(bg), .bg = bg, .attrs = attr::Bold};
}

// --- the part drawing ------------------------------------------------------------

struct BandGeom {
    int x = 0;
    int w = 2;
};

struct Drawing {
    std::vector<BandGeom> bands;
    int x = 0;      // leftmost cell (lead start)
    int width = 0;
};

// Where each band goes, left to right, for `n` bands (wider gap before the
// tolerance band, a double-width MIL identifier).
Drawing layoutDrawing(const BandsState &b, int width)
{
    const auto roles = slotRoles(b);
    const int n = b.count;
    const int tolIndex = (n == 4 || n == 5) ? n - 1 : (n == 6 ? n - 2 : -1);
    Drawing d;
    int x = 3; // body padding
    for (int i = 0; i < n; ++i) {
        if (i > 0)
            x += (i == tolIndex) ? 4 : 2;
        const bool mil = std::cmp_less(i, roles.size()) && roles[sz(i)].role == BandRole::Identifier;
        d.bands.push_back({.x = x, .w = mil ? 4 : 2});
        x += mil ? 4 : 2;
    }
    const int bodyW = x + 3;
    const int lead = std::clamp((width - bodyW) / 2 - 4, 3, 14);
    d.width = lead + bodyW + lead;
    d.x = centreX(width, d.width);
    for (BandGeom &bg : d.bands)
        bg.x += d.x + lead;
    return d;
}

// A three-row part: leads, a shaded body, the bands, and the codes below.
void drawPart(Grid &g, int y, const BandsState &b, const std::array<std::optional<Colour>, kMaxBands> &slots,
              int focus, const Paint &p, const Glyphs &gl, int width, std::vector<Hit> *hits)
{
    const Drawing d = layoutDrawing(b, width);
    if (d.bands.empty())
        return;
    const int lead = (d.width - ((d.bands.back().x + d.bands.back().w + 3) - (d.bands.front().x - 3))) / 2;
    const int bodyX = d.x + lead;
    const int bodyW = d.width - 2 * lead;
    const Rgb body = bodyColour(b.part, b.count);
    const Style leadSt = p.colour ? fg(0x9a9a9a) : plain(attr::Dim);

    hline(g, d.x, y + 1, lead, gl.lead, leadSt);
    hline(g, bodyX + bodyW, y + 1, lead, gl.lead, leadSt);
    for (int row = 0; row < 3; ++row) {
        const double f = p.shading ? (row == 0 ? 0.18 : (row == 2 ? -0.18 : 0.0)) : 0.0;
        const Style bodySt = p.colour ? Style{.fg = std::nullopt, .bg = shade(body, f), .attrs = 0} : plain(attr::Dim);
        for (int x = bodyX; x < bodyX + bodyW; ++x)
            g.set(x, y + row, p.colour ? " " : gl.shade, bodySt);
        if (row != 1 && p.colour) { // rounded ends
            const Style capSt{.fg = shade(body, f), .bg = std::nullopt, .attrs = 0};
            g.set(bodyX, y + row, gl.capL, capSt);
            g.set(bodyX + bodyW - 1, y + row, gl.capR, capSt);
        }
    }
    for (std::size_t i = 0; i < d.bands.size(); ++i) {
        const BandGeom bg = d.bands[i];
        const auto &c = slots.at(i);
        for (int row = 0; row < 3; ++row) {
            if (!c) {
                const Style empty = p.colour ? Style{.fg = term::rgb(0x6b6b6b), .bg = shade(body, p.shading ? (row == 0 ? 0.18 : (row == 2 ? -0.18 : 0.0)) : 0.0), .attrs = 0}
                                             : plain(attr::Dim);
                for (int x = 0; x < bg.w; ++x)
                    g.set(bg.x + x, y + row, gl.shade, empty);
                continue;
            }
            const bool metal = *c == Colour::Gold || *c == Colour::Silver;
            const double f = p.shading ? (row == 0 ? (metal ? 0.35 : 0.12) : (row == 2 ? (metal ? -0.3 : -0.15) : 0.0)) : 0.0;
            const Style st = bandStyle(*c, p, f);
            for (int x = 0; x < bg.w; ++x)
                g.set(bg.x + x, y + row, " ", st);
            if (p.codesOnBands && row == 1)
                g.put(bg.x + (bg.w - 2) / 2, y + row, info(*c).code, st);
        }
        // Label row: the code (or "··"), the focused one highlighted.
        const std::string label = c ? std::string(info(*c).code) : std::string("--");
        const bool focused = std::cmp_equal(i, focus);
        g.put(bg.x + (bg.w - 2) / 2, y + 3, label, focused ? p.focusTitle : (c ? p.bold : p.dim));
        if (hits != nullptr) // the band and its label, with a cell of slack either side
            hits->push_back({.x = bg.x - 1, .y = y, .w = bg.w + 2, .h = 4,
                             .action = {.kind = Action::Kind::Slot, .value = static_cast<int>(i)}});
    }
}

// One-row part: "━━ YE VT RD   GD ━━" with codes inside the bands.
int drawStrip(Grid &g, int x, int y, std::span<const std::optional<Colour>> bands, Part part, int focus,
              const Paint &p, const Glyphs &gl, std::vector<Hit> *hits)
{
    const int n = static_cast<int>(bands.size());
    const int tolIndex = (n == 4 || n == 5) ? n - 1 : (n == 6 ? n - 2 : -1);
    const Rgb body = bodyColour(part, n);
    const Style bodySt = p.colour ? Style{.fg = std::nullopt, .bg = body, .attrs = 0} : plain();
    const Style leadSt = p.colour ? fg(0x9a9a9a) : plain(attr::Dim);
    x = g.put(x, y, std::string(gl.lead) + std::string(gl.lead), leadSt);
    x = g.put(x, y, " ", bodySt);
    for (int i = 0; i < n; ++i) {
        if (i > 0)
            x = g.put(x, y, i == tolIndex ? "   " : " ", bodySt);
        const auto &c = bands[sz(i)];
        Style st = c ? bandStyle(*c, p) : (p.colour ? Style{.fg = term::rgb(0x555555), .bg = body, .attrs = 0} : plain(attr::Dim));
        if (i == focus)
            st.attrs |= attr::Underline;
        if (hits != nullptr)
            hits->push_back({.x = x, .y = y, .w = 4, .h = 1, .action = {.kind = Action::Kind::Slot, .value = i}});
        x = g.put(x, y, std::format(" {} ", c ? info(*c).code : std::string_view("--")), st);
    }
    x = g.put(x, y, " ", bodySt);
    return g.put(x, y, std::string(gl.lead) + std::string(gl.lead), leadSt);
}

// --- screen pieces ---------------------------------------------------------------

void drawTitle(Grid &g, const State &s, const Paint &p, const ViewEnv &env, int width, std::vector<Hit> &hits)
{
    g.fill(0, 0, width, 1, p.bar);
    int x = g.put(0, 0, " ncolorcode ", p.barBold);
    x += 2;
    const auto tab = [&](std::string_view name, bool active, int screen) {
        const std::string label = active ? std::format("[ {} ]", name) : std::format("  {}  ", name);
        const int x0 = x;
        x = g.put(x, 0, label, active ? p.tabActive : p.tabInactive) + 1;
        hits.push_back({.x = x0, .y = 0, .w = x - x0, .h = 1, .action = {.kind = Action::Kind::Screen, .value = screen}});
    };
    tab("Bands", s.screen == Screen::Bands, 0);
    tab("Marking", s.screen == Screen::Marking, 1);
    std::string right(term::levelName(env.level));
    if (s.theme != Theme::Dark)
        right += std::format(" {} {}", env.ascii ? "-" : "·", themeName(s.theme));
    right += ' ';
    const int rx = width - term::textWidth(right);
    if (rx > x)
        g.put(rx, 0, right, p.bar);
}

void drawFooter(Grid &g, const State &s, const Paint &p, std::string_view hints, int width, int height, bool ascii)
{
    const int y = height - 1;
    if (!s.flash.empty()) {
        g.put(1, y, fit(s.flash, width - 2, ascii), p.accent);
        return;
    }
    g.put(1, y, fit(hints, width - 2, ascii), p.dim);
}

// "Part  [R]esistor (L)Inductor (C)apacitor      Bands 3 [4] 5 6 1", each
// choice clickable. Narrow terminals get "[R]  L   C".
void drawPartLine(Grid &g, int y, const BandsState &b, const Paint &p, int width, std::vector<Hit> &hits)
{
    const bool narrow = width < 80;
    int x = g.put(2, y, "Part  ", p.dim);
    struct Choice {
        Part part;
        std::string_view letter;
        std::string_view word;
    };
    static constexpr std::array<Choice, 3> kChoices{{
        {.part = Part::Resistor, .letter = "R", .word = "Resistor"},
        {.part = Part::Inductor, .letter = "L", .word = "Inductor"},
        {.part = Part::Capacitor, .letter = "C", .word = "Capacitor"},
    }};
    for (const Choice &c : kChoices) {
        const bool cur = b.part == c.part;
        std::string label;
        if (narrow) {
            label = cur ? std::format("[{}]", c.letter) : std::format(" {} ", c.letter);
        } else {
            // "[R]esistor", but "[L]Inductor": L isn't Inductor's first letter.
            const std::string_view rest = c.word.starts_with(c.letter) ? c.word.substr(1) : c.word;
            label = cur ? std::format("[{}]{}", c.letter, rest) : std::format("({}){}", c.letter, rest);
        }
        const int x0 = x;
        x = g.put(x, y, label, cur ? p.accent : p.text);
        hits.push_back({.x = x0, .y = y, .w = x - x0, .h = 1,
                        .action = {.kind = Action::Kind::Part, .value = static_cast<int>(c.part)}});
        x = g.put(x, y, " ", p.text);
    }

    // "Bands 3 [4] 5 6 1": single spaces, the current count bracketed.
    std::string counts;
    for (const int n : bandCounts(b.part))
        counts += (counts.empty() ? "" : " ") + (n == b.count ? std::format("[{}]", n) : std::to_string(n));
    const std::string label = "Bands ";
    const int cx = width - 2 - term::textWidth(label) - term::textWidth(counts);
    int xx = g.put(cx, y, label, p.dim);
    bool first = true;
    for (const int n : bandCounts(b.part)) {
        if (!first)
            xx = g.put(xx, y, " ", p.text);
        first = false;
        const int x0 = xx;
        xx = g.put(xx, y, n == b.count ? std::format("[{}]", n) : std::to_string(n),
                   n == b.count ? p.accent : p.text);
        hits.push_back({.x = x0, .y = y, .w = xx - x0, .h = 1, .action = {.kind = Action::Kind::BandCount, .value = n}});
    }
}

// Slot boxes (full tier): title border, swatch + name + meaning.
void drawSlotBoxes(Grid &g, int y, const BandsState &b, const Paint &p, const Glyphs &gl, int width, bool ascii,
                   std::vector<Hit> &hits)
{
    const auto roles = slotRoles(b);
    const int n = b.count;
    const int bw = std::min(20, (width - 4) / std::max(n, 1));
    const int x0 = centreX(width, bw * n);
    for (int i = 0; i < n; ++i) {
        const int x = x0 + i * bw;
        const bool focused = i == b.focus;
        const Style border = focused ? p.focusBorder : p.border;
        box(g, x, y, bw, 3, gl, border, false);
        hits.push_back({.x = x, .y = y, .w = bw, .h = 3, .action = {.kind = Action::Kind::Slot, .value = i}});
        const std::string title = fit(slotTitle(b, i), bw - 6, ascii);
        g.put(x + 2, y, std::format(" {} ", title), focused ? p.focusTitle : p.dim);
        const auto &c = b.slots.at(sz(i));
        const int inner = bw - 4;
        if (!c) {
            g.put(x + 2, y + 1, fit(std::string(2, '-') + " empty", inner, ascii), p.dim);
            continue;
        }
        const SlotRole role = std::cmp_less(i, roles.size()) ? roles[sz(i)] : SlotRole{};
        const std::string meaning = colourMeaning(*c, role, ascii);
        const ColourInfo &ci = info(*c);
        std::string text = std::format("{} {}", ci.name, meaning);
        if (term::textWidth(text) > inner - 3)
            text = std::format("{} {}", ci.code, meaning);
        int xx = x + 2;
        if (p.colour)
            xx = g.put(xx, y + 1, std::string(gl.block) + std::string(gl.block), Style{.fg = bandRgb(*c), .bg = std::nullopt, .attrs = 0});
        else
            xx = g.put(xx, y + 1, ci.code, plain(attr::Reverse | attr::Bold));
        g.put(xx + 1, y + 1, fit(text, inner - 3, ascii), meaning.empty() ? p.warn : p.text);
    }
}

// Slot lines (medium/compact tiers): "› 1st digit   YE yellow  4".
int drawSlotLines(Grid &g, int y, const BandsState &b, const Paint &p, const Glyphs &gl, int width, bool ascii,
                  std::vector<Hit> &hits)
{
    const auto roles = slotRoles(b);
    for (int i = 0; i < b.count; ++i) {
        const bool focused = i == b.focus;
        const auto &c = b.slots.at(sz(i));
        hits.push_back({.x = 2, .y = y + i, .w = width - 4, .h = 1, .action = {.kind = Action::Kind::Slot, .value = i}});
        int x = g.put(2, y + i, focused ? gl.arrow : " ", p.accent);
        x = g.put(x + 1, y + i, std::format("{:<13}", fit(slotTitle(b, i), 13, ascii)), focused ? p.focusTitle : p.dim);
        x += 1;
        if (!c) {
            g.put(x, y + i, "-- empty", p.dim);
            continue;
        }
        const SlotRole role = std::cmp_less(i, roles.size()) ? roles[sz(i)] : SlotRole{};
        x = g.put(x, y + i, std::format(" {} ", info(*c).code), bandStyle(*c, p));
        const std::string meaning = colourMeaning(*c, role, ascii);
        g.put(x + 1, y + i, fit(std::format("{:<7} {}", info(*c).name, meaning), width - x - 3, ascii),
              meaning.empty() ? p.warn : p.text);
    }
    return y + b.count;
}

// The result card: a rounded box (or plain lines) with the reading.
void drawResult(Grid &g, int x, int y, int w, int h, const Result &r, const Paint &p, const Glyphs &gl,
                bool boxed, bool ascii, std::string_view markingsLabel)
{
    if (h <= 0 || w <= 4)
        return;
    int cx = x;
    int cy = y;
    int cw = w;
    int ch = h;
    if (boxed) {
        if (h < 3)
            return;
        box(g, x, y, w, h, gl, p.border, true);
        cx = x + 2;
        cy = y + 1;
        cw = w - 4;
        ch = h - 2;
    }
    std::vector<std::pair<std::string, Style>> lines;

    // Headline row: value, range and series mark (series right-aligned).
    if (r.status == Result::Status::Ok) {
        int xx = g.put(cx, cy, fit(r.headline, cw, ascii), p.accent);
        if (!r.range.empty() && xx + 4 < cx + cw)
            xx = g.put(xx + 3, cy, fit(r.range, cx + cw - xx - 3, ascii), p.text);
        if (!r.series.empty()) {
            const int sw = term::textWidth(r.series);
            if (cx + cw - sw > xx + 2)
                g.put(cx + cw - sw, cy, r.series, r.seriesOk ? p.ok : p.warn);
            else
                lines.emplace_back(r.series, r.seriesOk ? p.ok : p.warn);
        }
    } else {
        const Style st = r.status == Result::Status::Invalid ? p.warn : p.dim;
        g.put(cx, cy, fit(r.headline, cw, ascii), st);
    }
    if (!r.how.empty())
        lines.emplace(lines.begin(), r.how, p.text);
    for (const std::string &l : r.lines)
        lines.emplace_back(l, p.dim);
    if (!r.markings.empty())
        lines.emplace_back(std::format("{}{}", markingsLabel, r.markings), p.text);
    if (!r.hint.empty())
        lines.emplace_back(r.hint, p.dim);

    const int room = ch - 1;
    for (int i = 0; std::cmp_less(i, lines.size()) && i < room; ++i) {
        const bool last = i == room - 1 && std::cmp_greater(lines.size(), room);
        const auto &[text, st] = lines[sz(i)];
        g.put(cx, cy + 1 + i, last ? std::string(ascii ? "..." : "…") : fit(text, cw, ascii), st);
    }
}

// --- overlays --------------------------------------------------------------------

void drawHelp(Grid &g, const Paint &p, const Glyphs &gl, int width, int height, bool ascii)
{
    const int w = std::min(width - 2, 76);
    const int h = std::min(height - 2, 18);
    const int x = centreX(width, w);
    const int y = std::max(1, (height - h) / 2);
    g.fill(x, y, w, h, p.overlay);
    box(g, x, y, w, h, gl, p.overlayBorder, true);
    g.put(x + 2, y, " Help ", p.overlayBorder);
    g.put(x + w - 14, y + h - 1, " Esc closes ", p.overlayBorder);

    // Keys on the left (F-keys and Ctrl work everywhere; the letter after
    // them is the Bands-screen shortcut), the colour table on the right.
    const std::vector<std::pair<std::string_view, std::string_view>> keys{
        {"Tab", "switch screen"},
        {"F1  ?", "this help"},
        {"F2  t", "theme"},
        {"F3  R L C", "part type"},
        {"^Y  y", "copy the value (OSC 52)"},
        {"F4  m", "mouse on/off"},
        {"Shift+drag", "select text while the mouse is on"},
        {"^C  q", "quit"},
        {"", ""},
        {"←→ h l", "move between bands"},
        {"↑↓ k j", "step through colours"},
        {"0-9", "set a colour by digit"},
        {"g s n p", "gold silver none pink"},
        {"Enter", "palette / Marking: to Bands"},
        {"b  x", "band count / flip"},
        {"Esc", "close / clear"},
    };
    int yy = y + 1;
    for (const auto &[k, what] : keys) {
        if (yy >= y + h - 1)
            break;
        const std::string kk = ascii && k.starts_with("←") ? "<- -> h l" : (ascii && k.starts_with("↑") ? "up dn k j" : std::string(k));
        g.put(x + 2, yy, std::format("{:<12}", kk), Style{.fg = p.overlayBorder.fg, .bg = p.overlay.bg, .attrs = attr::Bold});
        g.put(x + 15, yy, fit(what, (w >= 76 ? 34 : w - 17), ascii), p.overlay);
        ++yy;
    }
    // Colour table, to the right when there's room, else below.
    const bool side = w >= 76;
    int ty = side ? y + 1 : yy + 1;
    const int tx = side ? x + 52 : x + 2;
    for (const Colour c : allColours()) {
        if (ty >= y + h - 1)
            break;
        const ColourInfo &ci = info(c);
        const Style sw = bandStyle(c, p);
        const int xx = g.put(tx, ty, std::format(" {} ", ci.code), sw);
        const std::string digit = ci.digit ? std::to_string(*ci.digit) : " ";
        const std::string tol = ci.toleranceCentiPct ? formatTolerance(*ci.toleranceCentiPct, FormatOptions{.ascii = ascii}) : "";
        g.put(xx + 1, ty, fit(std::format("{:<7}{} {}", ci.name, digit, tol), x + w - xx - 3, ascii), p.overlay);
        ++ty;
    }
}

void drawPalette(Grid &g, const State &s, const Paint &p, const Glyphs &gl, int width, int height, bool ascii,
                 std::vector<Hit> &hits)
{
    const BandsState &b = s.bands;
    const auto valid = validColours(b, b.focus);
    const auto roles = slotRoles(b);
    const SlotRole role = std::cmp_less(b.focus, roles.size()) ? roles[sz(b.focus)] : SlotRole{};
    const int w = 26;
    const int h = std::min(static_cast<int>(valid.size()) + 2, height - 2);
    const int x = std::clamp(centreX(width, w), 0, std::max(0, width - w));
    const int y = std::max(1, std::min(height - 1 - h, 3));
    g.fill(x, y, w, h, p.overlay);
    box(g, x, y, w, h, gl, p.overlayBorder, true);
    g.put(x + 2, y, std::format(" {} ", slotTitle(b, b.focus)), p.overlayBorder);
    // The whole box scrolls with the wheel; rows also take clicks.
    hits.push_back({.x = x, .y = y, .w = w, .h = h, .action = {.kind = Action::Kind::PaletteRow, .value = -1}});
    const int rows = h - 2;
    const int top = std::clamp(s.paletteIndex - rows + 1, 0, std::max(0, static_cast<int>(valid.size()) - rows));
    for (int i = 0; i < rows && std::cmp_less(top + i, valid.size()); ++i) {
        const Colour c = valid[sz(top + i)];
        const bool hi = top + i == s.paletteIndex;
        const Style row = hi ? p.overlayHi : p.overlay;
        g.fill(x + 1, y + 1 + i, w - 2, 1, row);
        hits.push_back({.x = x + 1, .y = y + 1 + i, .w = w - 2, .h = 1,
                        .action = {.kind = Action::Kind::PaletteRow, .value = top + i}});
        const int xx = g.put(x + 2, y + 1 + i, std::format(" {} ", info(c).code), bandStyle(c, p));
        g.put(xx + 1, y + 1 + i, fit(std::format("{:<7} {}", info(c).name, colourMeaning(c, role, ascii)), x + w - xx - 3, ascii), row);
    }
}

// --- screens ---------------------------------------------------------------------

void drawBands(Grid &g, const State &s, Tier tier, const Paint &p, const Glyphs &gl, const ViewEnv &env, int width,
               int height, std::vector<Hit> &hits)
{
    const BandsState &b = s.bands;
    drawPartLine(g, 2, b, p, width, hits);
    const Result r = bandsResult(b, env.ascii);
    int y = 4;
    if (tier == Tier::Full) {
        drawPart(g, y, b, b.slots, b.focus, p, gl, width, &hits);
        y += 5;
        drawSlotBoxes(g, y, b, p, gl, width, env.ascii, hits);
        y += 4;
    } else {
        if (tier == Tier::Medium) {
            const std::span<const std::optional<Colour>> shown(b.slots.data(), sz(b.count));
            drawStrip(g, 3, y, shown, b.part, b.focus, p, gl, &hits);
            y += 2;
        }
        y = drawSlotLines(g, y, b, p, gl, width, env.ascii, hits) + 1;
    }
    drawResult(g, 2, y, width - 4, height - 1 - y, r, p, gl, tier != Tier::Compact, env.ascii, "also marked: ");
    const std::string_view hints = env.ascii
        ? "<- -> band - up/dn colour - 0-9 g s n p set - Enter palette - y copy - ? help - q quit"
        : "←→ band · ↑↓ colour · 0-9 g s n p set · ⏎ palette · y copy · ? help · q quit";
    drawFooter(g, s, p, hints, width, height, env.ascii);
}

void drawMarking(Grid &g, const State &s, Tier tier, const Paint &p, const Glyphs &gl, const ViewEnv &env, int width,
                 int height, std::vector<Hit> &hits)
{
    const MarkingState &m = s.marking;
    // Field: "Marking ▸ 4K7▏".
    int x = g.put(2, 2, "Marking ", p.dim);
    x = g.put(x, 2, std::string(gl.arrow) + " ", p.accent);
    const std::string partLabel = std::format("part: {}", !m.part ? "auto" : (*m.part == Part::Resistor ? "R" : (*m.part == Part::Inductor ? "L" : "C")));
    const int fieldW = std::max(8, width - x - term::textWidth(partLabel) - 6);
    // Scroll so the cursor stays visible.
    const int cursorCol = term::textWidth(std::string_view(m.text).substr(0, m.cursor));
    const int scroll = std::max(0, cursorCol - fieldW + 1);
    const std::string_view visible = term::truncateText(std::string_view(m.text).substr(term::truncateText(m.text, scroll).size()), fieldW);
    const Style fieldSt = p.colour ? Style{.fg = std::nullopt, .bg = term::rgb(s.theme == Theme::Light ? 0xeceff4 : 0x30343e), .attrs = attr::Bold} : plain(attr::Underline);
    g.fill(x, 2, fieldW, 1, fieldSt);
    g.put(x, 2, visible, fieldSt);
    const int cx = x + cursorCol - scroll;
    const std::string under = m.cursor < m.text.size()
        ? std::string(term::truncateText(std::string_view(m.text).substr(m.cursor), 1))
        : std::string(gl.cursor);
    g.set(cx, 2, under, p.colour ? Style{.fg = term::rgb(0x1b1b1b), .bg = term::rgb(0xf0c46c), .attrs = 0} : plain(attr::Reverse));
    const int px = width - 2 - term::textWidth(partLabel);
    g.put(px, 2, partLabel, m.part ? p.accent : p.dim);
    hits.push_back({.x = px, .y = 2, .w = term::textWidth(partLabel), .h = 1, .action = {.kind = Action::Kind::MarkingPart, .value = 0}});
    // Clicking in the field moves the cursor there (past the end: to the end).
    {
        std::size_t offset = term::truncateText(m.text, scroll).size();
        for (int col = 0; col < fieldW; ++col) {
            hits.push_back({.x = x + col, .y = 2, .w = 1, .h = 1,
                            .action = {.kind = Action::Kind::MarkingCursor, .value = static_cast<int>(offset)}});
            if (offset < m.text.size())
                offset += term::truncateText(std::string_view(m.text).substr(offset), 1).size();
        }
    }

    const Result r = markingResult(m, env.ascii);
    const int bandsRows = !r.bands ? 0 : (tier == Tier::Full ? 5 : (tier == Tier::Medium ? 2 : 0));
    const int examplesRow = tier == Tier::Compact ? 0 : 1;
    const int cardY = 4;
    const int cardH = std::max(3, height - 1 - examplesRow - bandsRows - cardY - 1);
    drawResult(g, 2, cardY, width - 4, cardH, r, p, gl, tier != Tier::Compact, env.ascii, "same value: ");
    const int y = cardY + cardH + 1;
    if (r.bands && bandsRows > 0 && y + bandsRows <= height - 1) {
        std::array<std::optional<Colour>, kMaxBands> slots{};
        for (std::size_t i = 0; i < r.bands->size() && i < sz(kMaxBands); ++i)
            slots.at(i) = (*r.bands)[i];
        BandsState shown;
        shown.part = r.bandsPart;
        shown.count = static_cast<int>(r.bands->size());
        shown.slots = slots;
        if (tier == Tier::Full) {
            drawPart(g, y, shown, slots, -1, p, gl, width, nullptr);
        } else {
            const std::span<const std::optional<Colour>> sp(slots.data(), r.bands->size());
            const int xx = g.put(2, y, "bands ", p.dim);
            drawStrip(g, xx, y, sp, r.bandsPart, -1, p, gl, nullptr);
        }
    }
    if (examplesRow > 0)
        g.put(2, height - 2, fit("Examples: 472  4702  01C  4K7  R47  104J  2A104K  4.7k  10uH  100nF", width - 4, env.ascii), p.dim);
    const std::string_view hints = env.ascii
        ? "Enter to Bands - Esc clear - Tab Bands - ^Y copy - F1 help - F3 part - ^C quit"
        : "⏎ to Bands · Esc clear · Tab Bands · ^Y copy · F1 help · F3 part · ^C quit";
    drawFooter(g, s, p, hints, width, height, env.ascii);
}

} // namespace

Tier tierFor(int width, int height) noexcept
{
    if (width < 40 || height < 12)
        return Tier::TooSmall;
    if (width < 60 || height < 20)
        return Tier::Compact;
    if (width < 80 || height < 24)
        return Tier::Medium;
    return Tier::Full;
}

Frame frame(const State &s, int width, int height, const ViewEnv &env)
{
    Frame f{.grid = Grid(width, height), .hits = {}};
    Grid &g = f.grid;
    std::vector<Hit> &hits = f.hits;
    const Paint p = paintFor(s.theme, env.level);
    const Glyphs gl = glyphs(env.ascii);
    const Tier tier = tierFor(width, height);
    if (tier == Tier::TooSmall) {
        const std::string msg = "terminal too small (needs 40x12)";
        const int y = height / 2;
        g.put(centreX(width, term::textWidth(msg)), y, fit(msg, width, env.ascii), p.warn);
        return f;
    }
    drawTitle(g, s, p, env, width, hits);
    hline(g, 0, 1, width, gl.rule, p.border);
    if (s.screen == Screen::Bands)
        drawBands(g, s, tier, p, gl, env, width, height, hits);
    else
        drawMarking(g, s, tier, p, gl, env, width, height, hits);
    if (s.overlay != Overlay::None) {
        // An overlay is modal: clicking outside it closes it, nothing below
        // reacts.
        hits.clear();
        hits.push_back({.x = 0, .y = 0, .w = width, .h = height, .action = {.kind = Action::Kind::CloseOverlay, .value = 0}});
    }
    if (s.overlay == Overlay::Help)
        drawHelp(g, p, gl, width, height, env.ascii);
    else if (s.overlay == Overlay::Palette && s.screen == Screen::Bands)
        drawPalette(g, s, p, gl, width, height, env.ascii, hits);
    return f;
}

Grid view(const State &s, int width, int height, const ViewEnv &env)
{
    return frame(s, width, height, env).grid;
}

} // namespace ncc::ui
