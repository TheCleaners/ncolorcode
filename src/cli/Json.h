// SPDX-License-Identifier: MIT
#pragma once

// A minimal JSON writer for --json output: pretty-printed with two-space
// indents, UTF-8 passed through, control characters escaped. Numbers are
// written from exact decimal Values, never through floating point.

#include <string>
#include <string_view>
#include <vector>

#include "core/Value.h"

namespace ncc::cli {

// An exact decimal as a JSON number: 4700, 0.47, 0.000000000001.
[[nodiscard]] std::string jsonNumber(Value v);

// A JSON string literal, quotes included.
[[nodiscard]] std::string jsonString(std::string_view s);

class JsonWriter {
public:
    JsonWriter &beginObject();
    JsonWriter &endObject();
    JsonWriter &beginArray();
    JsonWriter &endArray();
    JsonWriter &key(std::string_view k);

    JsonWriter &string(std::string_view s);
    JsonWriter &number(Value v);
    JsonWriter &integer(long long n);
    JsonWriter &boolean(bool b);
    JsonWriter &null();

    // key + value shorthands
    JsonWriter &field(std::string_view k, std::string_view s) { return key(k).string(s); }
    JsonWriter &field(std::string_view k, const char *s) { return key(k).string(s); }
    JsonWriter &field(std::string_view k, bool b) { return key(k).boolean(b); }

    // The document, with a trailing newline.
    [[nodiscard]] std::string str() const { return m_out + "\n"; }

private:
    void beforeValue();
    void open(char c);
    void close(char c);

    std::string       m_out;
    std::vector<bool> m_hasItems; // per open container
    bool              m_afterKey = false;
};

} // namespace ncc::cli
