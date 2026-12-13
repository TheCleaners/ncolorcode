// SPDX-License-Identifier: MIT
#include "ui/State.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <ranges>
#include <utility>

#include "core/Marking.h"
#include "ui/Results.h"

namespace ncc::ui {

namespace {

using term::Key;
using term::KeyCode;

constexpr std::array<int, 5> kResistorCounts{3, 4, 5, 6, 1};
constexpr std::array<int, 3> kInductorCounts{3, 4, 5};
constexpr std::array<int, 4> kCapacitorCounts{3, 4, 5, 6};

constexpr std::array<Colour, 14> kPaletteOrder{
    Colour::Black, Colour::Brown, Colour::Red, Colour::Orange, Colour::Yellow,
    Colour::Green, Colour::Blue, Colour::Violet, Colour::Grey, Colour::White,
    Colour::Gold, Colour::Silver, Colour::Pink, Colour::None,
};

std::size_t idx(int i) { return static_cast<std::size_t>(i); }

// --- UTF-8 cursor movement for the marking field ---

bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U; }

std::size_t prevBoundary(const std::string &s, std::size_t at)
{
    if (at == 0)
        return 0;
    --at;
    while (at > 0 && isContinuation(s[at]))
        --at;
    return at;
}

std::size_t nextBoundary(const std::string &s, std::size_t at)
{
    if (at >= s.size())
        return s.size();
    ++at;
    while (at < s.size() && isContinuation(s[at]))
        ++at;
    return at;
}

// --- bands -------------------------------------------------------------------

void clampFocus(BandsState &b) { b.focus = std::clamp(b.focus, 0, b.count - 1); }

void setCount(BandsState &b, int count)
{
    b.count = count;
    for (int i = count; i < kMaxBands; ++i)
        b.slots.at(idx(i)).reset();
    clampFocus(b);
}

void setPart(BandsState &b, Part p)
{
    b.part = p;
    const auto counts = bandCounts(p);
    if (std::ranges::find(counts, b.count) == counts.end())
        setCount(b, std::ranges::max(counts) < b.count ? std::ranges::max(counts) : counts.front());
}

void setSlot(BandsState &b, Colour c)
{
    b.slots.at(idx(b.focus)) = c;
    if (b.focus < b.count - 1)
        ++b.focus;
}

void stepColour(BandsState &b, int dir)
{
    const auto valid = validColours(b, b.focus);
    if (valid.empty())
        return;
    const auto &cur = b.slots.at(idx(b.focus));
    const auto it = cur ? std::ranges::find(valid, *cur) : valid.end();
    int i = 0;
    if (it == valid.end())
        i = dir > 0 ? 0 : static_cast<int>(valid.size()) - 1;
    else
        i = (static_cast<int>(it - valid.begin()) + dir + static_cast<int>(valid.size())) % static_cast<int>(valid.size());
    b.slots.at(idx(b.focus)) = valid.at(idx(i));
}

std::optional<Colour> directColour(const Key &k)
{
    if (k.code != KeyCode::Char || k.alt || k.text.size() != 1)
        return std::nullopt;
    const char c = k.text[0];
    if (c >= '0' && c <= '9')
        return colourForDigit(c - '0');
    switch (c) {
    case 'g': return Colour::Gold;
    case 's': return Colour::Silver;
    case 'n': return Colour::None;
    case 'p': return Colour::Pink;
    default:  return std::nullopt;
    }
}

Theme nextTheme(Theme t)
{
    switch (t) {
    case Theme::Dark:        return Theme::Light;
    case Theme::Light:       return Theme::Colourblind;
    case Theme::Colourblind: return Theme::Mono;
    case Theme::Mono:        return Theme::Dark;
    }
    return Theme::Dark;
}

Part nextPart(Part p)
{
    switch (p) {
    case Part::Resistor:  return Part::Inductor;
    case Part::Inductor:  return Part::Capacitor;
    case Part::Capacitor: return Part::Resistor;
    }
    return Part::Resistor;
}

void copy(State &s, Effects &fx)
{
    const Result r = s.screen == Screen::Bands ? bandsResult(s.bands) : markingResult(s.marking);
    if (r.status != Result::Status::Ok || r.copy.empty()) {
        s.flash = "nothing to copy yet";
        return;
    }
    fx.clipboard = r.copy;
    // OSC 52 has no reply: say it was sent, not that it arrived (tmux and
    // some terminals ignore it unless configured to allow it).
    s.flash = "sent to clipboard: " + r.copy;
}

// Enter on Marking: show the value as bands.
void markingToBands(State &s)
{
    const Result r = markingResult(s.marking);
    if (r.status != Result::Status::Ok) {
        s.flash = "type a marking or value first";
        return;
    }
    if (!r.bands) {
        s.flash = "no colour bands for this value";
        return;
    }
    BandsState b;
    b.part = r.bandsPart;
    b.count = static_cast<int>(r.bands->size());
    for (std::size_t i = 0; i < r.bands->size() && i < idx(kMaxBands); ++i)
        b.slots.at(i) = (*r.bands)[i];
    b.focus = 0;
    s.bands = b;
    s.screen = Screen::Bands;
}

void paletteKey(State &s, const Key &k)
{
    const auto valid = validColours(s.bands, s.bands.focus);
    const int n = static_cast<int>(valid.size());
    if (n == 0) {
        s.overlay = Overlay::None;
        return;
    }
    switch (k.code) {
    case KeyCode::Up:   s.paletteIndex = (s.paletteIndex + n - 1) % n; return;
    case KeyCode::Down: s.paletteIndex = (s.paletteIndex + 1) % n; return;
    case KeyCode::Home: s.paletteIndex = 0; return;
    case KeyCode::End:  s.paletteIndex = n - 1; return;
    case KeyCode::Enter:
        setSlot(s.bands, valid.at(idx(std::clamp(s.paletteIndex, 0, n - 1))));
        s.overlay = Overlay::None;
        return;
    case KeyCode::Escape: s.overlay = Overlay::None; return;
    default: break;
    }
    if (k.is("k")) s.paletteIndex = (s.paletteIndex + n - 1) % n;
    else if (k.is("j")) s.paletteIndex = (s.paletteIndex + 1) % n;
    else if (k.is("q")) s.overlay = Overlay::None;
    else if (const auto c = directColour(k)) { // a direct key picks and closes
        setSlot(s.bands, *c);
        s.overlay = Overlay::None;
    }
}

// The mouse is the terminal's or the app's: while the app has it, the
// terminal's own drag-to-select needs Shift held.
void toggleMouse(State &s)
{
    s.mouse = !s.mouse;
    s.flash = s.mouse ? "mouse on (Shift+drag selects text)" : "mouse off: drag selects text";
}

void bandsKey(State &s, const Key &k, Effects &fx)
{
    BandsState &b = s.bands;
    if (const auto c = directColour(k)) {
        setSlot(b, *c);
        return;
    }
    switch (k.code) {
    case KeyCode::Left:  b.focus = std::max(0, b.focus - 1); return;
    case KeyCode::Right: b.focus = std::min(b.count - 1, b.focus + 1); return;
    case KeyCode::Home:  b.focus = 0; return;
    case KeyCode::End:   b.focus = b.count - 1; return;
    case KeyCode::Up:    stepColour(b, -1); return;
    case KeyCode::Down:  stepColour(b, 1); return;
    case KeyCode::Enter: {
        const auto valid = validColours(b, b.focus);
        const auto &cur = b.slots.at(idx(b.focus));
        const auto it = cur ? std::ranges::find(valid, *cur) : valid.end();
        s.paletteIndex = it == valid.end() ? 0 : static_cast<int>(it - valid.begin());
        s.overlay = Overlay::Palette;
        return;
    }
    case KeyCode::Backspace:
        if (!b.slots.at(idx(b.focus)) && b.focus > 0)
            --b.focus;
        b.slots.at(idx(b.focus)).reset();
        return;
    case KeyCode::Delete:
        b.slots.at(idx(b.focus)).reset();
        return;
    case KeyCode::Escape:
        b.slots = {};
        b.focus = 0;
        return;
    default: break;
    }
    if (k.code != KeyCode::Char || k.alt)
        return;
    if (k.text == "h") b.focus = std::max(0, b.focus - 1);
    else if (k.text == "l") b.focus = std::min(b.count - 1, b.focus + 1);
    else if (k.text == "k") stepColour(b, -1);
    else if (k.text == "j") stepColour(b, 1);
    else if (k.text == "b") {
        const auto counts = bandCounts(b.part);
        const auto it = std::ranges::find(counts, b.count);
        setCount(b, it == counts.end() || it + 1 == counts.end() ? counts.front() : *(it + 1));
    }
    else if (k.text == "R") setPart(b, Part::Resistor);
    else if (k.text == "L") setPart(b, Part::Inductor);
    else if (k.text == "C") setPart(b, Part::Capacitor);
    else if (k.text == "x") {
        std::reverse(b.slots.begin(), b.slots.begin() + b.count);
        b.focus = b.count - 1 - b.focus;
    }
    else if (k.text == "y") copy(s, fx);
    else if (k.text == "t") s.theme = nextTheme(s.theme);
    else if (k.text == "m") toggleMouse(s);
    else if (k.text == "?") s.overlay = Overlay::Help;
    else if (k.text == "q") s.quit = true;
}

void markingKey(State &s, const Key &k)
{
    MarkingState &m = s.marking;
    switch (k.code) {
    case KeyCode::Char:
        if (!k.alt) {
            m.text.insert(m.cursor, k.text);
            m.cursor += k.text.size();
        }
        return;
    case KeyCode::Backspace:
        if (m.cursor > 0) {
            const std::size_t from = prevBoundary(m.text, m.cursor);
            m.text.erase(from, m.cursor - from);
            m.cursor = from;
        }
        return;
    case KeyCode::Delete:
        if (m.cursor < m.text.size())
            m.text.erase(m.cursor, nextBoundary(m.text, m.cursor) - m.cursor);
        return;
    case KeyCode::Left:  m.cursor = prevBoundary(m.text, m.cursor); return;
    case KeyCode::Right: m.cursor = nextBoundary(m.text, m.cursor); return;
    case KeyCode::Home:  m.cursor = 0; return;
    case KeyCode::End:   m.cursor = m.text.size(); return;
    case KeyCode::Escape:
        m.text.clear();
        m.cursor = 0;
        return;
    case KeyCode::Enter:
        markingToBands(s);
        return;
    case KeyCode::Ctrl:
        if (k.text == "a") m.cursor = 0;
        else if (k.text == "e") m.cursor = m.text.size();
        else if (k.text == "u") { m.text.erase(0, m.cursor); m.cursor = 0; }
        else if (k.text == "k") m.text.erase(m.cursor);
        else if (k.text == "b") m.cursor = prevBoundary(m.text, m.cursor);
        else if (k.text == "f") m.cursor = nextBoundary(m.text, m.cursor);
        return;
    default:
        return;
    }
}

} // namespace

