// SPDX-License-Identifier: MIT
//
// ncolorcode (alias: nco) entry point: gathers what the CLI needs from the
// process environment (locale, tty, colour level) and runs it.

#include <clocale>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <langinfo.h>
#include <unistd.h>

#include "cli/Cli.h"
#include "term/Colour.h"

namespace {

bool utf8Locale()
{
    std::setlocale(LC_CTYPE, ""); // NOLINT(concurrency-mt-unsafe): single-threaded startup
    const char *cs = nl_langinfo(CODESET); // NOLINT(concurrency-mt-unsafe)
    return cs != nullptr && std::string_view(cs) == "UTF-8";
}

void write(std::FILE *f, const std::string &s)
{
    std::fwrite(s.data(), 1, s.size(), f);
}

int run(std::span<char *> argv)
{
    const std::string prog = argv.empty()
        ? std::string("ncolorcode")
        : std::filesystem::path(argv[0]).filename().string();
    const std::vector<std::string_view> args(argv.begin() + (argv.empty() ? 0 : 1), argv.end());

    const ncc::term::EnvLookup env = ncc::term::processEnv();
    const bool tty = ::isatty(STDOUT_FILENO) == 1;
    const bool ascii = !utf8Locale();
    const ncc::cli::Environment cliEnv{
        .prog = prog,
        .ascii = ascii,
        .interactive = tty && ::isatty(STDIN_FILENO) == 1,
        .levelFor = [&](ncc::term::ColorMode mode) { return ncc::term::detectLevel(mode, tty, env); },
    };

    const ncc::cli::Output o = ncc::cli::run(args, cliEnv);
    if (o.tui) {
        const ncc::ui::AppEnv appEnv{
            .level = ncc::term::detectLevel(o.color, tty, env),
            .ascii = ascii,
            .config = ncc::ui::configPath(env),
        };
        return ncc::ui::run(*o.tui, appEnv);
    }
    write(stdout, o.out);
    write(stderr, o.err);
    return o.exitCode;
}

} // namespace

int main(int argc, char *argv[])
{
    // Last-resort handler: report through no-throw C stdio, never let an
    // exception escape main (std::terminate would skip terminal restore).
    try {
        return run(std::span(argv, static_cast<std::size_t>(argc)));
    } catch (const std::exception &e) {
        std::fputs("ncolorcode: fatal: ", stderr);
        std::fputs(e.what(), stderr);
        std::fputc('\n', stderr);
    } catch (...) {
        std::fputs("ncolorcode: fatal: unknown exception\n", stderr);
    }
    return 1;
}
