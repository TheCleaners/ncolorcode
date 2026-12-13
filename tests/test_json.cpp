// SPDX-License-Identifier: MIT
//
// --json output (docs/ux.md §4): the writer, and whole documents as golden
// files, so any schema change shows up as a diff. Regenerate with
//   NCOLORCODE_UPDATE_GOLDEN=1 ctest --preset debug -R json

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

#include "cli/Cli.h"
#include "cli/Json.h"

using namespace ncc;

namespace {

cli::Output runJson(std::initializer_list<std::string_view> args)
{
    std::vector<std::string_view> v{"--json"};
    v.insert(v.end(), args);
    cli::Environment env;
    env.prog = "nco";
    env.levelFor = [](term::ColorMode) { return term::Level::Plain; };
    return cli::run(v, env);
}

void checkGolden(const std::string &name, const std::string &actual)
{
    const std::filesystem::path path = std::filesystem::path(NCOLORCODE_GOLDEN_DIR) / (name + ".json");
    const char *update = std::getenv("NCOLORCODE_UPDATE_GOLDEN"); // NOLINT(concurrency-mt-unsafe)
    if (update != nullptr && std::string_view(update) == "1") {
        std::ofstream(path) << actual;
        SUCCEED("updated " << path);
        return;
    }
    REQUIRE(std::filesystem::exists(path));
    const std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    INFO("golden " << path << " differs; if the change is intended, rerun with NCOLORCODE_UPDATE_GOLDEN=1");
    CHECK(actual == ss.str());
}

} // namespace

TEST_CASE("json: exact decimal numbers", "[json]")
{
    CHECK(cli::jsonNumber(makeValue(0, 0)) == "0");
    CHECK(cli::jsonNumber(makeValue(47, 2)) == "4700");
    CHECK(cli::jsonNumber(makeValue(47, -2)) == "0.47");
    CHECK(cli::jsonNumber(makeValue(47, -1)) == "4.7");
    CHECK(cli::jsonNumber(makeValue(1, -12)) == "0.000000000001");
    CHECK(cli::jsonNumber(makeValue(-15, -1)) == "-1.5");
    CHECK(cli::jsonNumber(makeValue(1, 20)) == "1e20");
}

TEST_CASE("json: string escapes", "[json]")
{
    CHECK(cli::jsonString("4.7 kΩ") == "\"4.7 kΩ\"");
    CHECK(cli::jsonString("a\"b\\c") == R"("a\"b\\c")");
    CHECK(cli::jsonString("x\ny\t\x01") == R"("x\ny\t\u0001")");
}

TEST_CASE("json: writer layout", "[json]")
{
    cli::JsonWriter j;
    j.beginObject();
    j.field("a", "x");
    j.key("b").beginArray().integer(1).integer(2).endArray();
    j.key("c").beginArray().endArray();
    j.key("d").beginObject().endObject();
    j.key("e").null();
    j.endObject();
    CHECK(j.str() == "{\n"
                     "  \"a\": \"x\",\n"
                     "  \"b\": [\n"
                     "    1,\n"
                     "    2\n"
                     "  ],\n"
                     "  \"c\": [],\n"
                     "  \"d\": {},\n"
                     "  \"e\": null\n"
                     "}\n");
}

TEST_CASE("json: bands document", "[json]")
{
    const auto o = runJson({"yellow", "violet", "red", "gold"});
    CHECK(o.exitCode == 0);
    CHECK(o.err.empty());
    checkGolden("json_bands_4k7", o.out);
}

TEST_CASE("json: invalid bands still give a document, exit 1", "[json]")
{
    const auto o = runJson({"-t", "r", "black", "black", "black", "brown"});
    CHECK(o.exitCode == 1);
    CHECK(o.err.empty());
    checkGolden("json_bands_invalid", o.out);
}

TEST_CASE("json: marking document", "[json]")
{
    const auto o = runJson({"2A104K"});
    CHECK(o.exitCode == 0);
    checkGolden("json_marking_2a104k", o.out);
}

TEST_CASE("json: asymmetric and absolute tolerances", "[json]")
{
    const auto z = runJson({"104Z"});
    CHECK(z.exitCode == 0);
    checkGolden("json_marking_104z", z.out);
    const auto c = runJson({"1p5C"}); // ±0.25 pF below 10 pF
    CHECK(c.exitCode == 0);
    checkGolden("json_marking_1p5c", c.out);
}

TEST_CASE("json: unreadable marking, exit 2 as for text", "[json]")
{
    const auto o = runJson({"hello"});
    CHECK(o.exitCode == 2);
    CHECK(o.err.empty());
    checkGolden("json_marking_invalid", o.out);
}

TEST_CASE("json: usage errors go to stderr", "[json]")
{
    const auto none = runJson({});
    CHECK(none.exitCode == 2);
    CHECK(none.out.empty());
    CHECK(none.err.find("--json needs") != std::string::npos);
    const auto both = runJson({"-i", "472"});
    CHECK(both.exitCode == 2);
    CHECK(both.err.find("don't go together") != std::string::npos);
    CHECK_FALSE(both.tui);
}