Action actionAt(std::span<const Hit> hits, int x, int y)
{
    for (const Hit &h : std::views::reverse(hits)) {
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h)
            return h.action;
    }
    return {};
}

State click(State s, const term::MouseEvent &m, std::span<const Hit> hits)
{
    const bool wheelUp = m.button == 64;
    const bool wheelDown = m.button == 65;
    const bool leftPress = m.button == 0 && m.press;
    if (!wheelUp && !wheelDown && !leftPress)
        return s; // releases, drags and other buttons do nothing
    const Action a = actionAt(hits, m.x, m.y);
    if (a.kind == Action::Kind::None)
        return s;
    s.flash.clear();
    const int dir = wheelUp ? -1 : 1;
    switch (a.kind) {
    case Action::Kind::None:
        break;
    case Action::Kind::Screen:
        if (leftPress)
            s.screen = a.value == 0 ? Screen::Bands : Screen::Marking;
        break;
    case Action::Kind::Part:
        if (leftPress)
            setPart(s.bands, static_cast<Part>(a.value));
        break;
    case Action::Kind::BandCount:
        if (leftPress) {
            const auto counts = bandCounts(s.bands.part);
            if (std::ranges::find(counts, a.value) != counts.end())
                setCount(s.bands, a.value);
        }
        break;
    case Action::Kind::Slot:
        if (a.value < 0 || a.value >= s.bands.count)
            break;
        if (leftPress) {
            if (s.bands.focus == a.value) { // a second click opens the palette
                Effects none;
                s = update(std::move(s), term::Key::of(term::KeyCode::Enter), none);
            } else {
                s.bands.focus = a.value;
            }
        } else {
            s.bands.focus = a.value;
            stepColour(s.bands, dir);
        }
        break;
    case Action::Kind::PaletteRow: {
        const auto valid = validColours(s.bands, s.bands.focus);
        const int n = static_cast<int>(valid.size());
        if (n == 0)
            break;
        if (leftPress && a.value >= 0 && a.value < n) {
            setSlot(s.bands, valid.at(idx(a.value)));
            s.overlay = Overlay::None;
        } else if (!leftPress) {
            s.paletteIndex = std::clamp(s.paletteIndex + dir, 0, n - 1);
        }
        break;
    }
    case Action::Kind::CloseOverlay:
        if (leftPress)
            s.overlay = Overlay::None;
        break;
    case Action::Kind::MarkingPart:
        if (leftPress) {
            Effects none;
            s = update(std::move(s), term::Key::f(3), none);
        }
        break;
    case Action::Kind::MarkingCursor:
        if (leftPress) {
            s.marking.cursor = std::min(static_cast<std::size_t>(std::max(a.value, 0)), s.marking.text.size());
            while (s.marking.cursor > 0 && s.marking.cursor < s.marking.text.size() &&
                   isContinuation(s.marking.text[s.marking.cursor]))
                --s.marking.cursor;
        }
        break;
    }
    return s;
}

