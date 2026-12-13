# AGENTS.md: ncolorcode contributor guide

For humans and LLM agents working on this repo. When you change a build rule,
a layering rule or a convention, update this file in the same commit.

## What this is

`ncolorcode` (alias `nco`) is a Linux terminal app that decodes component
markings: resistor and inductor colour bands, capacitor codes and SMD codes.
It has an interactive TUI and a one-shot CLI. See the README for the scope.

**The UX is designed before the code is written.** [`docs/ux.md`](docs/ux.md)
is the spec. Don't add decoder or UI features ahead of it, and update it in
the same commit when the behaviour changes.

## Ground rules

- **C++23, no Qt, no ncurses, no heavy dependencies.** Only the standard
  library and the terminal: the app has its own small ANSI renderer
  (cell grid → diff → escape sequences) so it can use true colour. Catch2 v3
  is for tests only.
- **Layering:** `src/core/` holds the pure logic (colour tables, decoders,
  E-series, value formatting). It does no terminal I/O and must be
  unit-testable with plain values. The UI depends on core, never the reverse.
- **Licence:** MIT. Start new source files with `// SPDX-License-Identifier: MIT`.
  The UI layer is adapted from the author's qiftop/nqiftop (GPL-2.0+), which
  the sole copyright holder has relicensed under MIT for this project.
- Namespace `ncc`. Use `#pragma once`.

## Build and check

```sh
cmake --workflow --preset check   # configure + build + test under ASan/UBSan
cmake --preset tidy && cmake --build --preset tidy   # clang-tidy gate
```

Before every commit, the `asan` tests and the `tidy` build must both pass with
zero diagnostics. CI runs `debug`, `release`, `asan`, `asan-gcc` and `tidy` in
a `debian:testing` container. Warnings are errors in every preset except
`release`.

## Layout

```
src/core/    pure logic: colour table, exact values, E-series, decoders  (lib ncolorcode_core)
src/term/    colour-level detection, SGR generation; pure, no I/O     (lib ncolorcode_app)
src/ui/      palette (band/body RGB); later the TUI state, view, renderer
src/cli/     Cli.cpp: args → {stdout, stderr, exit code}, pure        (lib ncolorcode_app)
             main.cpp: the only place that touches the process (env, tty, locale, stdio)
tests/       Catch2 tests, one file per module; CLI tested through cli::run
```

Keep I/O at the edges: anything that can be a pure function (decoding,
formatting, styling, the CLI itself) is one, and is tested directly. Catch2
test names must not start with `-` (CTest passes the name to the binary as an
argument).
