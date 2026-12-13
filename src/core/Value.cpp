// SPDX-License-Identifier: MIT
#include "core/Value.h"

#include <algorithm>
#include <charconv>
#include <array>
#include <cmath>
#include <format>
#include <string_view>

namespace ncc {

namespace {

struct Prefix {
    int              exp;
    std::string_view utf8;
    std::string_view ascii;
};

constexpr std::array<Prefix, 9> kPrefixes{{
    {-12, "p", "p"}, {-9, "n", "n"}, {-6, "µ", "u"}, {-3, "m", "m"},
    {0, "", ""}, {3, "k", "k"}, {6, "M", "M"}, {9, "G", "G"}, {12, "T", "T"},
}};

int floorDiv(int a, int b) noexcept
{
    const int q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

} // namespace

Value makeValue(std::int64_t mantissa, int exp10) noexcept
{
    if (mantissa == 0)
        return {};
    while (mantissa % 10 == 0) {
        mantissa /= 10;
        ++exp10;
    }
    return {mantissa, exp10};
}

double toDouble(Value v) noexcept
{
    return static_cast<double>(v.mantissa) * std::pow(10.0, v.exp10);
}

Value fromDouble(double x, int sigDigits)
{
    if (x == 0.0 || !std::isfinite(x))
        return {};
    sigDigits = std::clamp(sigDigits, 1, 15);
    // "%.{n}e" gives d.ddd…e±XX: an exact decimal rounding of x.
    const std::string s = std::format("{:.{}e}", std::abs(x), sigDigits - 1);
    const auto ePos = s.find('e');
    std::int64_t mant = 0;
    for (const char c : std::string_view(s).substr(0, ePos)) {
        if (c >= '0' && c <= '9')
            mant = mant * 10 + (c - '0');
    }
    // std::format's exponent is always "+NN"/"-NN"; from_chars doesn't take '+'.
    std::string_view expText = std::string_view(s).substr(ePos + 1);
    if (expText.starts_with('+'))
        expText.remove_prefix(1);
    int exp = 0;
    std::from_chars(expText.data(), expText.data() + expText.size(), exp);
    exp -= sigDigits - 1;
    return makeValue(x < 0 ? -mant : mant, exp);
}

std::pair<Value, Value> toleranceRange(Value v, int centiPct) noexcept
{
    return {makeValue(v.mantissa * (10000 - centiPct), v.exp10 - 4),
            makeValue(v.mantissa * (10000 + centiPct), v.exp10 - 4)};
}

int significantDigits(Value v) noexcept
{
    int n = 0;
    for (std::int64_t m = v.mantissa; m != 0; m /= 10)
        ++n;
    return n;
}

std::string_view unitSymbol(Unit u, FormatOptions opt) noexcept
{
    switch (u) {
    case Unit::Ohm:   return opt.ascii ? "ohm" : "Ω";
    case Unit::Henry: return "H";
    case Unit::Farad: return "F";
    case Unit::Volt:  return "V";
    }
    return {};
}

std::string formatValue(Value v, Unit u, FormatOptions opt)
{
    const std::string unit(unitSymbol(u, opt));
    if (v.mantissa == 0)
        return "0 " + unit;

    const std::string digits = std::to_string(std::abs(v.mantissa));
    const int n = static_cast<int>(digits.size());
    const int leadExp = n - 1 + v.exp10;            // exponent of first digit
    const int pExp = std::clamp(floorDiv(leadExp, 3) * 3, -12, 12);
    const auto *prefix = std::ranges::find(kPrefixes, pExp, &Prefix::exp);

    const int shift = v.exp10 - pExp;               // value / 10^pExp = digits × 10^shift
    std::string num;
    if (shift >= 0) {
        num = digits + std::string(static_cast<std::size_t>(shift), '0');
    } else if (n + shift > 0) {
        const int intDigits = n + shift;
        const auto ip = static_cast<std::size_t>(intDigits);
        num = digits.substr(0, ip) + "." + digits.substr(ip);
    } else {
        const int zeros = -(n + shift);
        num = "0." + std::string(static_cast<std::size_t>(zeros), '0') + digits;
    }
    if (v.mantissa < 0)
        num.insert(0, "-");
    return num + " " + std::string(opt.ascii ? prefix->ascii : prefix->utf8) + unit;
}

std::string formatTolerance(int centiPct, FormatOptions opt)
{
    const std::string_view pm = opt.ascii ? "+/-" : "±";
    const int whole = centiPct / 100;
    const int frac = centiPct % 100;
    if (frac == 0)
        return std::format("{}{}%", pm, whole);
    if (frac % 10 == 0)
        return std::format("{}{}.{}%", pm, whole, frac / 10);
    return std::format("{}{}.{:02}%", pm, whole, frac);
}

} // namespace ncc