std::string_view themeName(Theme t) noexcept
{
    switch (t) {
    case Theme::Dark:        return "dark";
    case Theme::Light:       return "light";
    case Theme::Colourblind: return "colourblind";
    case Theme::Mono:        return "mono";
    }
    return {};
}

std::optional<Theme> parseTheme(std::string_view s) noexcept
{
    for (const Theme t : {Theme::Dark, Theme::Light, Theme::Colourblind, Theme::Mono}) {
        if (themeName(t) == s)
            return t;
    }
    return std::nullopt;
}

std::span<const int> bandCounts(Part p) noexcept
{
    switch (p) {
    case Part::Resistor:  return kResistorCounts;
    case Part::Inductor:  return kInductorCounts;
    case Part::Capacitor: return kCapacitorCounts;
    }
    return kResistorCounts;
}

std::vector<SlotRole> slotRoles(const BandsState &b)
{
    BandScheme scheme = BandScheme::Iec60062;
    if (b.part == Part::Inductor) {
        const bool silverFirst = b.slots.at(0) == Colour::Silver;
        scheme = (b.count == 5 || (b.count == 4 && silverFirst)) ? BandScheme::Mil15305 : BandScheme::EiaInductor;
    }
    std::vector<SlotRole> out;
    if (b.count == 1) {
        out.push_back({.role = BandRole::Digit, .scheme = BandScheme::Iec60062});
        return out;
    }
    for (const BandRole r : bandLayout(scheme, b.count))
        out.push_back({.role = r, .scheme = scheme});
    return out;
}

