# ncolorcode UX design

Status: **agreed v1 spec** (2026-12-13). The CLI (§4, including `--json`) and
the TUI with keyboard and mouse (§2.1, §2.2, §5–§7) are implemented, which
completes v1. Capacitor colour codes are deferred (§9, decision 6).
The code follows this document, not the other way round; when behaviour
changes, update this document in the same commit. Decisions on the open
questions are recorded in §9.

## 1. Principles

1. **You hold a part, you see either colours or text.** Those are the two ways
   in, so the app has two input screens: **Bands** and **Marking**. Everything
   else is output.
2. **Any input resolves to a value, and every value shows all of its forms.**
   Whatever you enter (bands, an SMD code, `4K7`, `4.7k`), the result card
   shows the value, its tolerance and range, and every other way the same
   value is marked: 4- and 5-band colours, SMD codes, letter codes. Reverse
   lookup is not a separate mode; it falls out of this.
3. **Never guess silently.** When an input has more than one reading (the
   band direction, a 5-band layout, `101` as a resistor, capacitor or inductor
   code), show the reading that was picked, why, and the alternatives.
4. **Never rely on colour alone.** Every band also shows its name or its
   IEC 60757 abbreviation (BK BN RD OG YE GN BU VT GY WH GD SR PK). Colour
   blindness is common, and colour-code tools are exactly where it hurts.
5. **Fast for experts, discoverable for beginners.** Experts can type a whole
   resistor without looking (`4` `7` `2` `g`). Beginners can arrow through a
   palette that only offers the colours valid in that position.
6. **Look good wherever it runs.** Use true colour where the terminal supports
   it, then 256 colours, then 8, then mono. The layout stays the same at every
   colour level; only the paint changes (§6).

## 2. Screens

`Tab` / `Shift-Tab` switch between screens. Digits can't be used for this,
because they pick colours on Bands and are text on Marking. Both screens share
the result card at the bottom.

### 2.1 Bands

Mockup at 80×24. In the real UI the bands and body are painted in their
colours; here they are labelled.

```
 ncolorcode   [ Bands ]   Marking                                  truecolor
──────────────────────────────────────────────────────────────────────────────
  Part  [R]esistor  (L)Inductor  (C)apacitor               Bands  3  [4]  5  6

               ━━━━━━━┫█▌ █▌ █▌      █▌┣━━━━━━━
                       YE VT RD      GD

     ┌─ 1st digit ─┐┌─ 2nd digit ─┐┌─ multiplier ┐┌─ tolerance ─┐
     │ ██ yellow 4 ││ ██ violet 7 ││ ██ red ×100 ││ ██ gold ±5% │
     └─────────────┘└─────────────┘└─────────────┘└─────────────┘
                                                        ▲ editing

  ╭──────────────────────────────────────────────────────────────────────╮
  │  4.7 kΩ  ±5%        4.465 kΩ … 4.935 kΩ                 E24 ✓  E12 ✓  │
  │  reversed: not valid (gold can't be a digit band)                    │
  │  also marked: 472 · 4701 · 4K7          as an inductor: 4.7 mH       │
  ╰──────────────────────────────────────────────────────────────────────╯
 ←→ band · ↑↓ colour · 0-9 g s n set · x flip · y copy · ? help · q quit
```

**Entry model.**
- `←` / `→` (or `h` / `l`) move between band slots. `↑` / `↓` (or `k` / `j`)
  step through the colours that are valid for the focused slot. For example,
  gold and silver appear only in the multiplier and tolerance slots, and pink
  only in the multiplier slot.
- **Direct keys:** a digit picks the colour with that number (black=0 …
  white=9) in any slot. `g` is gold, `s` silver, `n` none (no band, ±20%),
  `p` pink. Setting a slot moves the focus to the next slot. Typing `4 7 2 g`
  gives 4.7 kΩ ±5%. The digits are the same as the SMD code 472, which is a
  nice thing to teach.
- `Enter` on a slot opens a palette list that shows each colour's digit,
  multiplier and tolerance meaning.
- `3` / `4` / `5` / `6` cannot pick a band count, because digits are colours;
  that's what `b` is for.
