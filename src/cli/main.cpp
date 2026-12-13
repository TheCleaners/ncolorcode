// SPDX-License-Identifier: MIT
//
// ncolorcode (alias: nco) entry point. Placeholder until the UX is designed:
// only --help and --version are wired up.

#include <cstdio>
#include <exception>
#include <filesystem>
#include <print>
#include <span>
#include <string>
#include <string_view>

#include "core/Version.h"

namespace {

void printUsage(std::string_view prog)
{
    std::println("Usage: {} [--help] [--version]", prog);
    std::print("\n");
    std::println("Decode electronic component colour bands and markings.");
    std::println("(Early development: no decoders yet.)");
}

int run(std::span<char *> args)
{
    const std::string prog = args.empty()
        ? std::string("ncolorcode")
        : std::filesystem::path(args[0]).filename().string();

    for (const std::string_view arg : args.subspan(1)) {
        if (arg == "-h" || arg == "--help") {
            printUsage(prog);
            return 0;
        }
        if (arg == "-V" || arg == "--version") {
            std::println("ncolorcode {}", ncc::version());
            return 0;
        }
        std::println(stderr, "{}: unknown argument '{}' (try --help)", prog, arg);
        return 2;
    }

    printUsage(prog);
    return 0;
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
