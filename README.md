# ncolorcode

[![CI](https://github.com/TheCleaners/ncolorcode/actions/workflows/ci.yml/badge.svg)](https://github.com/TheCleaners/ncolorcode/actions/workflows/ci.yml)
![C++23](https://img.shields.io/badge/C%2B%2B-23-blue)
![License: MIT](https://img.shields.io/badge/license-MIT-green)

A terminal app (TUI and one-shot CLI) for decoding electronic component
markings: resistor and inductor colour bands, and related codes. It is meant
to look good in a modern terminal (true colour / 256 colour, with a fallback
for basic terminals) and to be quick to use from the keyboard.

Installs as `ncolorcode`, with the short alias `nco`.

> **Status: early development.** Colour-band decoding works from the command
> line (resistors and inductors). Printed markings, value lookup and the
> interactive TUI are next; see [`docs/ux.md`](docs/ux.md) for the design.

```console
$ nco yellow violet red gold
  ━━  YE   VT   RD     GD  ━━  4.7 kΩ ±5%  (4.465 kΩ … 4.935 kΩ)  E24 ✓
                               reversed: not valid (gold can't be a digit band)
                               as an inductor: 4.7 mH
```

In a colour terminal the bands are drawn in their real colours (true colour,
256 or 16 colours, or attributes only with `NO_COLOR`).

## Planned scope

**v1**
- Resistor colour bands: 3, 4, 5 and 6 bands (tolerance, temperature coefficient,
  min/max range).
- Inductor colour bands, including the military style.
- Capacitor colour codes.
- Printed and SMD markings: 3/4-digit and EIA-96 resistor codes, `4K7`-style
  codes, ceramic and film capacitor codes with tolerance and voltage letters,
  and SMD inductor codes.
- Reverse lookup (value to bands), snapping to the E6 to E192 series.
- Detection of the reading direction when it's ambiguous.
- A one-shot CLI (`nco brown black red gold`) with `--json` output, as well as
  the interactive TUI.

**Later**
- Colour-code reference tables: ribbon cable, Ethernet T568A/B, mains wiring by
  region, thermocouples, blade fuses, fibre.
- Calculators: series/parallel combinations for a target value, voltage dividers.

## Building

Requires CMake 3.25+, Ninja and a C++23 compiler (GCC 14+ or Clang 18+ with
libstdc++ 14+). Tests need [Catch2 v3](https://github.com/catchorg/Catch2)
(Debian/Ubuntu: `apt install catch2`).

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

## License

[MIT](LICENSE).