std::vector<Colour> validColours(const BandsState &b, int slot)
{
    std::vector<Colour> out;
    if (b.count == 1) { // zero-ohm link
        out.push_back(Colour::Black);
        return out;
    }
    const auto roles = slotRoles(b);
    if (slot < 0 || std::cmp_greater_equal(slot, roles.size()))
        return out;
    const SlotRole r = roles.at(idx(slot));
    for (const Colour c : kPaletteOrder) {
        bool ok = colourValidFor(c, r.role, r.scheme);
        // A 4-band inductor can start with the MIL silver identifier.
        if (!ok && b.part == Part::Inductor && b.count == 4 && slot == 0 && c == Colour::Silver)
            ok = true;
        if (ok)
            out.push_back(c);
    }
    return out;
}

std::string colourMeaning(Colour c, SlotRole r, bool ascii)
{
    const ColourInfo &ci = info(c);
    const std::string times = ascii ? "x" : "×";
    switch (r.role) {
    case BandRole::Digit:
        return ci.digit ? std::to_string(*ci.digit) : std::string{};
    case BandRole::DigitOrPoint:
        if (c == Colour::Gold)
            return "point";
        return ci.digit ? std::to_string(*ci.digit) : std::string{};
    case BandRole::Multiplier: {
        const auto e = multiplierExp(c, r.scheme);
        if (!e)
            return {};
        static constexpr std::array<std::string_view, 13> kMult{
            "0.001", "0.01", "0.1", "1", "10", "100", "1k", "10k", "100k", "1M", "10M", "100M", "1G"};
        const int i = *e + 3;
        return i >= 0 && std::cmp_less(i, kMult.size()) ? times + std::string(kMult.at(idx(i))) : std::string{};
    }
    case BandRole::Tolerance: {
        const auto t = toleranceCentiPct(c, r.scheme);
        return t ? formatTolerance(*t, FormatOptions{.ascii = ascii}) : std::string{};
    }
    case BandRole::Tempco:
        return ci.tempcoPpm ? std::format("{}ppm", *ci.tempcoPpm) : std::string{};
    case BandRole::Identifier:
        return c == Colour::Silver ? "MIL" : std::string{};
    }
    return {};
}