- **Part selector:** uppercase `R` / `L` / `C` pick resistor, inductor or
  capacitor (lowercase `l` is navigation). The choice is remembered.
- **Band count:** starts at the last one used (4 on first run). `b` cycles
  3 → 4 → 5 → 6 → 1 for resistors (1 is the single black zero-ohm band) and
  3 → 4 → 5 for inductors. Changing the part keeps the count if it's valid.
- **Body colour:** the drawn body is beige for 3- and 4-band parts (carbon
  film look) and blue for 5- and 6-band parts (metal film). It's purely a
  visual cue and never carries information that isn't also in text.
- **Limits per part type:** a single black band is a zero-ohm link
  (resistors only). 6-band (tempco) codes are resistor-only.
- **Inductor schemes.** IEC 60062 has no inductor code, so inductors use
  their own tables (values in µH):
  - *EIA* (3 or 4 bands): digit, digit, multiplier (silver ×0.01, gold ×0.1,
    black … yellow ×1 … ×10000), tolerance (gold ±5%, silver ±10%,
    black or none ±20%).
  - *MIL-PRF-15305* (4 or 5 bands): a wide silver identifier band, three
    value bands, then tolerance (brown 1%, red 2%, orange 3%, gold 5%,
    silver 10%, none 20%). Gold in the first or second value band is the
    decimal point (`gold yellow violet` = 0.47 µH, `red gold red` = 2.2 µH);
    otherwise it's digit, digit, multiplier (black … orange).
  The palette for each slot follows the scheme. On a 4-band inductor the
  first slot also offers silver; choosing it switches the slots to the MIL
  layout. Manufacturer variants (ES24's `d1.d2` reading, for instance) are
  only mentioned in a note.
- The result updates live on every keystroke. Incomplete band sets show what
  is still missing ("needs a multiplier band") instead of an error.

### 2.2 Marking

One text field that accepts any printed code or any value:

```
 ncolorcode    Bands  [ Marking ]                                  truecolor
──────────────────────────────────────────────────────────────────────────────
  Marking ▸ 104▏                                    part: (auto) R L C

  ╭──────────────────────────────────────────────────────────────────────╮
  │  100 nF   capacitor, 3-digit code (10 × 10⁴ pF)                       │
  │  also: 100 kΩ as a resistor code · 100 mH as an inductor code         │
  ╰──────────────────────────────────────────────────────────────────────╯
     ━━━┫█▌ █▌ █▌ █▌┣━━━   BN BK YE ─   (4-band, if it were a resistor)

  Examples: 472  4702  01C  4K7  R47  104J  2A104K  4.7k  10uH  100nF
 Enter → Bands · Esc clear · Tab Bands · ^Y copy · F1 help · ^C quit
```

- **Keys:** every printable key goes into the field, so this screen has no
  single-letter commands. Commands use `Tab`, `Enter`, `Esc`, `Ctrl`
  combinations and function keys (§5).
- The `part` setting defaults to **auto**: show the most likely reading first
  and the others on an "also" line. `F3` cycles auto → R → L → C; with a
  part type chosen, only that type is decoded.
- Suffix letters are decoded and labelled: tolerance letters (`J` = ±5%),
  EIA capacitor voltage codes (`2A` = 100 V) and the EIA-96 multiplier letter.
- `Enter` hands the value to the Bands screen, showing it as bands
  (round-tripping between the two screens).
- Values that are not in a standard series get a nearest-standard hint:
  "4.8 kΩ: not an E-series value; nearest E24 4.7 kΩ, E96 4.75 kΩ".

### 2.3 Later: Tables

A third screen for static reference tables (ribbon cable, T568A/B, mains,
thermocouples, blade fuses, fibre). It's out of v1, but the tab bar and the
renderer should not assume there are exactly two screens.

## 3. Ambiguity and confidence

| Situation | How it's shown |
|-----------|----------------|
| Band direction | Decode both directions. A direction is **invalid** if any colour lands in a role it can't have (gold as a digit, black as a tolerance…). Valid directions are scored: +4 if the value is in the series its tolerance implies (±5 % → E24, ±1 % → E96, …), else +2 if it's in any series; −3 if it starts with a black digit; +1 if it ends in gold or silver. Ties go to the direction as entered. Show the best reading. If the other direction is also valid, show it on a `reversed:` line; `x` flips. Palindromic sequences only produce one reading. |
| Leading black digit | Legal arithmetic (black brown red = 100 Ω) but never printed on real parts. Kept, flagged with a note, ranked down. |
| Grey or yellow tolerance band | Decoded per IEC 60062:2016 (±0.01 %, ±0.02 %), with a note that parts made before 2016 may use these colours differently. |
| 5 bands | 3 digits + multiplier + tolerance. *Planned:* the MIL resistor reading (2 digits + multiplier + tolerance + failure-rate band), ranked the same way and shown as the alternative. |
| Inductor: EIA or MIL-PRF-15305 | Both schemes are tried in both directions, but MIL only where its silver identifier band is. A MIL reading gets +3 (the identifier is strong evidence). Readings from the other scheme are labelled with it (`MIL-PRF-15305, reversed: …`). Every inductor reading carries a note naming its scheme. |
| Auto part type for bands | Read as a resistor. If no resistor reading is valid but an inductor one is (a MIL silver identifier, say), or the resistor reading starts with a black digit and the inductor reading doesn't (`red violet brown black` = 270 µH ±20%), show the inductor reading with a note saying why. |
| Bare digits in Marking/CLI (`472`) | Read as a code (4.7 kΩ). The plain-number reading (472 Ω) goes on the "also" line. |
| Code valid for several part types (`101`) | In auto mode: resistor first, then capacitor and inductor on the "also" line. |
| Banded inductor vs resistor | They look alike (inductors are often fat, with a green body). The Bands result always has a dim `as an inductor:` hint. |

**Value display.** Values always use an SI prefix with the number in
[1, 1000) and only the digits the marking actually has: `470 mΩ`, `4.7 kΩ`,
`100 nF`, `4.7 µH`. Notations like `0R47` or `R47` appear on the "also
marked" line, not as the main value. Ranges are exact: `4.465 kΩ … 4.935 kΩ`.

Confidence is shown with words and marks (`E24 ✓`, `not standard`,
`reversed: not valid`), never with colour alone.

## 4. CLI

```
nco                         open the TUI (only when stdin/stdout are a tty)
nco BAND...                 bands → value       nco yellow violet red gold
nco MARKING                 code → value        nco 472 · nco 01C · nco 104J
nco VALUE                   value → bands/codes nco 4.7k · nco 10uH · nco 100nF
```

**How input is classified:**
- If every argument is a colour, it's bands. Colours can be full names,
  IEC 60757 abbreviations (`ye vt rd gd`), or a single argument with
  separators (`ye-vt-rd-gd`). Case doesn't matter. Also accepted: `gray`,
  `purple`, and `vi` for violet. Abbreviations that charts disagree on, such
  as `gr` (green or grey?) and `bl` (black or blue?), are rejected with a
  hint rather than guessed.
- Otherwise a single argument is a marking or a value. A unit (`Ω`, `ohm`,
  `H`, `F`, `uH`, `nF`…) or a decimal point means it's a value.
  Letter-decimal codes like `4K7`, `R47` and `2n2` are markings; they decode
  to the same thing as the value anyway. Capacitors' `N` and `P` work in
  capitals too (`4N7`, `3P3`), but `M` is always mega and `m` milli.

**Options:**

| Option | Meaning |
|--------|---------|
| `-t, --type r\|l\|c` | Force the part type (default: auto) |
| `-b, --bands 4\|5` | Bands for value-to-bands output (default: 4 when the value has two significant digits, else 5). Not 6: the tempco band can't be inferred from a value. |
| `-i, --interactive` | Open the TUI pre-filled with the arguments |
| `--json` | Machine-readable output, schema `ncolorcode/1` (below) |
| `--color=auto\|always\|never` | `auto` respects the `NO_COLOR` environment variable and non-tty output |
| `-h`, `-V` | Help, version |

**Example output.** On a colour terminal each band
is painted in its colour *and* labelled with its IEC code. The body is beige
or blue, with a wider gap before the tolerance band, as on real parts:

```
$ nco ye vt rd gd
  ━━  YE   VT   RD     GD  ━━  4.7 kΩ ±5%  (4.465 kΩ … 4.935 kΩ)  E24 ✓
                               reversed: not valid (gold can't be a digit band)
                               as an inductor: 4.7 mH

$ nco bn rd bk bk bn | cat          # piped: no escapes, colour names
10 kΩ ±1%  (9.9 kΩ … 10.1 kΩ)  E96 ✓  [brown red black black brown]
  read from the other end: the bands were entered back to front
  as entered: 120 Ω ±1%, less likely (not in E96)
  as an inductor: 10 mH

$ nco sr bu gd gy sr | cat          # MIL-PRF-15305 inductor
6.8 µH ±10%  (6.12 µH … 7.48 µH)  E12 ✓  [silver blue gold grey silver]
  not a valid resistor code, so read as an inductor
  MIL-PRF-15305 code (wide silver identifier band)
  reversed: 8.6 µH ±10%, less likely (not in E12)

$ nco 472 | cat
4.7 kΩ  3-digit resistor code: 47 × 10² Ω  E6 ✓
  also: capacitor 4.7 nF, inductor 4.7 mH, resistor 472 Ω (plain number)
  same value: 4K7, 4701
  bands: yellow violet red (+ tolerance band)

$ nco 01C | cat
10 kΩ ±1%  EIA-96 code: 01 = 100, C = × 10²  E96 ✓
  same value: 10K, 103, 1002
  bands: brown black orange brown

$ nco 2A104K | cat                  # EIA voltage code + tolerance letter
100 nF ±10% 100 V  3-digit capacitor code: 10 × 10⁴ pF  E12 ✓
  same value: 100n, 104
```

**Marking output.**
- The first line is the most likely reading: value, tolerance and rated
  voltage if marked, how it was read, and the series check. Without a
  tolerance the check names the smallest series that holds the value, or
  gives a nearest-E24 hint.
- `also:` lists the other part types and readings, unless `-t` was given.
- `same value:` lists the other markings for the value, and `bands:` its
  colour bands (painted on a colour terminal). If the marking has no
  tolerance, the swatch has no tolerance band and says so.
- A voltage rating (`2A`, `50V`) means a capacitor, so no other part type
  is listed.
- Capacitor tolerance letter `P` isn't decoded: EIA uses it for +100/−0 %
  and IEC 60062 for ±0.02 %.

- The **series check** is against the series the tolerance implies: `E24 ✓`,
  or `not in E24, nearest 4.7 kΩ`.
- When the best reading is the reverse of what was typed, the first secondary
  line says so; every other reading is listed with why it lost.
- The `as an inductor:` hint appears unless `-t` was given.
- With a non-UTF-8 locale the output is ASCII (`kohm`, `+/-`, `...`, `ok`).
- If no reading is valid, the reasons go to stderr with the band numbers, and
  the exit code is 1. A marking or value that can't be read at all is a
  usage error (exit 2).

**Exit codes:** `0` decoded; `1` well-formed but not valid (e.g. gold as a
first band); `2` usage error. When an input has alternatives, the exit code is
still 0 and the alternatives are printed.

**`--json`** prints one document on stdout, whatever happened to the input;
the exit codes don't change. Option errors (and `--json` with no input, or
with `-i`) still go to stderr. Schema `ncolorcode/1`:

