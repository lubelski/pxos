# Fonts

PxOS's text is drawn in a **collection of pixel fonts** made for this
panel: **Classic** (at three times Palm's density, the first), **Thin**
(Classic's metrics with lighter strokes) and **Compact** (smaller, drawn
on a grid of 2 x 2 blocks), and two sizes of display digits for the big
numbers, the same for every font. They are 1 bit a pixel: no gray, no
anti-aliasing, every stem a whole number of pixels. There are no point
sizes: size is a choice of font, and Compact is the small one.

People choose a font, never a style. Each font has one reading weight
and a bold the interface uses for titles, labels and headings; the bold
is not offered for reading. The **default font**, chosen in
Preferences > Text, is the one the interface draws in. Memos, Tasks and
the launcher's labels each have a Font of their own, Default or a font
of the collection ([Each app's font](#each-apps-font)).

The second round of these fonts starts from [font-principles.md](font-principles.md).

Until 2026-12-01 the text was Inter, an outline font made for gray
anti-aliasing, cut to 1 bit at about 53 sizes. The owner found that "kind
of weak sauce", and chose this instead: "using the theory of the pixel
density on this X4 device, we re-derive fonts in the vein of specifically
the palm default font (and its bold, big, and big-bold cousins) ... these
do not use the original files but are instead a fresh derivation". Inter,
its generator and the FreeType download it used were removed after.

On the same day the fonts were first **families** of Palm OS's four
system font styles, Standard, Bold, Large and Large Bold, one family the
"system font", with Memos and Tasks offering the four styles for reading.
The owner then chose a plain collection instead (2026-12-01): a font a
reading weight, a bold for the interface, Large and Large Bold no longer
offered. The fonts are still compiled as those four styles
([The styles](#the-styles)); the interface keeps Large Bold where it
used it (Calc's keys, the question mark in alerts, the sleep screen's
weekday).

## The collection and the default font

Palm users swapped the system's text fonts for other sets with
Fonts4OS5, a shareware utility. The owner: "I remember the clies famously
had a thin font, and then the Palms had a nice chunky one, and I mostly
used the Handera font (medium chunky but still thin and small variants
available) via Fonts4OS5", and "we should even have a fonts4OS4 style
configuration in preferences". So there are three fonts, and
**Preferences > Text > Default font** picks the interface's:

| Font | What it looks like | Metrics | Stems, regular / bold |
|---|---|---|---|
| Classic | Palm's chunky system font, tripled | Palm's, tripled (below) | 3 / 5 px across |
| Thin | Lighter: thin strokes, a little narrower | Classic's | 2 / 3 px across |
| Compact | Smaller and blocky, a pixel font on a coarser grid; more text fits | Smaller, its own (below) | 2 / 4 px across |

- **Every interface role keeps its weight** ([Where each is
  used](#where-each-is-used)): the default font decides which drawing
  of it it gets.
- **The picker shows each font in itself.** The Default font popup
  draws each font's name in that font, as a font menu does, and is as
  wide as the widest of them.
- **The change is at once.** Choosing a font in the popup redraws the
  Text panel and every screen after it in that font; the popup closes
  with the usual fast refresh. Default on the Text panel brings back
  Classic. An app whose Font is Default follows it.
- **Stored.** The default font is a byte of the settings record (format
  8, see [launcher.md](launcher.md#saved-settings-from-v01)) and a
  `default-font: Classic` line in a snapshot's settings.txt. Until
  2026-12-01 it was the "system font": a `system-font:` line from then
  loads as the default font. Settings stored before either load as
  Classic, the only font they knew; restoring a snapshot from before
  them leaves the font as it is.
- **The display digits are one set for every font**, a decision: they
  are drawn heavy for Clock, Timer and Calc's display to read across a
  room, and a font's character is in its text, not in four big
  figures. A font that clearly needs its own can have them later.
- **How it works.** In code a font of the collection is a `FontFamily`,
  and `fonts::family()` gives its compiled styles: its Standard is the
  reading font, its Bold the interface's bold. `src/ui/fonts.h` holds
  the default font's styles in use, `fonts::kStandard`, `kBold`,
  `kLarge` and `kLargeBold`. Each is a copy of that font's compiled
  style, rewritten in place by `fonts::useFamily()`, so every screen's
  code and every layout table that names a style draws in the default
  font, with no change of its own. The App applies the stored font when
  it starts and whenever Preferences, Default or Restore changes it. A
  cache that must notice a change keys on the font, not on a style's
  address, which stays the same: the memo editor's wrapped lines key on
  the font's glyph table (`Font::glyphs`), and Tasks' layout on Tasks'
  font.
- **Swapping a font in.** The collection is the table in
  `src/ui/fonts.cpp` (`kFamilies`) and its names
  (`fonts::kAppFontChoices`, `fontFamilyName()`). Round 2's drafts
  (Classic v2, Thin v2, Compact v2 and Block, [below](#round-2s-drafts))
  have no bold or accents yet; when one is drawn in full, it replaces
  its cousin by a change to that cousin's entry in the table, and Block
  joins as a new font (a `FontFamily` value at the end, an entry, a
  name). The stored choices are places in that order, so they stay.
- **Layout.** Thin has Classic's metrics, so every screen keeps its places
  in both. Compact's are smaller, set so that its capitals' middle is where
  Classic's is, 16 px below a text's top (Classic's 16.5). Every screen
  places its text by its top, so in Compact the same text sits in the same
  rows, centered as before, smaller and shorter. Nothing moves, nothing
  clips, and the title band and the device bar stay put. The rows keep
  their heights in Compact too, a decision: the memo rows' dotted rules,
  the line-refresh bands (56 px) and the list rows all stay as they are,
  and Compact's gain is a line holding about a quarter more text. Tighter
  rows for Compact are possible later if the glass shows them sparse.

## Each app's font

An app that shows text to read has a **Font** of its own in its own
options, as Palm's Memo Pad had: **Default**, the first choice, then
each font of the collection, Classic, Thin and Compact. Default follows
the default font, and choosing it is how an app's font is set back.

| App | Where | What it sets |
|---|---|---|
| Memos | Options > Preferences… > Font | The memo text and the list's titles; the list's numbers in the font's bold |
| Tasks | Options > Preferences… > Font | The descriptions, the dates, a task's note; the priorities in the font's bold |
| The launcher | Options > Display Options… > Font | The labels under the icons ([launcher.md](launcher.md#display-options)) |

- **An app's font changes that app's text, not its chrome**, a belief
  from the session that set this up, not yet confirmed with the owner:
  the title bar, the menus, the dialogs, the buttons, the device bar and
  Tasks' headings stay in the default font.
- **One layout for every font.** Memos and Tasks keep the layout their
  Standard had: 52 px between a memo's lines, 62 px list rows, 56 px
  line-refresh bands ([memos.md](memos.md#preferences)). Compact sits in
  them smaller; tightening them for it is later work.
- **The picker shows each in itself:** Default in the default font, each
  font in that font, as the Default font picker does.
- **Stored** as each app's preferences ([launcher.md](launcher.md#app-preferences)):
  the choice's place, 0 for Default, then 1, 2 and 3 for Classic, Thin
  and Compact, and `memos-font: Compact`, `tasks-font: Default` and
  `launcher-font: Compact` lines in a snapshot's settings.txt.
- **Older choices load as Default.** Memos' and Tasks' records are
  version 3. Version 2 (2026-12-01) stored Palm's four styles, Standard,
  Bold, Large and Large Bold; version 1 (until 2026-12-01) Small, Medium
  or Large, three sizes of Inter. A record of either loads its Font as
  Default and keeps its other preferences, and a settings.txt naming any
  of those words does the same (`upgradeFontPref()` and `kOldFontWords`
  in `src/ui/memos.cpp`). The record is the same size; only its version
  byte and the Font value's meaning changed.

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

Each font is compiled as four styles, Palm's: Standard (its reading
weight), Bold (the interface's bold), and Large and Large Bold, which only
the interface's few large texts use ([Where each is used](#where-each-is-used));
none of the last two is offered for reading. Classic's, below. Thin's
metrics are the same, with its own pens ([Thin](#thin)).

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

## Thin

Thin is after the thin system font of Sony's high-resolution Clié
handhelds, a well-known look of the time, drawn fresh here. It keeps
Classic's metrics and Classic's skeletons (`tools/fonts/draw_glyphs.py`)
and strokes them with lighter pens.

**The source device's density.** The Clié's high-resolution screens were
320 x 320 (and 320 x 480 on the later fold-open models) on about the same
glass as Palm's 160 x 160, so about twice Palm's density. Where each
number came from:

- 320 x 480 on a 3.8 in diagonal for the PEG-NR70: Macworld's and
  Computerworld's reports of its launch. That is 577 px on the diagonal,
  about 152 pixels to the inch (computed here).
- "Over 150 dots per inch" for the 320 x 320 PEG-N710C: a hands-on review
  at the-gadgeteer.com, seen only as a search result's quotation; the page
  itself did not load. Its 320 px then span about 54 mm, near a Palm's
  57 mm.
- This panel's 219 ppi and the m500's 57 mm: [Why three times
  Palm](#why-three-times-palm).

So one Clié pixel is about 219 / 152 = 1.44 of this panel's, close to
the 1.5 a square 320 x 320 screen on Palm's glass would give.

**The font's metrics** are a belief, not a measurement: that Sony's
high-resolution system fonts kept Palm's metrics at twice the density (a
22 px line for the standard font) with 1 px strokes. The evidence is
indirect: a font utility's page (FontHack123, on palmdb.net) says Sony's
High Resolution Assist "makes non-HR-native applications draw using HR
fonts" but "does not make similar substitutions for font size functions",
so an old application measured its text with Palm's low-resolution fonts
and drew it with Sony's. That lays out only if the high-resolution fonts
were Palm's metrics doubled. The 1 px strokes are the owner's memory and
the font's reputation. No Sony font data or screenshot of it was opened.

Twice Palm at 1.44 panel pixels each is three times Palm here, so Thin's
metrics are Classic's: a 33 px line, capitals 21, x-height 15 and a 6 px
descender for Standard and Bold, and 42, 27, 21 and 8 for Large and Large
Bold. That is also why every screen fits in Thin without a change.

**The pens.**

| Style | Pen (across x down) | Why |
|---|---|---|
| Standard, Large | 2 x 2 | One Clié pixel is 1.44 here. 1 px strokes would be 0.7 of one, too faint to hold up through e-paper's fast refresh; 2 px is the nearest whole width. |
| Bold, Large Bold | 3 x 2 | Palm's bold doubled the verticals and kept the horizontals; two Clié pixels are 2.9 here. The horizontals stay at the regular 2, as Classic's bold keeps its at 3. |

No stroke is 1 px. **The counters** (the space inside and between
strokes) are 1.17 times Classic's, so a line of Thin is a little narrower
than Classic's (about 5% in Standard and Large, about 12% in the bold
styles) instead of a third narrower, as thinner stems alone would make
it; spacing after each glyph is Classic's 3 px. The dot of an i, a period
and the like is 2 x 2 in the regular styles and 3 x 3 in the bold.

The same skeletons serve: at a 2 px pen the rounded corners, the bowls of
a, e and s, and the diagonals read as Classic's do, a size lighter. A few
small marks were then touched up by hand in the grids (2026-12-01): the
cedilla under ç, Ç and the spacing cedilla is a thin hook instead of a
stroked blob; the ordinal ª in Standard and Bold has an open bowl and
1 px bars; and the dieresis in the bold styles has its two dots 2 px
apart instead of 1, so they do not read as a bar. The % sign and the
superscript figures were left as drawn. Two skeletons, the up and down arrows and the currency sign, were
kept inside their columns for the thin pen; Classic's grids are unchanged
by it.

## Compact

Compact was named Medium, then Mini, until 2026-12-01, renamed because it
is the small, compact font. A settings.txt from before says
`system-font: Medium` or `system-font: Mini`, which loads as Compact; the
settings record stores the font as a byte (2), so it is unchanged.

Compact is after the fonts of HandEra's 330, a Palm OS handheld of 2001
known for its higher-resolution screen and its choice of fonts, drawn
fresh here. The owner remembers them as "medium chunky but still thin
and small variants available".

**The source device's density.** The HandEra 330's screen was 240 x 320
pixels, 1.5 times Palm's density. Where each number came from:

- 240 x 320 on an active area of 2.2 x 2.9 in (55 x 73 mm): the
  specification in a review of the 330 at the-gadgeteer.com (2001). That
  is about 109 and 110 pixels to the inch (computed here).
- "a 1.5x higher density LCD screen" than Palm's: Wikipedia's HandEra
  article.
- That its built-in applications offered "8 different fonts": the same
  review. That they were Palm's four styles at two sizes (the regular
  ones at 1.5x and Palm's own at 1x, the "small variants") is a belief,
  not checked.
- This panel's 219 ppi: [Why three times Palm](#why-three-times-palm).

So one HandEra pixel is about 219 / 109.5 = 2.0 of this panel's, and
Compact is drawn on a grid of 2 x 2 blocks, each block one of the 330's
pixels: every stem, every edge, the line and the ascent fall on a block's
edge, and the host tests check that every block is all ink or all paper.

**The metrics are my choice**, in blocks (one block is 2 px):

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Standard | 30 px (15) | 24 (12) | 16 (8) | 12 (6) | 6 (3) | 2 x 2 (one block) |
| Bold | 30 px | 24 | 16 | 12 | 6 | 4 x 2 |
| Large | 38 px (19) | 30 (15) | 20 (10) | 14 (7) | 8 (4) | 2 x 2 |
| Large Bold | 38 px | 30 | 20 | 14 | 8 | 4 x 2 |

- **Smaller than Classic**, so more text fits: capitals of 8 blocks are a
  little larger than Palm's own 7 px font at the 330's 1.5x size,
  between the 330's small and regular fonts. A line of Compact Standard is
  about 20% narrower than Classic's, Large about 28%.
- **The capitals' middle is Classic's** (see Layout above): the ascent is
  chosen for it, which leaves 4 blocks above the capitals for accents.
- **A large x-height** (6 of 8 blocks; Classic's is 15 of 21) keeps small
  letters open at this size, as pixel fonts at low resolution do.

**The pens.** A regular stroke is one block, 2 px each way. The bold
styles are the regular widened by a block to the right, so verticals are
two blocks (4 px) and horizontals stay one, the way Palm's bold fonts were
made from the regular; a gap of one block between two strokes is kept
open, and the double quote is drawn bold by hand.

**Its own drawing.** Compact is not Classic with another pen. Its Standard
is drawn by hand, block by block, every character but the accented
letters (`tools/fonts/compact_hand.py`, 160 glyphs); the 53 accented
letters are composed from a base and one of seven accents drawn there
too. Its Large has the figures and about 60 characters drawn by hand and
takes the rest from the skeletons, stroked on the block grid. Compact's
grids in `fonts/compact/` are the source, as every family's are.

## The display digits

| Font | Line | Baseline | Figures | Stems | Where | Glyphs |
|---|---|---|---|---|---|---|
| Digits Large | 145 px | 116 | 87 px tall, 68 px apart | 15 x 12 | Clock's time, the sleep screen's day of the month, Set Time's fields, Timer's countdown | 16: the figures, `:`, `.`, `-`, `−`, space, the box |
| Digits Medium | 58 px | 47 | 36 px tall | 7 x 5 | Calc's display, Set Date's fields (with the months' names) | 100: printable ASCII, `×`, `÷`, `−`, `…`, the box |

They are the same skeletons as the text styles, drawn at those sizes with
heavier pens. Their line and baseline are the Inter Bold 120 and 48 px
fonts' they replace, so those screens keep their layout. Two sizes cover
every big number: the time's and the countdown's, and Calc's and the
date's. "am" and "pm" beside the time are in Bold.

## Where each is used

| Text | Drawn in |
|---|---|
| Title tab, dialog and alert titles, menu bar titles, the title row's picker and value, form labels ("Font:"), Tasks' headings, Preferences' index headings | The default font's Bold |
| Menu and popup items, picker values, command buttons, alert text, the keyboard's keys, Preferences' index names, Clock's date, Timer's captions, the build id, the device bar's time ("12:59" in Bold is wider than an 80 px slot) | The default font's Standard |
| Calc's keys, the question mark in alerts, the sleep screen's weekday | The default font's Large Bold (Bold on a key too narrow) |
| A memo's text, Memos' list, Tasks' list and a task's note | Memos' or Tasks' Font, Standard; its list numbers and priorities in that font's Bold |
| The launcher's labels | The launcher's Font (Display Options), Standard |
| Big numbers | Digits Large or Digits Medium (above) |

## Preferences > Text

One row, **Default font** (Classic, Thin or Compact, [above](#the-collection-and-the-default-font)),
and Default, which brings back Classic. Until 2026-12-01 the panel also
had Spacing, the launcher labels' letter spacing, which is now the
launcher's own ([launcher.md](launcher.md#display-options)), and Size,
Weight and Rendering, which chose among Inter's cuts and went with
Inter; stored settings that named them still load
([launcher.md](launcher.md#launcher-label-text)).

## The source: grids in `fonts/`

A folder a set: `fonts/classic/`, `fonts/thin/` and `fonts/compact/` each hold a family's
four styles, `standard.txt`, `bold.txt`, `large.txt` and `large-bold.txt`,
and `fonts/digits/` the display digits, `digits-medium.txt` and
`digits-large.txt`. Each file is a font's glyph grids. A header gives the
metrics, then each glyph is a block:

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
  be blank, unless the header says `spacing: both` (a font spaced on both
  sides of each glyph, as the Block and Nouveau drafts are, may have a
  `T` or a `/` whose ink fills its advance).
- Glyphs are in code order. `#` lines before the first glyph are comments.
- `kern U+XXXX U+YYYY n` lines among the header's set kerning pairs
  ([below](#kerning)).

**Editing a glyph.** Change its rows in the grid file, then

```
./scripts/generate_fonts.sh
```

which builds `tools/fonts/fontc.cpp` with the system compiler and writes
`src/ui/font_data.h`, which declares every font (a family's in
`ui::fonts::classic` or `ui::fonts::thin`, the digits in `ui::fonts`), and
one `src/ui/font_data_<set>.cpp` a folder. Commit the grids and the
generated files together. The compiler refuses a malformed grid with
the line it is on: a row of another width, a character other than `#` and
`.`, the wrong number of rows, ink in the last column, glyphs out of order
or repeated, a missing header value, or no fallback glyph. The host tests
run it with `--check`, which fails if the committed C++ is not what the
grids compile to, and check every glyph's height, baseline and width rules
on every family's compiled fonts, and that every family holds the same
characters. Adding a character is the same: a new block in code order in
each file that should have it, in every family.

**Adding a font** to the collection is a folder of the four files, a line in the
compiler's set list (`fontSets()` in `tools/fonts/fontc.cpp`), a value at
the end of `FontFamily` (`settings.h`, stored, so never reordered) with
its name (`fontFamilyName()`, and `fonts::kAppFontChoices`, the apps'
Font choices), and its fonts in `fonts.cpp`'s table. It is then offered
as the default font and as every app's Font. The host tests then check
it; to run every screen test in it too, give `test_ui` `--family <name>`
as `scripts/host_test.sh` does for Thin.

**The compiled form.** Each glyph is cropped to its ink and packed 1 bit a
pixel, MSB first, its rows with no padding between them; its advance is its
grid's width. `Surface::text` draws such a font as whole pixels of the ink
tone, in Mono and in Gray4 alike.

**How the first draft was drawn.** `tools/fonts/draw_glyphs.py` drew every
grid. Each glyph is a skeleton of stroke centre lines, set out against a
style's metrics, with corners rounded on the 3x grid, and stroked with the
style's pen; the same skeleton makes all four styles of Classic and Thin
and both digit sizes. For Compact it draws on the block grid (`grid=2`),
from the hand-drawn blocks in `tools/fonts/compact_hand.py` where they
exist and the skeletons where not. It is an authoring aid, not part of the build: the grids
are the source. It never overwrites a glyph already in a file unless told
to (`--redraw a,b,U+00E9`, with `--set thin` to touch one set only), so a
glyph edited by hand keeps the edit. `--preview out.png` draws a set's
glyphs at 4x. Nothing in it is traced from, or measured off, any other
font's glyphs; only the metrics follow published sizes.

**License.** The fonts, every family and the digits, are this project's
own work, under its MIT License (LICENSE); every grid file says so in its
header. No Palm, Sony or HandEra font data or screenshot of their fonts was
opened, traced or copied.

## Round 2's drafts

`fonts/drafts/` holds round 2's draft families, the basic set in
Standard only, each in a folder (`classic-v2`, `thin-v2`, `compact-v2`,
`block`, `nouveau`, each `standard.txt`), and `test-card.txt`, the Fonts
app's test card's glyphs. They compile like any other set, into
`ui::fonts::drafts` and `src/ui/font_data_drafts.cpp`, and are shown
only in the Fonts app ([fonts-app.md](fonts-app.md#round-2s-drafts)):
never in the collection, so no screen but Fonts draws in them, and the
host tests' glyph rules for the collection's fonts do not apply to
them. A draft's grid file is as it was drawn, with a fallback box added
where it had none; editing a draft is editing its file and running
`./scripts/generate_fonts.sh`.

## Kerning

A font may carry kerning pairs: `kern U+0041 U+0054 -2` in its header
draws a `T` after an `A` 2 px closer than the advance alone would. Only
Nouveau's draft has any (128 pairs). The compiler checks each (a whole
number from -127 to 127 and not 0, each pair once, both characters in the
font), sorts them and emits them as the font's `kerns`, `kernCount`
(`KernPair` in `font.h`: two 16-bit characters and a signed byte, 6 bytes
a pair).

Every way text is measured and drawn applies them the same: `Surface::text`
and `textWidth`, and the memo editor's wrapping, span widths and cursor
placing in `text.cpp`, so wrapping, centering and drawing always agree.
A pair is looked up by binary search on the two characters, between each
character and the one before it in the same line; tracking is added on
top. A font without pairs pays one test of `kernCount` a character, and
the collection's fonts have none.

**What it costs.** `./scripts/draw_bench.sh` times a 101-character line
in Nouveau with its pairs and with them off (the same font, no pairs), on
this host, built `-Os` as the firmware is (2026-12-01, one run; host times
are not device times, the ratios are what carry over):

| Ten lines | Kerned | Kerning off | Block, no pairs | Classic, no pairs |
|---|---|---|---|---|
| Drawn | 85.9 us | 77.2 us | 73.1 us | 73.4 us |
| Measured | 16.3 us | 6.3 us | 6.1 us | 7.8 us |
| Wrapped to 428 px (one) | 1.8 us | 0.7 us | 0.7 us | 0.9 us |

Drawing a kerned line takes about 11% longer, measuring it about two and
a half times as long, the lookup being most of a measure's work. A
screen of text is a few dozen lines, a few microseconds here, against a
panel refresh of hundreds of milliseconds, so kerning stays on for any
font that has pairs. The screens in the default font draw as fast as
before (the bench's memo and launcher times are within run-to-run
noise of the build without kerning).

## Seeing them

On the device, the Fonts app shows every font at the panel's pixels: each
glyph, one enlarged with its metrics, sample text and the sizes side by
side ([fonts-app.md](fonts-app.md)).

The host tests write the specimens: every glyph of each family's four
styles at the panel's pixels (`ui-mono-font-specimen-classic.png`,
`ui-mono-font-specimen-thin.png`, `ui-mono-font-specimen-compact.png`) and
the digits' (`ui-mono-font-specimen-digits.png`), and each font at 4x
(`ui-mono-font-specimen-<family>-<style>-4x.png`,
`ui-mono-font-specimen-digits-large-4x.png`), with Gray4 versions. They
also run every screen test again with Thin and with Compact as the
default font, and write those screens to `thin/` and `compact/` folders.
`ui-mono-memo-families.png` shows a memo with each font as the default,
`ui-mono-memo-families-own.png` with each as Memos' own and Classic the
default:

```
./scripts/host_test.sh dist/screens
```

## Flash

Classic and the digits take 65,954 bytes of the firmware (48,218 and
17,736), 1-bit bitmaps and their glyph tables. Thin adds 44,715: 30,875
of bitmaps, its lighter strokes packing a little smaller than Classic's,
and 13,840 of glyph tables and font records. The whole app grew 45,336
bytes with it, the rest being the code that chooses a family. Inter's
glyphs took 363,145 bytes. Compact adds 32,074: 18,234 of bitmaps,
smaller than the others' as its glyphs are, and the same 13,840 of glyph
tables; the app grew 32,268 bytes with it. (Thin's touched-up marks took
its bitmaps to 30,864.) Each set's share is the sum of its symbols'
sizes in `firmware.elf` (`xtensa-esp32s3-elf-nm -S`). Measured with `./scripts/build.sh` on
2026-12-01:

| Build | App flash (of 2,097,152) | Static RAM |
|---|---|---|
| Inter on every screen | 1,247,643 | 48,540 |
| The pixel fonts, Inter still in the source (the linker had already left it out) | 951,547 | 48,540 |
| Inter, the 4-bit format and the retired label options removed | 950,795 | 44,436 |
| Font families, the System font row and Thin | 996,131 | 44,524 |
| Compact, and the System font picker in each family's own font | 1,028,399 | 44,532 |
| Before round 2's drafts (the app as it had grown, sync included) | 1,648,602 | 68,588 |
| Round 2's five drafts, the test card and kerning | 1,671,126 | 68,668 |

The drafts and the test card's glyphs are 19,827 bytes of it (their
symbols in `ui::fonts::drafts`), Nouveau's 128 pairs 768 of those. The
rest is the Fonts app's new views and the kerning code. The 80 bytes of
RAM are the Fonts app's copy of a font with its pairs left out, for
"Kerning off".

The 4 KB of RAM the third step saved is the table the 4-bit text drawing
kept, a tone for each of 16 coverage levels over each of 256 tones. The
88 bytes of RAM the families add are the four styles in use, copies of the
chosen family's fonts (20 bytes each), and the family's byte. The app
slot is 2,097,152 bytes, so a family of this size is about 2% of it.
