# ncolorcode user manual

`ncolorcode` (short alias `nco`) reads electronic component markings: colour
bands on resistors and inductors, printed codes like `472`, `4K7` or `2A104K`,
and typed values like `4.7k`. Use it as a one-shot command, or as an
interactive app you drive with the keyboard or the mouse.

This manual is a guided tour. For the full design rationale see
[`ux.md`](ux.md); for a quick reference, `nco --help` and `man ncolorcode`.

- [Installing](#installing)
- [A first look](#a-first-look)
- [Decoding colour bands](#decoding-colour-bands)
- [Inductors](#inductors)
- [Printed markings and values](#printed-markings-and-values)
- [The interactive app](#the-interactive-app)
- [JSON output for scripts](#json-output-for-scripts)
- [Colours, terminals and settings](#colours-terminals-and-settings)
- [Troubleshooting](#troubleshooting)

## Installing

On Debian and Ubuntu, build and install the package (see
[Debian package](../README.md#debian-package) in the README), or download the
`.deb` from the latest CI run on GitHub (signed in, under the run's
Artifacts). It installs `/usr/bin/ncolorcode`, the
`nco` alias and the man page.

From source, with CMake 3.25+ and GCC 14+ or Clang 18+:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
sudo cmake --install build
```

## A first look

Give `nco` the colours of a resistor, from left to right:

```console
$ nco yellow violet red gold
4.7 kΩ ±5%  (4.465 kΩ … 4.935 kΩ)  E24 ✓  [yellow violet red gold]
  reversed: not valid (gold can't be a digit band)
  as an inductor: 4.7 mH
```

The first line is the answer: the value, its tolerance, the range it can
really be in, and a check that the value is one a manufacturer would make
(`E24 ✓`: it's in the E24 series that ±5% parts come in). The lines under it
are the alternatives `nco` considered and why it didn't pick them. On a
colour terminal each band is also drawn in its own colour.

Run `nco` with no arguments to open the interactive app instead:

![The Bands screen: yellow violet red gold reads 4.7 kΩ ±5%](https://github.com/TheCleaners/ncolorcode/releases/download/screenshots/1-bands.png)

## Decoding colour bands

**Writing colours.** Full names work (`yellow violet red gold`), and so do
the two-letter IEC 60757 codes (`ye vt rd gd`), in any case. Several colours
can be one argument with separators: `ye-vt-rd-gd`. `gray`, `purple` and `vi`
are accepted too.

| Colour | Code | Digit | Multiplier | Tolerance |
|--------|------|-------|------------|-----------|
| black  | BK | 0 | ×1    | |
| brown  | BN | 1 | ×10   | ±1% |
| red    | RD | 2 | ×100  | ±2% |
| orange | OG | 3 | ×1k   | ±0.05% |
| yellow | YE | 4 | ×10k  | ±0.02% |
| green  | GN | 5 | ×100k | ±0.5% |
| blue   | BU | 6 | ×1M   | ±0.25% |
| violet | VT | 7 | ×10M  | ±0.1% |
| grey   | GY | 8 | ×100M | ±0.01% |
| white  | WH | 9 | ×1G   | |
| gold   | GD |   | ×0.1  | ±5% |
| silver | SR |   | ×0.01 | ±10% |
| pink   | PK |   | ×0.001 | |
| none   |    |   |       | ±20% |

Abbreviations that charts disagree on are refused rather than guessed:

```console
$ nco gr vt rd gd
nco: 'gr' is ambiguous: green (GN) or grey (GY)?
```

**Band counts.** Resistors have 3 to 6 bands. Three and four bands are two
digits and a multiplier (plus tolerance); five and six bands are three digits.
The sixth band is the temperature coefficient:

```console
$ nco brown black black gold brown red
10 Ω ±1% 50 ppm/K  (9.9 Ω … 10.1 Ω)  E96 ✓  [brown black black gold brown red]
  reversed: not valid (gold can't be a digit band)
```

A single black band is a zero-ohm link: `nco black`.

**Which end to start from.** Bands are easy to read backwards. `nco` tries
both directions and picks the reading that makes sense:

```console
$ nco brown red black black brown
10 kΩ ±1%  (9.9 kΩ … 10.1 kΩ)  E96 ✓  [brown red black black brown]
  read from the other end: the bands were entered back to front
  as entered: 120 Ω ±1%, less likely (not in E96)
```

Here both directions decode, but 10 kΩ is a standard ±1% value and 120 Ω
isn't, so 10 kΩ wins. The other reading is still listed, so you can check.

## Inductors

Inductors use their own codes (values in µH). Without `-t`, `nco` reads a
code as an inductor when it's only valid as one; with `-t l` you say so:

```console
$ nco -t l brown black red gold
1 mH ±5%  (950 µH … 1.05 mH)  E24 ✓  [brown black red gold]
  EIA inductor code (value in µH); some makers use their own variants, so check the datasheet
  reversed: not valid (gold can't be a digit band)
```

Military-style (MIL-PRF-15305) inductors start with a wide silver band, and a
gold band among the value bands is the decimal point:

```console
$ nco silver blue gold grey silver
6.8 µH ±10%  (6.12 µH … 7.48 µH)  E12 ✓  [silver blue gold grey silver]
  not a valid resistor code, so read as an inductor
  MIL-PRF-15305 code (wide silver identifier band)
  reversed: 8.6 µH ±10%, less likely (not in E12)
```

![A MIL-PRF-15305 inductor on the Bands screen: 6.8 µH ±10%](https://github.com/TheCleaners/ncolorcode/releases/download/screenshots/3-mil-inductor.png)

Capacitor colour codes aren't supported yet: they are mostly on older parts,
and published charts contradict each other.

## Printed markings and values

Anything that isn't a list of colours is read as a printed marking or a
value. Every plausible reading is shown, the most likely first:

```console
$ nco 472
4.7 kΩ  3-digit resistor code: 47 × 10² Ω  E6 ✓
  also: capacitor 4.7 nF, inductor 4.7 mH, resistor 472 Ω (plain number)
  same value: 4K7, 4701
  bands: yellow violet red (+ tolerance band)
```

`same value` lists the other ways the value is marked, and `bands` its colour
bands, so `nco` also works as a translator between the systems.

| You type | What it is | Reads as |
|----------|------------|----------|
| `472`, `4702` | 3- and 4-digit codes: digits, then the number of zeros | 4.7 kΩ, 47 kΩ |
| `01C` | EIA-96 (1% SMD resistors): a code for 3 digits, a letter for the multiplier | 10 kΩ ±1% |
| `4K7`, `R47`, `2M2` | Letter codes: the letter is the decimal point and the multiplier | 4.7 kΩ, 0.47 Ω, 2.2 MΩ |
| `4n7`, `4N7`, `3p3` | The same for capacitors | 4.7 nF, 3.3 pF |
| `104J` | Capacitor code with a tolerance letter | 100 nF ±5% |
| `2A104K` | …and an EIA voltage code in front | 100 nF ±10% 100 V |
| `4.7k`, `10uH`, `100nF` | A value: shows its markings and bands | |

A trailing tolerance letter is decoded (`F` ±1%, `G` ±2%, `J` ±5%, `K` ±10%,
`M` ±20%, `Z` −20/+80%, and so on). On capacitors under 10 pF, `B`, `C` and
`D` are absolute: `1p5C` is 1.5 pF ±0.25 pF.

```console
$ nco 2A104K
100 nF ±10% 100 V  3-digit capacitor code: 10 × 10⁴ pF  E12 ✓
  same value: 100n, 104
```

**Typing a value** shows how it's marked, and warns when it isn't a standard
value:

```console
$ nco 4.8k
4.8 kΩ  resistor  not a standard value, nearest E24 4.7 kΩ
  same value: 4K8, 482, 4801
  bands: yellow grey red (+ tolerance band)
```

`-b 5` asks for 5-band colours instead of 4, and `-t r|l|c` restricts the
reading to one part type.

## The interactive app

`nco` on its own opens the app; `nco -i …` opens it with your arguments
already filled in (`nco -i 4K7J`, `nco -i ye vt rd gd`). It has two screens,
**Bands** and **Marking**; `Tab` switches between them. Press `?` (or `F1`)
at any time for help:

![The help overlay, listing every key and the colour table](https://github.com/TheCleaners/ncolorcode/releases/download/screenshots/4-help.png)

### Bands

Pick a colour for each band and the reading updates as you go.

- **Type the digits.** On the Bands screen a digit sets the colour with that
  number and moves on to the next band. `4 7 2 g` gives yellow violet red
  gold: the same digits as the printed code `472`. `g` is gold, `s` silver,
  `p` pink, `n` no band.
- **Or browse.** `←` `→` move between bands, `↑` `↓` step through the
  colours that make sense in that band (gold isn't offered as a digit, for
  example). `Enter` opens a list of the colours with their meaning.
- **Part and band count.** `R`, `L`, `C` choose resistor, inductor or
  capacitor; `b` cycles the number of bands. `x` flips the bands end to end.
- `Esc` clears the bands; `y` copies the reading; `q` quits.

### Marking

Type any marking or value into the field; the card below shows the reading,
and the colour bands are drawn underneath.

![The Marking screen: 4K7J reads 4.7 kΩ ±5%, with its colour bands](https://github.com/TheCleaners/ncolorcode/releases/download/screenshots/2-marking.png)

Every letter you type goes into the field, so commands here use `Tab`,
`Enter`, `Esc`, `Ctrl` and function keys:

- `Enter` takes the value to the Bands screen.
- `F3` cycles the part type: auto, R, L, C.
- `Esc` clears the field; `Ctrl-Y` copies; `Ctrl-C` quits.
- Editing: `Home`/`End` or `Ctrl-A`/`Ctrl-E`, `Ctrl-U`/`Ctrl-K` delete to the
  start or end.

### Keys that work everywhere

| Key | Bands shortcut | Does |
|-----|----------------|------|
| `Tab` | | Switch screen |
| `F1` | `?` | Help |
| `F2` | `t` | Theme: dark, light, colourblind, mono |
| `F3` | `R` `L` `C` | Part type |
| `F4` | `m` | Mouse on/off |
| `Ctrl-Y` | `y` | Copy the reading |
| `Ctrl-C` | `q` | Quit |

### Mouse

Click a tab, part type or band count to choose it. Click a band to select
it, and click it again for its colour list; the scroll wheel over a band
steps through its colours. In the Marking field, click to move the cursor.

While the app uses the mouse, most terminals still let you select text with
**Shift** held down. Or press `F4` to give the mouse back to the terminal;
the choice is remembered.

## JSON output for scripts

`--json` prints the reading as one JSON document, whether or not the input
was valid. The exit code is the same as without it.

```console
$ nco --json 4K7 | jq '.readings[0] | {value, unit, text}'
{
  "value": 4700,
  "unit": "ohm",
  "text": "4.7 kΩ"
}
```

Values are exact decimals in base units (ohm, henry, farad), so 100 nF is
`0.0000001`. Every reading considered is listed, with its tolerance, range,
E-series membership and notes. The schema (`ncolorcode/1`) is described in
[`ux.md`](ux.md#4-cli).

**Exit codes:** `0` decoded; `1` well formed but not a valid code (gold as a
first band, say); `2` a usage error or a marking that can't be read.

## Colours, terminals and settings

`nco` uses true colour when the terminal says it supports it (`COLORTERM`),
then 256 or 16 colours, and falls back to plain text with the colour codes
written out. When the output goes to a pipe or a file there's no colour at
all, and the bands are written as names.

- `--color=always|never` overrides the detection.
- `NO_COLOR=1` turns colour off.
- `NCOLORCODE_COLOR=truecolor|256|16|mono|none` forces a level when the
  terminal is misdetected.

The app remembers its theme, last screen, part type, band count and mouse
setting in `~/.config/ncolorcode/config` (or under `$XDG_CONFIG_HOME`).

The app needs at least 40×12 characters; it rearranges itself for smaller
terminals and looks best at 80×24 or larger.

## Troubleshooting

**"sent to clipboard" but nothing was copied.** Copying uses a terminal
feature called OSC 52, which some terminals turn off and tmux ignores unless
configured. In tmux, add `set -g set-clipboard on` to `~/.tmux.conf`. The
app can't tell whether the terminal accepted the copy, so it says "sent".

**I can't select text with the mouse.** Hold Shift while dragging, or press
`F4` to turn the app's mouse support off.

**The colours look wrong.** Check `echo $COLORTERM`; if your terminal does
support true colour but doesn't say so, run with
`NCOLORCODE_COLOR=truecolor`.

**`man nco` shows something else.** Debian's netCDF tools also have an
`nco` man page. Use `man ncolorcode`.