std::string slotTitle(const BandsState &b, int slot)
{
    if (b.count == 1)
        return "zero ohm";
    const auto roles = slotRoles(b);
    if (slot < 0 || std::cmp_greater_equal(slot, roles.size()))
        return {};
    static constexpr std::array<std::string_view, 3> kOrdinal{"1st", "2nd", "3rd"};
    int digitIndex = 0;
    for (int i = 0; i < slot; ++i) {
        const BandRole r = roles.at(idx(i)).role;
        if (r == BandRole::Digit || r == BandRole::DigitOrPoint)
            ++digitIndex;
    }
    switch (roles.at(idx(slot)).role) {
    case BandRole::Digit:        return std::format("{} digit", kOrdinal.at(idx(std::min(digitIndex, 2))));
    case BandRole::DigitOrPoint: return std::format("{} value", kOrdinal.at(idx(std::min(digitIndex, 2))));
    case BandRole::Multiplier:   return "multiplier";
    case BandRole::Tolerance:    return "tolerance";
    case BandRole::Tempco:       return "temp. coeff.";
    case BandRole::Identifier:   return "MIL band";
    }
    return {};
}

std::optional<std::vector<Colour>> enteredBands(const BandsState &b)
{
    std::vector<Colour> out;
    for (int i = 0; i < b.count; ++i) {
        const auto &c = b.slots.at(idx(i));
        if (!c)
            return std::nullopt;
        out.push_back(*c);
    }
    return out;
}

