// SPDX-License-Identifier: MIT
#include "core/Marking.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>

#include "core/ESeries.h"

// Sources:
//   IEC 60062 letter code ("RKM"): R K M G T and L (milli) as the decimal
//     point for resistance; lowercase p n µ m and F for capacitance; the
//     tolerance letters, incl. absolute pF tolerances for C < 10 pF and the
//     asymmetric Q S T Z. Inductors: R as the decimal point in µH is common
//     manufacturer practice (e.g. 4R7 = 4.7 µH), not part of the standard.
//   3-digit codes: two significant digits and a power of ten. Capacitors in
//     pF, where a third digit of 8 means ×0.01 and 9 means ×0.1 (7 unused);
//     SMD inductors in µH. 4-digit resistor codes: three digits + exponent.
//   EIA-96: two digits index the E96 series (01 = 100 … 96 = 976), the
//     letter multiplies: Z ×0.001, Y/R ×0.01, X/S ×0.1, A ×1, B/H ×10,
//     C ×100, D ×1k, E ×10k, F ×100k.
//   EIA capacitor DC voltage codes (EIA-198), e.g. 1H = 50 V, 2A = 100 V.
// Capacitor tolerance letter P is deliberately not decoded: EIA uses it for
// +100/−0 %, IEC 60062 for ±0.02 %.

