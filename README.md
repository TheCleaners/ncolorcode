# ncolorcode

[![CI](https://github.com/TheCleaners/ncolorcode/actions/workflows/ci.yml/badge.svg)](https://github.com/TheCleaners/ncolorcode/actions/workflows/ci.yml)
![C++23](https://img.shields.io/badge/C%2B%2B-23-blue)
![License: MIT](https://img.shields.io/badge/license-MIT-green)

A terminal app (TUI and one-shot CLI) for decoding electronic component
markings: resistor and inductor colour bands (IEC 60062, EIA and
MIL-PRF-15305), printed resistor/capacitor/inductor codes, and typed values. It is meant
to look good in a modern terminal (true colour / 256 colour, with a fallback
for basic terminals) and to be quick to use from the keyboard.

Installs as `ncolorcode`, with the short alias `nco`.

**Platforms:** Linux, NetBSD and FreeBSD, on any terminal that speaks ANSI
escape codes. Linux is built and tested in CI on every push (GCC and Clang,
plus a Debian package). NetBSD 11.1 and FreeBSD 15.1 are supported and tested
by hand before releases, not in CI; see [building on the BSDs](#netbsd-and-freebsd).

> **Status: early development.** The command line decodes colour bands
> (resistors and inductors), printed markings and values, and `nco` on its own
> opens the interactive TUI (keyboard and mouse).
> See the [user manual](docs/manual.md) for a guided tour, and
> [`docs/ux.md`](docs/ux.md) for the design.

![nco's Bands screen: yellow violet red gold reads 4.7 kΩ ±5%, with the bands drawn in colour](https://github.com/TheCleaners/ncolorcode/releases/download/screenshots/1-bands.png)

```console
$ nco yellow violet red gold
  ━━  YE   VT   RD     GD  ━━  4.7 kΩ ±5%  (4.465 kΩ … 4.935 kΩ)  E24 ✓
                               reversed: not valid (gold can't be a digit band)
                               as an inductor: 4.7 mH

$ nco 104J
  100 nF ±5%  3-digit capacitor code: 10 × 10⁴ pF  E24 ✓
  same value: 100n, 104
```

In a colour terminal the bands are drawn in their real colours (true colour,
256 or 16 colours, or attributes only with `NO_COLOR`).

## Planned scope

**v1**
- Resistor colour bands: 3, 4, 5 and 6 bands (tolerance, temperature coefficient,
  min/max range).
- Inductor colour bands: the EIA code and MIL-PRF-15305 (wide silver band).
- Printed and SMD markings: 3/4-digit and EIA-96 resistor codes, `4K7`-style
  codes, ceramic and film capacitor codes with tolerance and voltage letters,
  and SMD inductor codes.
- Reverse lookup (value to bands), snapping to the E6 to E192 series.
- Detection of the reading direction when it's ambiguous.
- A one-shot CLI (`nco brown black red gold`) with `--json` output, as well as
  the interactive TUI.

**Later**
- Capacitor colour codes (mostly on older parts; published charts disagree,
  so they wait for primary sources; see docs/ux.md §9).
- Colour-code reference tables: ribbon cable, Ethernet T568A/B, mains wiring by
  region, thermocouples, blade fuses, fibre.
- Calculators: series/parallel combinations for a target value, voltage dividers.
- Reading the bands from a photo, as an optional extra that is off unless the
  pieces are installed. The idea: a local vision model (served by
  llama-server, ollama or a small helper on `PATH`, never linked into `nco`)
  only *reads the colours*, constrained to a JSON schema. `nco` does the
  decoding and pre-fills the Bands screen to be confirmed, so a misread
  colour is easy to see and fix. First step: an evaluation set of 100–200
  labelled photos and a classical computer-vision baseline, to find out
  whether a model is worth it at all.

## Building

Requires CMake 3.25+ and a C++23 compiler (GCC 14+ or Clang 18+ with
libstdc++ 14+). Tests need [Catch2 v3](https://github.com/catchorg/Catch2)
(Debian/Ubuntu: `apt install catch2`); without it the tests are skipped.

Plain CMake works with any generator:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
ctest --test-dir build
```

The presets below (what CI and contributors use) pick
[Ninja](https://ninja-build.org/), so install it if you use them:

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

| Preset     | What it is |
|------------|------------|
| `debug`    | Debug build, warnings are errors |
| `release`  | Optimised build |
| `asan`     | Debug + AddressSanitizer + UBSan (Clang) |
| `asan-gcc` | Debug + AddressSanitizer + UBSan (GCC) |
| `tidy`     | Debug build with clang-tidy run on every file (Clang) |

`cmake --workflow --preset check` configures, builds and tests under ASan + UBSan in one step.

Build output goes to `build/<preset>/`. Install with
`cmake --install build/release --prefix /usr/local`. Pass
`-DNCOLORCODE_INSTALL_ALIAS=OFF` to skip installing the `nco` symlink.

### NetBSD and FreeBSD

Supported, and tested by hand (not in CI) on NetBSD 11.1 and FreeBSD 15.1
(amd64): the full test suite passes on both, including the pseudo-terminal
test of the interactive app. Last checked 2026-12-13 at commit 4d9dbfb.

- **FreeBSD:** the base Clang (19) works as is:
  `pkg install cmake ninja catch2`, then the plain CMake commands above.
- **NetBSD:** the base GCC (12) is too old for C++23's `<print>`. Use GCC 14
  or newer from pkgsrc, pointing the binary at its own `libstdc++`:

  ```sh
  pkgin install gcc15 cmake ninja-build catch2
  cmake -B build -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_COMPILER=/usr/pkg/gcc15/bin/g++ \
        -DCMAKE_EXE_LINKER_FLAGS=-Wl,-R/usr/pkg/gcc15/lib
  cmake --build build && ctest --test-dir build
  ```

  pkgsrc's Clang also works with `libc++`, but then build without the
  tests (`-DNCOLORCODE_BUILD_TESTS=OFF`), since pkgsrc's Catch2 is built
  against GCC's `libstdc++`:
  `-DCMAKE_CXX_FLAGS="-stdlib=libc++ -I/usr/pkg/include/c++/v1"
  -DCMAKE_EXE_LINKER_FLAGS="-stdlib=libc++ -L/usr/pkg/lib -Wl,-R/usr/pkg/lib"`.

### Debian package

`debian/` builds a `.deb` (with the man page and the `nco` alias). CI builds
it on every push and keeps it as a download on the run's page.

```sh
sudo apt install build-essential devscripts equivs
sudo mk-build-deps --install --remove debian/control   # build dependencies
dpkg-buildpackage -us -uc -b                           # → ../ncolorcode_*.deb
sudo apt install ../ncolorcode_0.1.0-1_amd64.deb
```

There's no `nco.1` man page link, because Debian's netCDF `nco` package owns
that file; `man nco` still finds this page through its NAME line, unless
that package is installed.

## License

[MIT](LICENSE).
