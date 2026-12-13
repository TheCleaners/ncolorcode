// SPDX-License-Identifier: MIT
#include "cli/Json.h"

#include <format>

namespace ncc::cli {

std::string jsonNumber(Value v)
{
    if (v.mantissa == 0)
        return "0";
    const bool neg = v.mantissa < 0;
    std::string digits = std::to_string(neg ? -v.mantissa : v.mantissa);
    const std::string out = neg ? "-" : "";
    // Very large or small exponents: scientific notation keeps it short.
    if (v.exp10 > 15 || v.exp10 < -24)
        return out + std::format("{}e{}", digits, v.exp10);
    if (v.exp10 >= 0)
        return out + digits + std::string(static_cast<std::size_t>(v.exp10), '0');
    const auto frac = static_cast<std::size_t>(-v.exp10);
    if (digits.size() <= frac)
        return out + "0." + std::string(frac - digits.size(), '0') + digits;
    digits.insert(digits.size() - frac, 1, '.');
    return out + digits;
}

std::string jsonString(std::string_view s)
{
    std::string out = "\"";
    for (const char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20U)
                out += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
            else
                out += c;
        }
    }
    out += '"';
    return out;
}

void JsonWriter::beforeValue()
{
    if (m_afterKey) {
        m_afterKey = false;
        return;
    }
    if (!m_hasItems.empty()) {
        if (m_hasItems.back())
            m_out += ',';
        m_hasItems.back() = true;
        m_out += '\n';
        m_out += std::string(m_hasItems.size() * 2, ' ');
    }
}

void JsonWriter::open(char c)
{
    beforeValue();
    m_out += c;
    m_hasItems.push_back(false);
}

void JsonWriter::close(char c)
{
    const bool had = !m_hasItems.empty() && m_hasItems.back();
    if (!m_hasItems.empty())
        m_hasItems.pop_back();
    if (had) {
        m_out += '\n';
        m_out += std::string(m_hasItems.size() * 2, ' ');
    }
    m_out += c;
}

JsonWriter &JsonWriter::beginObject() { open('{'); return *this; }
JsonWriter &JsonWriter::endObject() { close('}'); return *this; }
JsonWriter &JsonWriter::beginArray() { open('['); return *this; }
JsonWriter &JsonWriter::endArray() { close(']'); return *this; }

JsonWriter &JsonWriter::key(std::string_view k)
{
    beforeValue();
    m_out += jsonString(k) + ": ";
    m_afterKey = true;
    return *this;
}

JsonWriter &JsonWriter::string(std::string_view s)
{
    beforeValue();
    m_out += jsonString(s);
    return *this;
}

JsonWriter &JsonWriter::number(Value v)
{
    beforeValue();
    m_out += jsonNumber(v);
    return *this;
}

JsonWriter &JsonWriter::integer(long long n)
{
    beforeValue();
    m_out += std::to_string(n);
    return *this;
}

JsonWriter &JsonWriter::boolean(bool b)
{
    beforeValue();
    m_out += b ? "true" : "false";
    return *this;
}

JsonWriter &JsonWriter::null()
{
    beforeValue();
    m_out += "null";
    return *this;
}

} // namespace ncc::cli
