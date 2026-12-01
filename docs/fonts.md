# Fonts

Every screen draws its text in one family of pixel fonts made for this
panel: Palm OS's four system font styles, Standard, Bold, Large and Large
Bold, drawn fresh at three times Palm's density, and two sizes of display
digits for the big numbers. They are 1 bit a pixel: no gray, no
anti-aliasing, every stem a whole number of pixels. There are no point
sizes. A text has one of the four styles, as it did on a Palm.

Until 2026-12-01 the text was Inter, an outline font made for gray
anti-aliasing, cut to 1 bit at about 53 sizes. The owner found that "kind
of weak sauce", and chose this instead: "using the theory of the pixel
density on this X4 device, we re-derive fonts in the vein of specifically
the palm default font (and its bold, big, and big-bold cousins) ... these
do not use the original files but are instead a fresh derivation". Inter,
its generator and the FreeType download it used were removed after.

## Why three times Palm

The panel has about 219 pixels to the inch (0.116 mm pixels; from the X4's
panel datasheet, and believed, not confirmed, to be the X4 Pro's too). Its
480 px across span about 56 mm, close to the 57 mm of a Palm m500's 160 px.
So three of this panel's pixels are one of Palm's, at the same physical
size: a 1 px Palm stem is 3 px here, and text set to Palm's metrics times
three is the size Palm's was in the hand.

Palm OS 5 did the same at double density: its high-density fonts were
redrawn at 2x, not pixel-doubled. These are drawn at 3x the same way, so a
curve or a diagonal uses the finer grid instead of being a staircase of
3 x 3 blocks.

## The styles

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Standard | 33 px | 27 | 21 | 15 | 6 | 3 x 3 |
| Bold | 33 px | 27 | 21 | 15 | 6 | 5 x 3 |
| Large | 42 px | 33 | 27 | 21 | 8 (in a 9 px descent) | 3 x 3 |
| Large Bold | 42 px | 33 | 27 | 21 | 8 | 5 x 3 |

- **Standard** is Palm's stdFont tripled: an 11 px line, capitals 7,
  x-height 5, 1 px stems. **Large** is its largeFont: a 14 px line,
  capitals 9, x-height 7. Ascenders (b, d, h, k, l) reach the cap height,
  as Palm's did. Accents sit in the six rows above the capitals, inside
  the line.
- **Bold.** Palm's boldFont at 1x has 2 px stems, double the regular's.
  Tripling that would make 6 px stems, which close the counters of an x-height
  of 15. The bold styles here take a pen 5 px across and 3 px down: the
  verticals are 5/3 of the regular's, the horizontals stay 3, so "e", "s"
  and "a" keep three bars and two open counters in 15 px. That Palm OS 5's
  double-density bold was drawn on the same idea (heavier verticals, the
  horizontals near the regular's) is a belief from memory of its look, not
  something measured; no Palm font data was opened.
- **Spacing** is built into each glyph, as Palm's was: every glyph ends in
  blank columns (3 px, one Palm pixel), and there is no kerning. Figures
  are all one width, so columns of numbers line up.
- **Characters.** Each of the four holds printable ASCII, all of Latin-1
  (U+00A0 to U+00FF), and the other characters the firmware draws or a
  memo is likely to hold: en and em dashes, curly quotes, the bullet, the
  ellipsis, the euro sign, the trade mark sign, the minus sign, four arrows
  and four triangles. 215 glyphs each.
- **Anything else** draws as an empty box, Palm's missing-character glyph
  (U+FFFD in the files), and is measured as one, so the editor's caret
  stays where the text is drawn.

## The display digits

| Font | Line | Baseline | Figures | Stems | Where | Glyphs |
|---|---|---|---|---|---|---|
| Digits Large | 145 px | 116 | 87 px tall, 68 px apart | 15 x 12 | Clock's time, the sleep screen's, Set Time's fields, Timer's countdown | 16: the figures, `:`, `.`, `-`, `−`, space, the box |
| Digits Medium | 58 px | 47 | 36 px tall | 7 x 5 | Calc's display, Set Date's fields (with the months' names) | 100: printable ASCII, `×`, `÷`, `−`, `…`, the box |

They are the same skeletons as the text styles, drawn at those sizes with
heavier pens. Their line and baseline are the Inter Bold 120 and 48 px
fonts' they replace, so those screens keep their layout. Two sizes cover
every big number: the time's and the countdown's, and Calc's and the
date's. "am" and "pm" beside the time are in Bold.

## Where each style is used

| Text | Style |
|---|---|
| Title tab, dialog and alert titles, menu bar titles, the title row's picker and value, form labels ("Font:"), list numbers, Tasks' headings and priorities, Preferences' index headings | Bold |
| List rows, menu and popup items, picker values, command buttons, alert text, the keyboard's keys, the launcher's labels, Preferences' index names, Clock's date, Timer's captions, the build id, the device bar's time ("12:59" in Bold is wider than an 80 px slot) | Standard |
| Calc's keys, the question mark in alerts | Large Bold (Bold on a key too narrow) |
| A memo's text and Memos' and Tasks' lists | The Font preference: Standard, Bold, Large or Large Bold |
| Big numbers | Digits Large or Digits Medium (above) |

## Memos' and Tasks' Font

Palm's Memo Pad offered exactly the four styles, and so do Memos' and
Tasks' Font preferences now: Standard (the default), Bold, Large and Large
Bold. Standard and Bold keep the layout the old Medium had (52 px between
lines, 62 px list rows); Large and Large Bold keep Large's (64 px lines,
72 px rows). A memo's list numbers are Bold, or Large Bold at the large
styles.

**Stored preferences load.** Until 2026-12-01 Font was Small, Medium or
Large, stored as 0, 1 and 2 in version 1 of the `ap-memos` and `ap-tasks`
records (docs/storage.md). The records are version 2 now, and a version 1
record loads through the spec's upgrade: Small and Medium become Standard
(the old Small text was smaller than Standard, and Medium about its size),
Large stays Large, and every other preference keeps its value. A
snapshot's settings.txt from before says `memos-font: Small` or `Medium`;
Restore reads both as Standard. The new record is the same size; only its
version byte and the Font value's meaning changed.

## Preferences > Text

The launcher's labels are Standard. The Text panel keeps Spacing (a pixel
more between letters); its Size, Weight and Rendering chose among Inter's
cuts and went with Inter. Stored settings that named them still load
([launcher.md](launcher.md#launcher-label-text)).

## The source: grids in `fonts/palm3x/`

Each font is a text file of glyph grids: `standard.txt`, `bold.txt`,
`large.txt`, `large-bold.txt`, `digits-medium.txt` and `digits-large.txt`.
A header gives the metrics, then each glyph is a block:

```
font: Standard
line: 33
ascent: 27
caps: 21
xheight: 15
descent: 6
fallback: U+FFFD

glyph U+0069 i
......
......
...
```

- `glyph U+XXXX` (the character after it is only a reminder), then exactly
  `line` rows, the whole line from its top: `#` is ink, `.` is paper.
- The baseline is under row `ascent`. A row's width is the glyph's
  advance, its blank columns on the right included; the last column must
  be blank.
- Glyphs are in code order. `#` lines before the first glyph are comments.

**Editing a glyph.** Change its rows in the grid file, then

```
./scripts/generate_palm3x_fonts.sh
```

which builds `tools/palm3x/fontc.cpp` with the system compiler and writes
`src/ui/palm3x_fonts.h` and `src/ui/palm3x_fonts.cpp`. Commit the grids and
the generated files together. The compiler refuses a malformed grid with
the line it is on: a row of another width, a character other than `#` and
`.`, the wrong number of rows, ink in the last column, glyphs out of order
or repeated, a missing header value, or no fallback glyph. The host tests
run it with `--check`, which fails if the committed C++ is not what the
grids compile to, and check every glyph's height, baseline and width rules
on the compiled fonts. Adding a character is the same: a new block in
code order in each file that should have it.

**The compiled form.** Each glyph is cropped to its ink and packed 1 bit a
pixel, MSB first, its rows with no padding between them; its advance is its
grid's width. `Surface::text` draws such a font as whole pixels of the ink
tone, in Mono and in Gray4 alike.

**How the first draft was drawn.** `tools/palm3x/draw_glyphs.py` drew every
grid. Each glyph is a skeleton of stroke centre lines, set out against a
style's metrics, with corners rounded on the 3x grid, and stroked with the
style's pen; the same skeleton makes all four styles and both digit sizes.
It is an authoring aid, not part of the build: the grids are the source.
It never overwrites a glyph already in a file unless told to
(`--redraw a,b,U+00E9`), so a glyph edited by hand keeps the edit. Nothing
in it is traced from, or measured off, any other font's glyphs; only the
metrics follow Palm's.

**License.** The fonts are this project's own work, under its MIT License
(LICENSE). No Palm, Sony or HandEra font data was opened or copied.

## Seeing them

The host tests write the specimen: every glyph of every font at the
panel's pixels (`ui-mono-font-specimen.png`) and each font at 4x
(`ui-mono-font-specimen-<font>-4x.png`), with Gray4 versions:

```
./scripts/host_test.sh dist/screens
```

## Flash

The six fonts take 65,954 bytes of the firmware: 50,218 bytes of 1-bit
bitmaps and their glyph tables. Inter's glyphs took 363,145 bytes.
Measured with `./scripts/build.sh` on 2026-12-01:

| Build | App flash (of 2,097,152) | Static RAM |
|---|---|---|
| Inter on every screen | 1,247,643 | 48,540 |
| The pixel fonts, Inter still in the source (the linker had already left it out) | 951,547 | 48,540 |
| Inter, the 4-bit format and the retired label options removed | 950,795 | 44,436 |

The last step's 4 KB of RAM is the table the 4-bit text drawing kept, a
tone for each of 16 coverage levels over each of 256 tones.