- `schema`: `"ncolorcode/1"`. A breaking change bumps the number; new
  fields can be added without one.
- `input`: `{kind: "bands", bands: [colour names], part}` or
  `{kind: "marking", text, part}`. `part` is the forced `-t` part or `null`.
- `ok`: some reading is valid. `best`: the index of the reading the text
  output leads with, or `null`.
- `readings`: every reading considered, best first. For bands, the chosen
  part type comes first, both directions, then (without `-t`) the other part
  type's readings. Each reading has:
  - `valid`, `part` (`resistor`, `inductor`, `capacitor`) and `scheme`.
    Band readings also have `reversed`.
  - If not valid: `error: {band, message}`, with `band` counted from 1 in
    the reading's own direction.
  - `value` and `unit` (`ohm`, `henry`, `farad`), plus `text`, the formatted
    value.
  - `zero_ohm`.
  - `tolerance`: `{letter, minus_percent, plus_percent, absolute, implied}`
    or `null`. A tolerance is either in percent (possibly asymmetric, `Z` is
    −20/+80) or `absolute` in the value's unit (`C` on a 1.5 pF capacitor is
    ±0.25 pF). `implied` means there was no tolerance band (±20 %).
  - `min` and `max` (`null` without a tolerance).
  - Bands only: `tempco_ppm`, `expected_series` and `in_expected_series`.
  - Markings only: `explanation` and `rated_volts`.
  - `series` (every E series that contains the value) and `notes`.