State update(State s, const Key &key, Effects &fx)
{
    s.flash.clear();

    // Overlays take the keys first.
    if (s.overlay == Overlay::Help) {
        if (key.code == KeyCode::Ctrl && key.text == "c")
            s.quit = true;
        else if (key.code == KeyCode::Escape || key.code == KeyCode::Enter ||
                 (key.code == KeyCode::F && key.fn == 1) || key.is("?") || key.is("q"))
            s.overlay = Overlay::None;
        return s;
    }
    if (s.overlay == Overlay::Palette) {
        if (key.code == KeyCode::Ctrl && key.text == "c")
            s.quit = true;
        else
            paletteKey(s, key);
        return s;
    }

    // Keys that work on every screen (docs/ux.md §5).
    switch (key.code) {
    case KeyCode::Tab:
    case KeyCode::BackTab:
        s.screen = s.screen == Screen::Bands ? Screen::Marking : Screen::Bands;
        return s;
    case KeyCode::F:
        if (key.fn == 1) {
            s.overlay = Overlay::Help;
        } else if (key.fn == 2) {
            s.theme = nextTheme(s.theme);
        } else if (key.fn == 4) {
            toggleMouse(s);
        } else if (key.fn == 3) {
            if (s.screen == Screen::Bands) {
                setPart(s.bands, nextPart(s.bands.part));
            } else {
                auto &p = s.marking.part;
                p = !p ? std::optional(Part::Resistor)
                       : (*p == Part::Capacitor ? std::nullopt : std::optional(nextPart(*p)));
            }
        }
        return s;
    case KeyCode::Ctrl:
        if (key.text == "c") {
            s.quit = true;
            return s;
        }
        if (key.text == "y") {
            copy(s, fx);
            return s;
        }
        break;
    default:
        break;
    }

    if (s.screen == Screen::Bands)
        bandsKey(s, key, fx);
    else
        markingKey(s, key);
    return s;
}

std::string saveSettings(const State &s)
{
    std::string partName;
    switch (s.bands.part) {
    case Part::Resistor:  partName = "resistor"; break;
    case Part::Inductor:  partName = "inductor"; break;
    case Part::Capacitor: partName = "capacitor"; break;
    }
    return std::format("# ncolorcode settings (rewritten on exit)\n"
                       "theme = {}\nscreen = {}\npart = {}\nbands = {}\nmouse = {}\n",
                       themeName(s.theme), s.screen == Screen::Bands ? "bands" : "marking",
                       partName, s.bands.count, s.mouse ? "on" : "off");
}

State loadSettings(State s, std::string_view text)
{
    const auto trim = [](std::string_view v) {
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1);
        return v;
    };
    while (!text.empty()) {
        const auto nl = text.find('\n');
        const std::string_view line = trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (line.empty() || line.front() == '#')
            continue;
        const auto eq = line.find('=');
        if (eq == std::string_view::npos)
            continue;
        const std::string_view key = trim(line.substr(0, eq));
        const std::string_view val = trim(line.substr(eq + 1));
        if (key == "theme") {
            if (const auto t = parseTheme(val)) s.theme = *t;
        } else if (key == "mouse") {
            if (val == "on") s.mouse = true;
            else if (val == "off") s.mouse = false;
        } else if (key == "screen") {
            if (val == "bands") s.screen = Screen::Bands;
            else if (val == "marking") s.screen = Screen::Marking;
        } else if (key == "part") {
            if (val == "resistor") setPart(s.bands, Part::Resistor);
            else if (val == "inductor") setPart(s.bands, Part::Inductor);
            else if (val == "capacitor") setPart(s.bands, Part::Capacitor);
        } else if (key == "bands") {
            int n = 0;
            if (std::from_chars(val.data(), val.data() + val.size(), n).ec == std::errc{}) {
                const auto counts = bandCounts(s.bands.part);
                if (std::ranges::find(counts, n) != counts.end())
                    setCount(s.bands, n);
            }
        }
    }
    return s;
}

} // namespace ncc::ui