namespace ncc {

namespace {

// --- small text helpers ------------------------------------------------------

bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }

bool allDigits(std::string_view s) noexcept
{
    return !s.empty() && std::ranges::all_of(s, isDigit);
}

int digitValue(char c) noexcept { return c - '0'; }

std::int64_t digitsValue(std::string_view s) noexcept
{
    std::int64_t v = 0;
    for (const char c : s)
        v = v * 10 + digitValue(c);
    return v;
}

void replaceAll(std::string &s, std::string_view from, std::string_view to)
{
    for (std::size_t pos = 0; (pos = s.find(from, pos)) != std::string::npos; pos += to.size())
        s.replace(pos, from.size(), to);
}

// "µ"/"μ" → "u", "Ω"/"Ω" → "ohm", whitespace collapsed and trimmed.
std::string normalise(std::string_view text)
{
    std::string s(text);
    replaceAll(s, "µ", "u"); // micro sign
    replaceAll(s, "μ", "u"); // Greek mu
    replaceAll(s, "Ω", "ohm"); // ohm sign
    replaceAll(s, "Ω", "ohm"); // Greek omega
    std::string out;
    bool space = false;
    for (const char c : s) {
        if (std::isspace(static_cast<unsigned char>(c)) != 0) {
            space = !out.empty();
            continue;
        }
        if (space)
            out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::vector<std::string_view> splitSpaces(std::string_view s)
{
    std::vector<std::string_view> out;
    while (!s.empty()) {
        const auto cut = s.find(' ');
        out.push_back(s.substr(0, cut));
        if (cut == std::string_view::npos)
            break;
        s.remove_prefix(cut + 1);
    }
    return out;
}

// "4.7" / "47" / ".47" → exact value; nullopt otherwise.
std::optional<Value> parseDecimal(std::string_view s)
{
    const auto dot = s.find('.');
    const std::string_view ip = s.substr(0, dot);
    const std::string_view fp = dot == std::string_view::npos ? std::string_view{} : s.substr(dot + 1);
    if ((ip.empty() && fp.empty()) || (!ip.empty() && !allDigits(ip)) || (!fp.empty() && !allDigits(fp)))
        return std::nullopt;
    if (ip.size() + fp.size() > 15)
        return std::nullopt;
    return makeValue(digitsValue(std::string(ip) + std::string(fp)), -static_cast<int>(fp.size()));
}

std::string superscript(int n, const FormatOptions &opt)
{
    if (opt.ascii)
        return std::format("^{}", n);
    static constexpr std::array<std::string_view, 10> kSup{
        "⁰", "¹", "²", "³", "⁴",
        "⁵", "⁶", "⁷", "⁸", "⁹"};
    std::string out = n < 0 ? "⁻" : "";
    for (const char c : std::to_string(n < 0 ? -n : n))
        out += kSup.at(static_cast<std::size_t>(digitValue(c)));
    return out;
}

std::string_view timesSign(const FormatOptions &opt) noexcept { return opt.ascii ? "x" : "×"; }

// "47 × 10² Ω"
std::string pow10Text(std::string_view sig, int exp, std::string_view unit, const FormatOptions &opt)
{
    return std::format("{} {} 10{} {}", sig, timesSign(opt), superscript(exp, opt), unit);
}

// --- voltage codes -----------------------------------------------------------

struct VoltageCode {
    std::string_view code;
    int              mantissa;
    int              exp;
};

constexpr std::array<VoltageCode, 45> kVoltageCodes{{
    {"0E", 25, -1}, {"0G", 4, 0},   {"0L", 55, -1}, {"0J", 63, -1}, {"1A", 1, 1},
    {"1C", 16, 0},  {"1D", 2, 1},   {"1E", 25, 0},  {"1V", 35, 0},  {"1G", 4, 1},
    {"1H", 5, 1},   {"1J", 63, 0},  {"1M", 7, 1},   {"1U", 75, 0},  {"1K", 8, 1},
    {"2A", 1, 2},   {"2Q", 11, 1},  {"2B", 125, 0}, {"2C", 16, 1},  {"2Z", 18, 1},
    {"2D", 2, 2},   {"2P", 22, 1},  {"2E", 25, 1},  {"2F", 315, 0}, {"2V", 35, 1},
    {"2G", 4, 2},   {"2W", 45, 1},  {"2J", 63, 1},  {"2I", 65, 1},  {"2K", 8, 2},
    {"3A", 1, 3},   {"3L", 12, 2},  {"3B", 125, 1}, {"3N", 15, 2},  {"3C", 16, 2},
    {"3D", 2, 3},   {"3E", 25, 2},  {"3F", 3, 3},   {"3G", 4, 3},   {"3H", 5, 3},
    {"3I", 6, 3},   {"3J", 63, 2},  {"3U", 75, 2},  {"3K", 8, 3},   {"4A", 1, 4},
}};

std::optional<Value> voltageCode(std::string_view code)
{
    for (const VoltageCode &v : kVoltageCodes) {
        if (v.code == code)
            return makeValue(v.mantissa, v.exp);
    }
    return std::nullopt;
}

// "50V", "6.3V", "1kV".
std::optional<Value> voltageValue(std::string_view s)
{
    if (s.size() < 2 || (s.back() != 'V' && s.back() != 'v'))
        return std::nullopt;
    s.remove_suffix(1);
    int exp = 0;
    if (!s.empty() && (s.back() == 'k' || s.back() == 'K')) {
        exp = 3;
        s.remove_suffix(1);
    }
    const auto v = parseDecimal(s);
    if (!v)
        return std::nullopt;
    return makeValue(v->mantissa, v->exp10 + exp);
}

// --- EIA-96 ------------------------------------------------------------------

std::optional<int> eia96Exp(char letter) noexcept
{
    switch (std::toupper(static_cast<unsigned char>(letter))) {
    case 'Z': return -3;
    case 'Y': case 'R': return -2;
    case 'X': case 'S': return -1;
    case 'A': return 0;
    case 'B': case 'H': return 1;
    case 'C': return 2;
    case 'D': return 3;
    case 'E': return 4;
    case 'F': return 5;
    default:  return std::nullopt;
    }
}

constexpr std::array<char, 9> kEia96Letters{'Z', 'Y', 'X', 'A', 'B', 'C', 'D', 'E', 'F'}; // exp -3 … 5

// --- letter code (RKM) -------------------------------------------------------

struct RkmLetter {
    Part part;
    int  exp;
};

std::optional<RkmLetter> rkmLetter(char c) noexcept
{
    switch (c) {
    case 'R': case 'r': return RkmLetter{Part::Resistor, 0};
    case 'K': case 'k': return RkmLetter{Part::Resistor, 3};
    case 'M':           return RkmLetter{Part::Resistor, 6};
    case 'G':           return RkmLetter{Part::Resistor, 9};
    case 'T':           return RkmLetter{Part::Resistor, 12};
    case 'L':           return RkmLetter{Part::Resistor, -3};
    // Capacitors are often printed in capitals ("4N7", "3P3"); unlike M/m
    // these capitals have no other meaning in the decimal-point position.
    case 'p': case 'P': return RkmLetter{Part::Capacitor, -12};
    case 'n': case 'N': return RkmLetter{Part::Capacitor, -9};
    case 'u': case 'U': return RkmLetter{Part::Capacitor, -6};
    case 'm':           return RkmLetter{Part::Capacitor, -3};
    case 'F':           return RkmLetter{Part::Capacitor, 0};
    default:            return std::nullopt;
    }
}

// --- reading collection ------------------------------------------------------

class Collector {
public:
    Collector(std::optional<Part> only, std::optional<Value> volts)
        : m_only(only), m_volts(volts) {}

    void add(MarkingReading r)
    {
        if (m_only && r.part != *m_only)
            return;
        // A voltage rating ("2A", "50V") means a capacitor.
        if (m_volts && r.part != Part::Capacitor)
            return;
        const bool dup = std::ranges::any_of(m_out, [&](const MarkingReading &o) {
            return o.part == r.part && o.value == r.value;
        });
        if (dup)
            return;
        if (r.part == Part::Capacitor)
            r.ratedVolts = m_volts;
        m_out.push_back(std::move(r));
    }

    [[nodiscard]] bool empty() const noexcept { return m_out.empty(); }
    std::vector<MarkingReading> take() { return std::move(m_out); }

private:
    std::optional<Part>         m_only;
    std::optional<Value>        m_volts;
    std::vector<MarkingReading> m_out;
};

MarkingReading reading(Part part, Value v, std::string scheme, std::string explanation)
{
    MarkingReading r;
    r.part = part;
    r.value = v;
    r.scheme = std::move(scheme);
    r.explanation = std::move(explanation);
    return r;
}

void applyToleranceLetter(MarkingReading &r, char letter)
{
    if (letter == '\0')
        return;
    if (const auto t = toleranceForLetter(letter, r.part, r.value))
        r.tolerance = t;
    else
        r.notes.push_back(std::format("'{}' isn't a known {} tolerance letter", letter, partName(r.part)));
}

void threeDigit(std::string_view code, char tolLetter, Collector &out, const FormatOptions &opt)
{
    const std::int64_t sig = digitsValue(code.substr(0, 2));
    const int m = digitValue(code[2]);
    const std::string sigText(code.substr(0, 2));

    // Resistor (Ω) and inductor (µH): plain power of ten.
    if (tolLetter == '\0') {
        out.add(reading(Part::Resistor, makeValue(sig, m), "3-digit resistor code",
                        pow10Text(sigText, m, unitSymbol(Unit::Ohm, opt), opt)));
    }
    // Capacitor (pF): 8 → ×0.01, 9 → ×0.1, 7 unused.
    if (m != 7) {
        const int capExp = m == 8 ? -2 : (m == 9 ? -1 : m);
        auto r = reading(Part::Capacitor, makeValue(sig, capExp - 12), "3-digit capacitor code",
                         pow10Text(sigText, capExp, "pF", opt));
        applyToleranceLetter(r, tolLetter);
        if (m == 8 || m == 9)
            r.notes.push_back(std::format("a last digit of {} means {} {} on capacitor codes", m, timesSign(opt),
                                          m == 8 ? "0.01" : "0.1"));
        out.add(std::move(r));
    }
    if (tolLetter == '\0' && m <= 6) {
        out.add(reading(Part::Inductor, makeValue(sig, m - 6), "3-digit inductor code",
                        pow10Text(sigText, m, opt.ascii ? "uH" : "µH", opt)));
    }
}

void fourDigit(std::string_view code, Collector &out, const FormatOptions &opt)
{
    const std::int64_t sig = digitsValue(code.substr(0, 3));
    const int m = digitValue(code[3]);
    auto r = reading(Part::Resistor, makeValue(sig, m), "4-digit resistor code",
                     pow10Text(code.substr(0, 3), m, unitSymbol(Unit::Ohm, opt), opt));
    r.notes.emplace_back("4-digit codes are used on 1% (and tighter) parts");
    out.add(std::move(r));
}

void eia96(std::string_view code, Collector &out, const FormatOptions &opt)
{
    const auto idx = digitsValue(code.substr(0, 2));
    const auto exp = eia96Exp(code[2]);
    if (idx < 1 || idx > 96 || !exp)
        return;
    const int base = seriesValues(ESeries::E96)[static_cast<std::size_t>(idx - 1)];
    auto r = reading(Part::Resistor, makeValue(base, *exp), "EIA-96 code",
                     std::format("{} = {}, {} = {} 10{}", code.substr(0, 2), base,
                                 static_cast<char>(std::toupper(static_cast<unsigned char>(code[2]))),
                                 timesSign(opt), superscript(*exp, opt)));
    r.tolerance = toleranceForLetter('F', Part::Resistor, r.value); // EIA-96 parts are ±1 %
    out.add(std::move(r));
}

void rkm(std::string_view code, Collector &out, const FormatOptions &opt)
{
    const auto lp = static_cast<std::size_t>(std::ranges::find_if_not(code, isDigit) - code.begin());
    if (lp >= code.size())
        return;
    const char letter = code[lp];
    const auto meaning = rkmLetter(letter);
    if (!meaning)
        return;
    const std::string_view pre = code.substr(0, lp);
    std::string_view rest = code.substr(lp + 1);
    const auto postLen = static_cast<std::size_t>(std::ranges::find_if_not(rest, isDigit) - rest.begin());
    const std::string_view post = rest.substr(0, postLen);
    rest.remove_prefix(postLen);
    if (pre.empty() && post.empty())
        return;
    // After a capacitance letter a trailing F or H is a unit ("10uF", "100nH"),
    // which typedValue() reads; it isn't a tolerance letter.
    if (meaning->part == Part::Capacitor && post.empty() && (rest == "F" || rest == "H"))
        return;
    char tol = '\0';
    if (rest.size() == 1 && std::isupper(static_cast<unsigned char>(rest[0])) != 0)
        tol = rest[0];
    else if (!rest.empty())
        return;
    if (pre.size() + post.size() > 15)
        return;

    const Value v = makeValue(digitsValue(std::string(pre) + std::string(post)),
                              meaning->exp - static_cast<int>(post.size()));
    const std::string expl = std::format("{} marks the decimal point", letter);
    auto r = reading(meaning->part, v, "letter code (IEC 60062)", expl);
    applyToleranceLetter(r, tol);
    if (meaning->part == Part::Resistor && v.mantissa == 0) {
        r.zeroOhm = true;
        r.notes.emplace_back("zero-ohm link (a jumper in a resistor package)");
    }
    out.add(std::move(r));

    // Inductors: R as the decimal point in µH (manufacturer practice).
    if (letter == 'R' || letter == 'r') {
        auto l = reading(Part::Inductor, makeValue(v.mantissa, v.exp10 - 6), "R-notation inductor code",
                         std::format("{} marks the decimal point, in {}", letter, opt.ascii ? "uH" : "µH"));
        l.notes.emplace_back("R-notation for inductors is manufacturer practice, not a standard");
        applyToleranceLetter(l, tol);
        out.add(std::move(l));
    }
}

void typedValue(std::string_view code, Collector &out)
{
    // number [prefix] [unit]
    std::size_t i = 0;
    while (i < code.size() && (isDigit(code[i]) || code[i] == '.'))
        ++i;
    const auto num = parseDecimal(code.substr(0, i));
    if (!num)
        return;
    std::string_view rest = code.substr(i);

    std::optional<Part> unitPart;
    const auto endsWithCi = [&](std::string_view suffix) {
        if (rest.size() < suffix.size())
            return false;
        const auto tail = rest.substr(rest.size() - suffix.size());
        return std::ranges::equal(tail, suffix, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == b;
        });
    };
    if (endsWithCi("ohms")) { unitPart = Part::Resistor; rest.remove_suffix(4); }
    else if (endsWithCi("ohm")) { unitPart = Part::Resistor; rest.remove_suffix(3); }
    else if (!rest.empty() && rest.back() == 'H') { unitPart = Part::Inductor; rest.remove_suffix(1); }
    else if (!rest.empty() && rest.back() == 'F') { unitPart = Part::Capacitor; rest.remove_suffix(1); }

    int exp = 0;
    std::vector<Part> parts;
    if (rest.size() > 1)
        return;
    const char prefix = rest.empty() ? '\0' : rest[0];
    switch (prefix) {
    case '\0':          exp = 0;   parts = {Part::Resistor}; break;
    case 'p':           exp = -12; parts = {Part::Capacitor}; break;
    case 'n':           exp = -9;  parts = {Part::Capacitor, Part::Inductor}; break;
    case 'u':           exp = -6;  parts = {Part::Capacitor, Part::Inductor}; break;
    case 'm':           exp = -3;  parts = {Part::Resistor, Part::Inductor, Part::Capacitor}; break;
    case 'k': case 'K': exp = 3;   parts = {Part::Resistor}; break;
    case 'M':           exp = 6;   parts = {Part::Resistor}; break;
    case 'G':           exp = 9;   parts = {Part::Resistor}; break;
    case 'T':           exp = 12;  parts = {Part::Resistor}; break;
    default:            return;
    }
    // A bare number with no point, prefix or unit is a code first; read as
    // plain ohms it only goes on the "also" line, after a code reading.
    if (!unitPart && prefix == '\0' && code.find('.') == std::string_view::npos) {
        if (!out.empty())
            out.add(reading(Part::Resistor, *num, "plain number", {}));
        return;
    }
    if (unitPart)
        parts = {*unitPart};
    for (const Part p : parts)
        out.add(reading(p, makeValue(num->mantissa, num->exp10 + exp), "value", {}));
}

} // namespace

std::optional<Colour> toleranceColour(int centiPct) noexcept
{
    for (const Colour c : allColours()) {
        if (info(c).toleranceCentiPct == centiPct)
            return c;
    }
    return std::nullopt;
}

std::string formatTolerance(const Tolerance &t, Unit u, FormatOptions opt)
{
    if (t.absolute)
        return std::string(opt.ascii ? "+/-" : "±") + formatValue(*t.absolute, u, opt);
    if (t.symmetric())
        return formatTolerance(t.plusCentiPct, opt);
    const auto pct = [](int c) {
        return c % 100 == 0 ? std::format("{}", c / 100) : std::format("{}.{:02}", c / 100, c % 100);
    };
    return std::format("+{}/{}{}%", pct(t.plusCentiPct), opt.ascii ? "-" : "−", pct(t.minusCentiPct));
}

std::optional<Tolerance> toleranceForLetter(char letter, Part part, Value value)
{
    const auto sym = [&](int centi) {
        return Tolerance{.letter = letter, .minusCentiPct = centi, .plusCentiPct = centi, .absolute = std::nullopt};
    };
    const auto asym = [&](int minus, int plus) {
        return Tolerance{.letter = letter, .minusCentiPct = minus, .plusCentiPct = plus, .absolute = std::nullopt};
    };
    const auto absPf = [&](int mantissa, int exp) {
        return Tolerance{.letter = letter, .minusCentiPct = 0, .plusCentiPct = 0,
                         .absolute = makeValue(mantissa, exp - 12)};
    };

    if (part == Part::Capacitor) {
        const bool small = value.mantissa > 0 && toDouble(value) < 10e-12;
        switch (letter) {
        case 'B': return small ? absPf(1, -1) : sym(10);
        case 'C': return small ? absPf(25, -2) : sym(25);
        case 'D': return small ? absPf(5, -1) : sym(50);
        case 'F': return small ? absPf(1, 0) : sym(100);
        case 'G': return small ? absPf(2, 0) : sym(200);
        case 'H': return sym(300);
        case 'J': return sym(500);
        case 'K': return sym(1000);
        case 'M': return sym(2000);
        case 'N': return sym(3000);
        case 'Q': return asym(1000, 3000);
        case 'S': return asym(2000, 5000);
        case 'T': return asym(1000, 5000);
        case 'Z': return asym(2000, 8000);
        default:  return std::nullopt;
        }
    }
    switch (letter) {
    case 'B': return sym(10);
    case 'C': return sym(25);
    case 'D': return sym(50);
    case 'F': return sym(100);
    case 'G': return sym(200);
    case 'H': return sym(300);
    case 'J': return sym(500);
    case 'K': return sym(1000);
    case 'L': return sym(1);
    case 'M': return sym(2000);
    case 'N': return sym(3000);
    case 'P': return sym(2);
    case 'W': return sym(5);
    default:  return std::nullopt;
    }
}

std::expected<std::vector<MarkingReading>, std::string>
decodeMarking(std::string_view text, std::optional<Part> part, FormatOptions opt)
{
    const std::string norm = normalise(text);
    if (norm.empty())
        return std::unexpected("nothing to decode");

    // Voltage tokens ("50V") anywhere; everything else joins into the code
    // ("4.7 kohm" → "4.7kohm", "2A 104K" → "2A104K").
    std::optional<Value> volts;
    std::string code;
    for (const std::string_view tok : splitSpaces(norm)) {
        if (const auto v = voltageValue(tok); v && !volts)
            volts = v;
        else
            code += tok;
    }
    if (code.empty())
        return std::unexpected("only a voltage; which marking goes with it?");

    // EIA voltage code prefix on a capacitor code: "2A104K".
    if (code.size() >= 5 && isDigit(code[0]) && std::isupper(static_cast<unsigned char>(code[1])) != 0 &&
        allDigits(std::string_view(code).substr(2, 3))) {
        if (const auto v = voltageCode(code.substr(0, 2)); v && code.size() <= 6) {
            volts = v;
            code.erase(0, 2);
        }
    }

    Collector out(part, volts);
    const std::string_view c = code;

    if (allDigits(c) && c.size() <= 4 && std::ranges::all_of(c, [](char ch) { return ch == '0'; })) {
        auto r = reading(Part::Resistor, Value{}, "zero-ohm code", "all zeros");
        r.zeroOhm = true;
        r.notes.emplace_back("zero-ohm link (a jumper in a resistor package)");
        out.add(std::move(r));
    } else if (c.size() == 3 && allDigits(c)) {
        threeDigit(c, '\0', out, opt);
    } else if (c.size() == 4 && allDigits(c.substr(0, 3)) && std::isupper(static_cast<unsigned char>(c[3])) != 0) {
        threeDigit(c.substr(0, 3), c[3], out, opt);
    } else if (c.size() == 4 && allDigits(c)) {
        fourDigit(c, out, opt);
    }
    // "47R" is far more often 47 Ω (letter code) than EIA-96 (3.01 Ω), so the
    // letter code goes first when the letter is R; otherwise EIA-96 does.
    const bool eia96Shape = c.size() == 3 && allDigits(c.substr(0, 2)) &&
                            std::isalpha(static_cast<unsigned char>(c[2])) != 0;
    const bool rFirst = eia96Shape && (c[2] == 'R' || c[2] == 'r');
    if (rFirst)
        rkm(c, out, opt);
    if (eia96Shape)
        eia96(c, out, opt);
    if (!rFirst)
        rkm(c, out, opt);
    typedValue(c, out);

    auto readings = out.take();
    if (readings.empty()) {
        if (part)
            return std::unexpected(std::format("'{}' isn't a {} marking I can read", text, partName(*part)));
        return std::unexpected(std::format("'{}' isn't a marking or value I can read", text));
    }
    return readings;
}

// --- value → other markings ----------------------------------------------------

namespace {

// v expressed as exactly `digits` significant digits: (mantissa, exp).
std::optional<std::pair<std::int64_t, int>> withDigits(Value v, int digits)
{
    const int have = significantDigits(v);
    if (v.mantissa <= 0 || have > digits)
        return std::nullopt;
    std::int64_t m = v.mantissa;
    int e = v.exp10;
    for (int i = have; i < digits; ++i) {
        m *= 10;
        --e;
    }
    return std::pair{m, e};
}

// The number with `letter` in place of the decimal point: 4.7 → "4K7".
std::string letterCode(Value v, int letterExp, char letter)
{
    const Value scaled{v.mantissa, v.exp10 - letterExp};
    std::string digits = std::to_string(scaled.mantissa);
    const int n = static_cast<int>(digits.size());
    const int intDigits = n + scaled.exp10;
    if (scaled.exp10 >= 0)
        return digits + std::string(static_cast<std::size_t>(scaled.exp10), '0') + letter;
    if (intDigits > 0)
        return digits.insert(static_cast<std::size_t>(intDigits), 1, letter);
    return std::string(1, letter) + std::string(static_cast<std::size_t>(-intDigits), '0') + digits;
}

} // namespace

std::vector<std::string> markingsFor(Value v, Part part)
{
    std::vector<std::string> out;
    if (v.mantissa <= 0)
        return out;
    const int lead = significantDigits(v) - 1 + v.exp10; // exponent of the first digit

    if (part == Part::Resistor) {
        static constexpr std::array<std::pair<int, char>, 5> kLetters{{{0, 'R'}, {3, 'K'}, {6, 'M'}, {9, 'G'}, {12, 'T'}}};
        const int group = std::clamp(lead < 0 ? 0 : (lead / 3) * 3, 0, 12);
        const auto letter = std::ranges::find(kLetters, group, &std::pair<int, char>::first)->second;
        out.push_back(letterCode(v, group, letter));
        if (const auto d2 = withDigits(v, 2); d2 && d2->second >= 0 && d2->second <= 9)
            out.push_back(std::format("{}{}", d2->first, d2->second));
        if (const auto d3 = withDigits(v, 3); d3 && d3->second >= 0 && d3->second <= 9)
            out.push_back(std::format("{}{}", d3->first, d3->second));
        if (const auto d3 = withDigits(v, 3); d3 && d3->second >= -3 && d3->second <= 5) {
            const auto e96 = seriesValues(ESeries::E96);
            const int letterIndex = d3->second + 3; // exponents -3 … 5
            if (const auto it = std::ranges::find(e96, static_cast<int>(d3->first)); it != e96.end())
                out.push_back(std::format("{:02}{}", (it - e96.begin()) + 1,
                                          kEia96Letters.at(static_cast<std::size_t>(letterIndex))));
        }
    } else if (part == Part::Capacitor) {
        const Value pf{v.mantissa, v.exp10 + 12};
        static constexpr std::array<std::pair<int, char>, 4> kLetters{{{-12, 'p'}, {-9, 'n'}, {-6, 'u'}, {-3, 'm'}}};
        const int group = std::clamp(lead < -12 ? -12 : ((lead + 12) / 3) * 3 - 12, -12, -3);
        out.push_back(letterCode(v, group, std::ranges::find(kLetters, group, &std::pair<int, char>::first)->second));
        if (const auto d2 = withDigits(pf, 2)) {
            const int e = d2->second;
            if (e >= 0 && e <= 6)
                out.push_back(std::format("{}{}", d2->first, e));
            else if (e == -1 || e == -2)
                out.push_back(std::format("{}{}", d2->first, e == -1 ? 9 : 8));
        }
    } else if (part == Part::Inductor) {
        const Value uh{v.mantissa, v.exp10 + 6};
        if (toDouble(uh) < 100.0)
            out.push_back(letterCode(uh, 0, 'R'));
        if (const auto d2 = withDigits(uh, 2); d2 && d2->second >= 0 && d2->second <= 6)
            out.push_back(std::format("{}{}", d2->first, d2->second));
    }
    // "47R" for 47 Ω is the same as a plain letter code; drop exact duplicates.
    std::vector<std::string> unique;
    for (auto &s : out) {
        if (std::ranges::find(unique, s) == unique.end())
            unique.push_back(std::move(s));
    }
    return unique;
}

bool isSameMarking(std::string_view typed, std::string_view marking)
{
    std::string t;
    for (const char c : typed) {
        if (c != ' ')
            t += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    std::string m;
    for (const char c : marking)
        m += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (t == m)
        return true;
    return t.size() == m.size() + 1 && t.starts_with(m) && std::isalpha(static_cast<unsigned char>(t.back())) != 0;
}

std::optional<std::vector<Colour>>
bandsFor(Value v, Part part, int bandCount, std::optional<Colour> tolerance)
{
    if (part == Part::Capacitor || v.mantissa <= 0)
        return std::nullopt;
    const BandScheme scheme = part == Part::Inductor ? BandScheme::EiaInductor : BandScheme::Iec60062;
    const Value base = part == Part::Inductor ? Value{v.mantissa, v.exp10 + 6} : v; // µH

    const auto build = [&](int digits) -> std::optional<std::vector<Colour>> {
        const auto d = withDigits(base, digits);
        if (!d)
            return std::nullopt;
        std::optional<Colour> mult;
        for (const Colour c : allColours()) {
            if (multiplierExp(c, scheme) == d->second)
                mult = c;
        }
        if (!mult)
            return std::nullopt;
        std::vector<Colour> out;
        const std::string ds = std::to_string(d->first);
        for (const char ch : ds) {
            if (const auto c = colourForDigit(digitValue(ch)))
                out.push_back(*c);
        }
        out.push_back(*mult);
        if (tolerance)
            out.push_back(*tolerance);
        return out;
    };
    if (bandCount <= 4) {
        if (auto b = build(2))
            return b;
        if (part == Part::Inductor)
            return std::nullopt;
    }
    if (part == Part::Inductor)
        return std::nullopt;
    return build(3);
}

} // namespace ncc