- `markings`: other ways to mark the best value (for a marking, without the
  one typed).
- Markings only: `bands`, the best value's colour bands, or `null`.
- A marking that can't be read: `ok: false`, `error`, empty `readings`,
  exit code 2.

Numbers are exact decimals in base units: 4.7 kΩ is `4700`, 100 nF is
`0.0000001`. They are never rounded through floating point, so `1.5` really
is 1.5. JSON parsers that read numbers as doubles see the nearest double, as
usual.

## 5. Global keys and behaviour

Every command has a key that works on both screens. The single-letter
shortcuts work only on Bands, because on Marking letters are text.

| Everywhere | Bands only | Action |
|------------|------------|--------|
| `Tab` / `Shift-Tab` | | Switch screen |
| `F1` | `?` | Help overlay: all keys, plus the colour table |
| `Ctrl-Y` | `y` | Copy the value via OSC 52 (works over SSH in most terminals). OSC 52 has no reply, so the flash says "sent to clipboard", not "copied": tmux needs `set -g set-clipboard on`, and some terminals ask first or turn it off. |
| `F2` | `t` | Cycle theme (dark / light / colourblind / mono) |
| `F3` | `R` / `L` / `C` | Part type (on Marking, `F3` also offers *auto*) |
| `F4` | `m` | Mouse on/off; off gives the terminal its own drag-to-select back. Saved. |
| `Ctrl-C` | `q` | Quit (always restores the terminal) |
| `Esc` | | Close an overlay, or clear the field / bands |

