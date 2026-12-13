// SPDX-License-Identifier: MIT
//
// The man page (docs/ncolorcode.1) and debian/changelog are kept by hand;
// this keeps them from drifting: every option --help lists must be in the
// man page, and both must carry the program's version.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#include "cli/Cli.h"
#include "core/Version.h"

using namespace ncc;

namespace {

std::string readFile(const char *path)
{
    const std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// "\-\-json" in roff is "--json" on screen.
std::string unescape(std::string s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '-') {
            out += '-';
            ++i;
        } else {
            out += s[i];
        }
    }
    return out;
}

} // namespace

TEST_CASE("man page documents every option in --help", "[manpage]")
{
    const std::string page = unescape(readFile(NCOLORCODE_MANPAGE));
    REQUIRE_FALSE(page.empty());

    const std::vector<std::string_view> args{"--help"};
    cli::Environment env;
    env.prog = "ncolorcode";
    env.levelFor = [](term::ColorMode) { return term::Level::Plain; };
    const cli::Output help = cli::run(args, env);

    std::set<std::string> options;
    const std::regex opt(R"((?:^|\s)(--?[A-Za-z][A-Za-z-]*))");
    std::istringstream lines(help.out);
    std::string line;
    bool inOptions = false;
    while (std::getline(lines, line)) {
        if (line.starts_with("Options:")) {
            inOptions = true;
            continue;
        }
        if (inOptions && line.empty())
            break;
        if (!inOptions)
            continue;
        for (std::sregex_iterator it(line.begin(), line.end(), opt), end; it != end; ++it)
            options.insert((*it)[1].str());
    }
    REQUIRE(options.size() >= 10);
    for (const std::string &o : options) {
        INFO("option " << o << " is in --help but not in docs/ncolorcode.1");
        CHECK(page.contains(o));
    }
}

TEST_CASE("man page version matches the program", "[manpage]")
{
    CHECK(readFile(NCOLORCODE_MANPAGE).contains(std::string("\"ncolorcode ") + std::string(version()) + "\""));
}

TEST_CASE("debian/changelog's latest version matches the program", "[manpage]")
{
    // "ncolorcode (0.1.0-1) unstable; ..."
    CHECK(readFile(NCOLORCODE_DEBIAN_CHANGELOG).starts_with(std::string("ncolorcode (") + std::string(version()) + "-"));
}
