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

[`docs/manual.md`](docs/manual.md) is the user manual: its example outputs
are real `nco` output, so rerun and update them in the same commit when the
output changes. Screenshots are not committed: they are assets of the
`screenshots` pre-release on GitHub (`gh release upload screenshots FILE
--clobber`), linked from the README and the manual.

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
src/term/    Colour (levels, SGR), Keys (byte → key decoder), Grid (cell grid,
             diff → escape sequences, snapshots): all pure.
             Terminal: raw mode, alt screen, poll, signals — the only tty code
src/ui/      State (State + Key → State), Results (what the card says),
             View (State → Grid, layout tiers, themes), App (event loop)
src/cli/     Cli.cpp: args → {stdout, stderr, exit code, or "open the TUI"}, pure;
             Json.cpp: the small JSON writer behind --json
             main.cpp: the only place that touches the process (env, tty, locale, stdio)
tests/       Catch2 tests, one file per module; CLI tested through cli::run;
             TUI through update() and golden grids (tests/golden/); test_tty runs
             the binary in a pty
```

Keep I/O at the edges: anything that can be a pure function (decoding,
formatting, styling, the CLI itself) is one, and is tested directly. Catch2
test names must not start with `-` (CTest passes the name to the binary as an
argument).

Version bumps: `project(VERSION)` in CMakeLists.txt, the `.TH` line of
docs/ncolorcode.1 and a new debian/changelog entry (`dch -v X.Y.Z-1`), all
in one commit; tests/test_manpage.cpp fails if they disagree. New options go
in --help and the man page together (the same test checks).

BSDs: NetBSD and FreeBSD are supported but deliberately not in CI (the
user's choice). Keep the code portable POSIX (no Linux-only headers or
calls without a fallback), and before a release build and run the tests on
the `nbsd11-ci` and `fbsd15-ci` VMs (README, "NetBSD and FreeBSD"), then
update the "Last checked" line there.

Golden snapshots: after an intended change to the TUI's look or to the
`--json` documents, regenerate with
`NCOLORCODE_UPDATE_GOLDEN=1 ./build/debug/tests/ncolorcode_tests '[golden],[json]'`
and review the `tests/golden/` diff in the same commit. A breaking change to
the JSON schema bumps `ncolorcode/1`.