**Mouse:** uses SGR mouse reporting (modes 1000 + 1006), and every mouse
action has a keyboard equivalent.
- Click a tab, a part type or a band count to choose it.
- Click a band (in the drawing or its slot box) to focus it; click the
  focused one again to open its palette. The wheel over a band steps through
  its valid colours.
- In the palette, click a colour to set it; the wheel scrolls.
- Overlays are modal: a click outside one closes it, and nothing below
  reacts.
- On Marking, a click in the field moves the cursor there, and a click on
  `part:` cycles auto, R, L, C.
- With mouse reporting on, the terminal's own drag-to-select needs Shift held
  in most terminals; the help says so. `F4` / `m` turns reporting off (and
  on again) at once, and the choice is saved as `mouse = on|off`.

**Marking field editing:** `←` `→` `Home` `End`, `Backspace`, `Delete`,
`Ctrl-A` / `Ctrl-E` (start / end), `Ctrl-U` / `Ctrl-K` (delete to start / end),
`Ctrl-B` / `Ctrl-F` (back / forward).

**Escape key:** a lone ESC byte is only the Escape key if nothing follows it
within 30 ms; otherwise it starts a key sequence. Typing Esc and then a letter
very fast reads as Alt + that letter, which is what terminals send for it.

**Start-up:** `nco` with no arguments on a terminal opens the TUI. `nco -i
ARGS…` opens it pre-filled: colours go to Bands, anything else to Marking.
Pre-fills win over the saved screen and band count. Bands open as the part
the CLI would read them as (`nco -i sr bu gd gy sr` opens as a MIL inductor),
unless `-t` is given.

Settings saved between runs in `$XDG_CONFIG_HOME/ncolorcode/config` (or
`~/.config/ncolorcode/config`): theme, last screen, part type, band count,
and `mouse = on|off`. Nothing else. The file is `key = value` lines, rewritten on exit; unknown or
invalid lines are ignored.

## 6. Colour levels

| Level | How it's detected | How bands are drawn |
|-------|-------------------|---------------------|
| True colour | `COLORTERM=truecolor\|24bit` | Calibrated RGB per band colour; gold and silver get a two-tone metallic look |
| 256 | `TERM` contains `256color` | Nearest xterm-256 colour per band |
| 8/16 | default | Approximate colours. Brown, orange, violet, grey, gold and silver have no real equivalent, so the abbreviation is drawn inside the band cell |
| Mono | `NO_COLOR`, `TERM=dumb`, or `--color=never` | Abbreviations only, with reverse video for the focused slot |

Labels under the bands are drawn at every level, so the layout never shifts
between levels. Overrides: `--color=…`, and the `NCOLORCODE_COLOR` environment
variable to force a level when the terminal is detected wrongly.

## 7. Small terminals

- **≥ 80×24:** the full layout above.
- **60–79 columns:** the part drawing shrinks, and the slot boxes become one
  line each (`1st ▌YE 4`).
- **40–59 columns or < 20 rows:** no drawing; slots stacked vertically; the
  result card becomes plain lines.
- **< 40×12:** a "terminal too small (needs 40×12)" message, redrawn on resize.

## 8. Testing the UX

The architecture follows from the testing plan:
- **Behaviour:** `State + Key → State` is a pure function. Tests feed key
  sequences: `4 7 2 g` gives 4.7 kΩ, `x` flips the direction, and so on.
- **Appearance:** rendering draws `State` into an in-memory cell grid
  (character, foreground, background, attributes). Golden snapshot files
  cover each layout tier (§7) and each colour level (§6), stored as text plus
  a colour/attribute layer, so a diff shows exactly what changed.
- **Terminal output:** only the thin layer that writes the grid to the real
  terminal is untested by the above. A pseudo-terminal smoke test covers its
  setup and restore.

As built: the reducer tests are `tests/test_ui_state.cpp`; the goldens are
`tests/golden/*.txt`, produced by `tests/test_ui_view.cpp` (rerun with
`NCOLORCODE_UPDATE_GOLDEN=1` after an intended change and review the diff).
`tests/test_tty.cpp` runs the real binary in a pty. It checks the alternate
screen and cursor are restored after Ctrl-C and SIGTERM, plus OSC 52 copy,
redraw on resize, the lone-Esc timeout and the saved settings. A small screen
emulator lets it check what is visible, not just which bytes were sent.

## 9. Decisions

Resolved 2026-12-13:

1. **Part-type keys:** uppercase `R` / `L` / `C`. Copy moved from `c` to `y`
   ("yank", as in vim and tmux) on Bands; `Ctrl-Y` works everywhere.
2. **Screen switching:** `Tab` / `Shift-Tab` only for now. `Alt-1` / `Alt-2` /
   `Alt-3` are added together with the Tables screen.
3. **Mouse:** in v1, but implemented after the keyboard path is complete (§5).
4. **Default band count:** the last one used, 4 on first run.
5. **Body colour:** beige for 3- and 4-band, blue for 5- and 6-band, as a
   cosmetic cue only.
6. **Capacitor colour codes are not in v1.** They are found mostly on older
   parts (tantalum beads, mica, tubular ceramics, "tropical fish" polyester
   capacitors), and published charts disagree on band order, the voltage band
   and some colours. Getting them wrong would be worse than leaving them out;
   they come back when they can be checked against primary sources (the old
   EIA and manufacturer documents). Until then, capacitor bands (`-t c` with
   colours, or `C` on the Bands screen) say "capacitor colour codes aren't
   supported yet" rather than guess.
7. **Photo reading is deferred.** Tried with local vision models through
   llama-server, the model reading only the colours and `nco` decoding them:
   Qwen3-VL 4B (4-bit, 2.9 GB) got 3 of 7 test photos right (every clear one;
   wrong on tiny, low-resolution or blue-bodied parts), 8B and 8-bit versions
   did no better, 2B and Gemma 4 E4B were worse, and every model reported
   0.9–1.0 confidence on wrong answers. On a 4-core CPU it took 11–40 s per
   photo. That doesn't yet earn a place in a small decoder. If it is done, it
   may belong in a separate tool whose output is colour names, which `nco`
   already accepts (`nco brown black red gold`, `--json`, `-i`).
