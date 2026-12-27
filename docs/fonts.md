# Fonts

PxOS's text is drawn in a **collection of pixel fonts** made for this
panel: **Classic** (at three times Palm's density, the first), **Thin**
(Classic's metrics with lighter strokes), **Compact** (smaller, at
twice Palm's density) and **Block** (one 3 px pen, wide and square,
after what the HandEra 330's bold captured), and two sizes of display digits for the big
numbers, the same for every font. Beside them is **Glance**, smaller
still, for text meant to be glanced at, not read ([Glance](#glance)). They are 1 bit a pixel: no gray, no
anti-aliasing, every stem a whole number of pixels. There are no point
sizes: size is a choice of font, and Compact is the small one.

People choose a font, never a style. Each font has one reading weight
and a bold the interface uses for titles, labels and headings; the bold
is not offered for reading. The **default font**, chosen in
Preferences > Text, is the one the interface draws in. Memos and Tasks
each have a Font of their own, System or a font of the collection, and
the launcher's labels are always Compact ([Each app's font](#each-apps-font)).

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
offered. The fonts were still compiled as those four styles, and the
interface kept Large and Large Bold in a few places, until 2026-12-03.
Then the owner had those places "reformulated to use standard fonts"
and Large went: a font is now compiled as its Standard and its Bold
([The styles](#the-styles)).

## The collection and the default font

Palm users swapped the system's text fonts for other sets with
Fonts4OS5, a shareware utility. The owner: "I remember the clies famously
had a thin font, and then the Palms had a nice chunky one, and I mostly
used the Handera font (medium chunky but still thin and small variants
available) via Fonts4OS5", and "we should even have a fonts4OS4 style
configuration in preferences". So there are four fonts, and
**Preferences > Text > Default font** picks the interface's:

| Font | What it looks like | Metrics | Stems, regular / bold |
|---|---|---|---|
| Classic | Palm's chunky system font, tripled | Palm's, tripled (below) | 3 / 5 px across |
| Thin | Lighter: thin strokes, a little narrower | Classic's | 2 / 3 px across |
| Compact | Smaller and chunky, Palm's density doubled; more text fits | Palm's, doubled (below) | 2 / 3 px across |
| Block | Built, not written: square and wide, sturdy without being dark; sets about 6% wider than Classic | Classic's, with an x-height of 16 ([Block](#block)) | 3 / 5 px across |

- **Every interface role keeps its weight** ([Where each is
  used](#where-each-is-used)): the default font decides which drawing
  of it it gets.
- **The picker shows each font in itself.** The Default font popup
  draws each font's name in that font, as a font menu does, and is as
  wide as the widest of them.
- **The change is at once.** Choosing a font in the popup redraws the
  Text panel and every screen after it in that font; the popup closes
  with the usual fast refresh. Default on the Text panel brings back
  Classic. An app whose Font is System follows it.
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
  the default font's styles in use, `fonts::kStandard` and `kBold`.
  Each is a copy of that font's compiled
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
  (`fonts::kAppFontChoices`, `fontFamilyName()`). A redrawn font
  replaces its cousin's grids; a new one joins as a `FontFamily` value at
  the end, an entry and a name. The stored choices are places in that
  order, so they stay. Compact v2 was the first (2026-12-02): its Standard and Bold
  replaced the grids in `fonts/compact/`, so its entry did not change.
  A font also gives its line for layout in its entry ([layout.md](layout.md#a-new-font)).
  Classic v2 was the second (2026-12-03), the same way, in
  `fonts/classic/` ([Classic v2](#classic-v2)), and Thin v2 the third,
  in `fonts/thin/` ([Thin v2](#thin-v2)). Block joined the same day as
  the fourth font, the first new one: `FontFamily::Block`, stored as 3,
  after the places Classic, Thin and Compact keep ([Block](#block)).
- **Layout.** Thin has Classic's metrics, so every screen keeps its places
  in both. Compact's are smaller. Every screen places its text by its
  top, so in Compact the same text starts in the same place, smaller and
  shorter: its capitals' middle is 11 px below a text's top, Classic's
  16.5, so Compact's text sits about 5 px higher in a row. Until
  2026-12-02 round 1's Compact (a 30 px line) set its ascent to put that
  middle at 16; Compact v2 keeps Palm's doubled metrics instead. Nothing
  clips or overlaps, and the title band stays put
  (the host tests run every screen with Compact the default font). The
  rows keep their heights in Compact too, a decision: the memo rows'
  dotted rules, the line-refresh bands (56 px) and the list rows all stay
  as they are, and Compact's gain is a line holding about half as much
  text again. Tightening the rows for Compact is later work. Block has
  Classic's line, baseline and capitals, so its text sits where
  Classic's does; it is wider, and Sync's sentence, turned, may take a
  fourth line where Wi-Fi… would be when that button is not shown. (The
  sleep screen also split its last line in Block until 2026-12-03, when
  its fonts became fixed, Classic and Compact, whatever the default.) Nothing else clips or overlaps (the host tests run every
  screen with Block the default font too).

## Each app's font

An app that shows text to read has a **Font** of its own in its own
options, as Palm's Memo Pad had: **System**, the first choice, then
each font of the collection, Classic, Thin, Compact and Block. System follows
the default font, and choosing it is how an app's font is set back. The
owner, 2026-12-04: "we should make one of the options 'system' which
means just take the systems default." Until then System was named
Default.

| App | Where | What it sets |
|---|---|---|
| Memos | Options > Preferences… > Font | The memo text and the list's titles; the list's numbers in the font's bold |
| Tasks | Options > Preferences… > Font | The descriptions, the dates, a task's note; the priorities in the font's bold |

- **An app's font is used throughout.** The app lays out for its font's
  line ([layout.md](layout.md)), its title row (and the menu bar in its
  place) and Tasks' headings draw in the font's bold, and its buttons,
  menus, popups and dialogs draw in the font and lay out for its line
  (owner, 2026-12-04: an app "should by default use it's font preference
  throughout"). The keyboard stays in the default font, and the floating
  bar's labels in Compact (the device bar stayed in the default font until
  it went).
  Until round 1 of 2026-12-04 every font kept the layout Standard had
  (52 px between a memo's lines, 62 px list rows); until round 2 the
  dialogs and buttons stayed in the default font.
- **The launcher's labels are always Compact.** Its Display Options had a
  Font from 2026-12-01 to 2026-12-04; it is retired
  ([launcher.md](launcher.md#display-options)).
- **The picker shows each in itself:** System in the default font, each
  font in that font, as the Default font picker does.
- **Stored** as each app's preferences ([launcher.md](launcher.md#app-preferences)):
  the choice's place, 0 for System, then 1, 2, 3 and 4 for Classic, Thin,
  Compact and Block, and `memos-font: Compact` and `tasks-font: System`
  lines in a snapshot's settings.txt.
- **Older choices load as System.** Memos' and Tasks' records are
  version 3. Version 2 (2026-12-01) stored Palm's four styles, Standard,
  Bold, Large and Large Bold; version 1 (until 2026-12-01) Small, Medium
  or Large, three sizes of Inter. A record of either loads its Font as
  System and keeps its other preferences, and a settings.txt naming any
  of those words, or "Default", System's name before 2026-12-04, does the
  same (`upgradeFontPref()` and `kOldFontWords`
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

Each font is compiled as two styles: Standard (its reading weight) and
Bold (the interface's bold). Classic's, below. Thin's metrics are the
same, with its own pens ([Thin](#thin)).

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Standard | 33 px | 27 | 21 | 15 | 6 | 3 x 3 |
| Bold | 33 px | 27 | 21 | 15 | 6 | 5 x 3 |

Until 2026-12-03 each font also had Palm's **Large** and **Large Bold**
(a 42 px line, baseline 33, capitals 27, x-height 21; Palm's largeFont,
a 14 px line, tripled), for Calc's keys, an alert's question mark and the
sleep screen's date. The owner judged that every place using them "can be
reformulated to use standard fonts", and they were dropped: those places
draw in Standard and Bold now ([Where each is used](#where-each-is-used)),
the question mark is drawn, and big numbers have the display digits. The
grids (`large.txt`, `large-bold.txt`) went with them. A stored setting or
state that named a Large style loads as the font's Standard, or its Bold
where that was the role (Memos' and Tasks' Font: System, as below; the
Fonts app's place: Large as Standard, Large Bold as Bold).

- **Standard** is Palm's stdFont tripled: an 11 px line, capitals 7,
  x-height 5, 1 px stems. Ascenders (b, d, h, k, l) reach the cap height,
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
- **A Latin letter they lack,** such as the ő in "Erdős", draws as the
  letter it is built on with a 1 px mark under it: an o, marked, so the
  word reads and the change shows. It is measured and kerned as that
  letter. See [Letters the fonts lack](#letters-the-fonts-lack).
- **Anything else** draws as an empty box, Palm's missing-character glyph
  (U+FFFD in the files), and is measured as one, so the editor's caret
  stays where the text is drawn: Chinese, emoji, symbols, and the
  ligatures such as "ĳ".

## Classic v2

Classic's Standard and Bold are round 2's Classic v2, since 2026-12-03
([font-principles.md](font-principles.md#classic)). The
metrics are round 1's, so no screen moves. Letters are 1 px wider inside
than round 1's, so a line of Standard is about 7% wider, and a line of
Bold a little narrower than round 1's Bold.

**The kit** (principle 8). Stems 3 px, bars 3 rows, 3 px of space after
every glyph. Round corners take the o's chamfer (outer steps of 3, 2 and
1 px, one inner pixel); full-height round capitals a larger round.
Diagonals have two slopes: 1 px across every 2 rows with 3 px rows, or
1 px every row with 4 px rows (the 45° stroke gets its extra pixel). Dots
are 4 x 4 with their corners cut. No overshoot.

- **Accents** are 4 rows tall with 2 rows of paper under them, as i's dot
  is: over a capital in the line's top 4 rows, over a small letter where
  i's dot is, each centered on its letter's ink. Acute and grave are a 1:1
  stroke of 4 px rows; circumflex and caron an arch, 1:1 with 3 px rows on
  a 2 px gap; the dieresis two dots 3 px apart; the tilde a wave 13 px
  wide. The ring is an 8 x 9 o in rows 1 to 9 over a small letter; on Å
  its lower half is the A's own top. The cedilla is a stem that turns left
  at 1:1, under the letter's middle. Over i and I the accents are
  narrowed to the letter (the owner chose this over kerning, 2026-12-03):
  acute and grave one 1:2 step of 3 px rows, 4 px wide; the circumflex an
  arch of 2 px rows; the dieresis two 2 x 3 dots 2 px apart. So ì and í
  are 1 px wider than i, î and ï 3 px.
- **Bold** is the regular with every row 2 px wider to the right: stems
  5 px, bars still 3 rows, each glyph 2 px wider. A 1 px opening this
  leaves (a bowl's inner corner, a wedge's tip) is filled. Where widening
  would close what must stay open, the glyph is built otherwise:
  separate marks (quotes, guillemets, £, ¤) widen away from each other;
  N, K and k thicken their stems in place, so the diagonal keeps its
  wedge; M, W and w are made bold by halves and mirrored; the small
  marks (ª, º, °, superscripts, fractions) are 1 px wider, not 2, so their
  3 px counters keep 2; ©, ®, %, &, *, ¶, @, ß, ™, the ellipsis and ø are
  drawn for it. Bold's accents are the same shapes, each stroke 2 px wider
  and outward (6 x 4 dots, a 16 px tilde, a 10 px ring with 4 px sides).
- **Departures.** The slash of Ø and ø leaves 1 px wedge tips where it
  meets the ring; the fractions set their figures side by side with a 1:2
  slash between, 29 px wide (32 in Bold), since the cap height has no
  room to stack them; @ in Bold keeps its 3 px ring around a 5 px a.

`tools/fonts/classic_v2.py` drew every glyph the basic set lacked, the
accented letters and the Bold, and never overwrites a glyph already in a
grid; the grids in `fonts/classic/` are the source. Its `--check` lists
the bold glyphs whose openings narrowed, for review.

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
descender. That is also why every screen fits in Thin without a change.

**The pens.**

| Style | Pen (across x down) | Why |
|---|---|---|
| Standard | 2 x 2 | One Clié pixel is 1.44 here. 1 px strokes would be 0.7 of one, too faint to hold up through e-paper's fast refresh; 2 px is the nearest whole width. |
| Bold | 3 x 2 | Palm's bold doubled the verticals and kept the horizontals; two Clié pixels are 2.9 here. The horizontals stay at the regular 2, as Classic's bold keeps its at 3. |

No stroke is 1 px. **The counters** (the space inside and between
strokes) are 1.17 times Classic's, so a line of Thin is a little narrower
than Classic's (about 5% in Standard, about 12% in Bold) instead of a third narrower, as thinner stems alone would make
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
by it. That was round 1; Thin's Standard and Bold are now Thin v2 (below).

### Thin v2

Thin's Standard and Bold are round 2's Thin v2, since 2026-12-03
([font-principles.md](font-principles.md#thin)). The draft kept round 1's counters, already as open as
Classic v2's, and redrew the glyphs with diagonals and the cap-height
bowls, so a line of Thin sets as wide as before and no screen moves.

**The kit.** Stems 2 px, bars 2 rows, 3 px after every glyph. Bowls step
2, 1, 0 at the x-height and 3, 2, 1, 0 at the cap height. Diagonals at
1:1 with 3 px rows, or 1:2 and 1:3 with 2 px rows. Dots 2 x 2. No
overshoot.

- **Accents** are Classic v2's, each stroke a pixel thinner, in the same
  places: 4 rows tall at most, ending on row 3 over a capital and on
  row 9, the bottom of i's dot, over a small letter, centered on the
  letter. Acute and grave are 1:1 with 3 px rows; circumflex and caron an
  arch on a 2 px gap; the dieresis two 2 x 2 dots 3 px apart, i's dot's
  rows; the tilde 11 px wide; the ring a 6 x 7 o, on Å resting on the
  A's top; the cedilla a stem turning left at 1:1. Over i and I they are
  narrowed to the letter, as Classic's are: acute and grave one 1:2 step
  of 2 px rows, so ì and í are 1 px wider than i, and î and ï 4 px.
- **Bold** is round 1's weight, 3 px stems: the regular with every row
  1 px wider to the right, a 1 px opening this leaves filled, and Classic
  v2's rules where that would close what must stay open: separate marks
  widen apart (quotes, guillemets, ordinals, superscripts, ¶, £, ¤);
  N, K and k thicken their stems in place; M, W and w are made bold by
  halves and mirrored (theirs mirror about the line between two middle
  columns); ©, ®, %, ™, ß, the ellipsis, the fractions, Ø and ø are
  built for it. Bold's accents are the regular's a pixel heavier.

`tools/fonts/thin_v2.py` drew them. It is built on `classic_v2.py`'s
helpers, the two fonts sharing their metrics, and like it never
overwrites a glyph already in a grid.

## Block

Block is the fourth font, after what the HandEra 330's bold system font
captured, drawn fresh on this panel ([font-principles.md](font-principles.md#block)).
It was round 2's Block draft, the basic set, until 2026-12-03, when it
was drawn in full and joined the collection.

**The metrics** are Classic's line, baseline and capitals, with an
x-height of 16 (rows 11 to 26), a row taller than Classic's. Ascenders
stand at the cap height. It is spaced on both sides of each glyph
(`spacing: both`), 2 px each side, 1 px beside an open or slanting side.
A line of Standard sets about 4% wider than Classic's in a pangram, and
more in some sentences (about 10% in "Press the power button to wake.").

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Standard | 33 px | 27 | 21 | 16 | 6 | 3 x 3 |
| Bold | 33 px | 27 | 21 | 16 | 6 | 5 x 3 |

**The kit** (principle 8). One 3 px pen both ways; one small round on
the outside of each turn, 3 px off its first row and 1 px off the next
two; square insides, square ends and solid joins. Diagonals only where a
letter is one, at 1:3 and 1:2 with 3 px rows or 1:1 with 4 px rows, so
`m` and `w` are stems on a bar. Dots are 3 x 3. Small marks (rings,
superscripts, fractions, ordinals, ©, ®, ™, @ and %) drop to a 2 px pen.
The `a` is two-storey, its roof 2 px shorter than its bowl (the owner's,
2026-12-01). No overshoot.

- **Accents** end where Classic's and Thin's do, with 2 rows of paper
  under them: over a capital on row 3 of the line, over a small letter on
  i's dot's last row (row 8). Acute and grave are a 1:1 stroke of 4 px
  rows, 4 rows tall; the circumflex two of them meeting; the tilde a wave
  of 2-row bars, 4 rows tall; the dieresis two of Block's 3 x 3 dots, 3 px
  apart. The ring is the small pen's 7 x 7 o, over a small letter in rows 2
  to 8, and on Å sitting on the apex, its bottom row the apex's top. The
  cedilla is j's tail, small, under the letter's middle. Over i and I the
  accents are narrowed to the letter (the owner's choice over kerning,
  2026-12-03): acute and grave one 1:2 step of 3 px rows, the circumflex
  and dieresis in the small marks' 2 px pen, so ì and í are 1 px wider
  than i, î and ï 3 px.
- **Bold** has Classic's Bold's pen, 5 px across and 3 down, and keeps
  every counter as Classic's Bold does: each vertical stroke is 2 px
  wider, so a glyph grows 2 px for each stem in it (an `o` 4, an `m` 6),
  and its small rounds grow with the pen, 5 px off a turn's first row. A
  diagonal's steps are 2 px wider; a glyph of diagonals alone (A, V, X,
  Y, v, x, y, ^, ×) grows outward from its middle, so its wedges keep
  their openings. The small marks' 2 px pen becomes 3. Drawn by hand:
  the `a`'s roof (kept 2 px shorter than the bowl), Æ and the curly quotes
  in pairs. Bold's accents are the same rule applied to the kit's parts.
- **Figures have their own widths**, as the letters do, in Standard and
  Bold: the owner's, 2026-12-03, Block being "block-y, not monospaced".
  Each takes its shape's width and the letters' side bearings, 2 px, 1 px
  beside an open side, so 1 (Standard 9 px, Bold 11) and 7 (15, 17) are
  narrower than the rest (17, 21). The other fonts keep one width for
  their figures.
- **Numbers that change in place keep still.** The launcher's bar's
  time (Compact's Bold), as the device bar's clock and the launcher's
  title tab did, sets its figures in
  cells as wide as the widest figure, each centered in its cell
  (`Surface::textFigures`), so in Block "1:11" and "8:08" take the same
  room and nothing beside them moves from minute to minute. In a font
  whose figures are one width this draws exactly as plain text: Classic,
  Thin and Compact draw as before. Numbers that change only as a whole
  screen changes (a task's date, a memo's number, Sync's counts at the
  end of a sync, a left-aligned value) are set as plain text.
- **No Large styles.** When Block joined, its Large and Large Bold were
  Classic's, a stand-in until the interface stopped using Large; Large was
  dropped from every font the same day ([The styles](#the-styles)).
- **Departures.** Q's tail ends on the baseline (the draft's dipped a row
  below it); Ø and ø's 1:2 slash leaves 1 px wedge tips where it meets
  the ring; the fractions set their figures side by side with a 1:3 slash
  between, since the cap height has no room to stack them.

`tools/fonts/block.py` drew every glyph the basic set lacked, the
accented letters and the Bold, and never overwrites a glyph already in a
grid; the grids in `fonts/block/` are the source (`--redraw <chars>`
rebuilds some, `--redraw-bold` the whole Bold, `--check` lists 1 px
openings for review). `fonts/block/` holds `standard.txt` and `bold.txt`
only; the compiler's set for it has those two styles.

## Compact

Compact was named Medium, then Mini, until 2026-12-01, renamed because it
is the small, compact font. A settings.txt from before says
`system-font: Medium` or `system-font: Mini`, which loads as Compact; the
settings record stores the font as a byte (2), so it is unchanged.

Compact is "2 px wide, about 2/3 the scale of Classic" (the owner,
2026-12-01, [font-principles.md](font-principles.md#compact)): small and
chunky like Classic, refined on its own grid, not a literal scale-down.
Its Standard and Bold are round 2's Compact v2, since 2026-12-02.

**The metrics** are Palm's doubled, the density Palm OS 5 drew at: two
thirds of Classic's Palm tripled.

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Standard | 22 px | 18 | 14 | 10 | 4 | 2 x 2 |
| Bold | 22 px | 18 | 14 | 10 | 4 | 3 x 2 |

- A line of Compact Standard is about a third narrower than Classic's.
- The ascent leaves 4 rows over the capitals for their accents.

**The kit** (principle 8). Stems 2 px, bars 2 rows, 2 px of space after
every glyph. Every round corner is one 1 px step on the outside, the
inside left square. Diagonals have two slopes: 1 px across every 2 rows
with 2 px rows (V, N, M, W, X, Y, v, x, /, <), or 1 px every row with 3 px
rows (K, k, Z, z, 2, the arrows' heads, ×). Dots are 2 x 2. No overshoot.

- **Accents** are 2 rows tall with 2 rows of paper under them: over a
  capital in the line's top 2 rows, over a small letter where i's dot is,
  each centered on its letter's ink. Acute and grave are a 1:1 stroke of
  3 px rows; circumflex and caron an arch, the o's corner on a 2 px gap;
  the dieresis two dots 2 px apart; the tilde a wave 9 px wide (so ñ, ã
  and õ are 1 px wider than n, a and o). The ring is a 6 x 6 o, over a
  small letter in the line's top 6 rows; on Å its lower half is the A's
  own top. The cedilla is j's tail, under the letter's middle. ì, í, î and
  ï are a dotless i with the accent over it. Over i, acute and grave are
  narrowed to one 1:1 step of 2 px rows (the owner's choice over kerning,
  2026-12-03), so ì and í are 1 px wider than i; the circumflex and
  dieresis are as narrow as they can be and still read, so î and ï are as
  wide as them. Compact's I is as wide as its accents.
- **Bold** is the regular with every row 1 px wider to the right: stems
  3 px, bars still 2 rows, each glyph 1 px wider. Where that would close a
  2 px opening to 1 px (the double quote, ©, ®, ß, $, the ordinals, ¤,
  …) the glyph is drawn so the stroke widens away from the opening, or by
  hand. The 1 px gaps left are the tips of wedges (V, X, Y, v, x, ×).
  Bold's accents are the same shapes a pixel heavier: dots 3 x 2, a 10 px
  tilde, an 8 px ring.
- **Departures.** ø and Ø's slash crosses a counter only 4 and 6 px wide,
  so it leaves 1 px gaps beside it for two rows at a time; ð is drawn as
  d with a bar; the fractions ¼, ½ and ¾ set their figures side by side
  with a 1:2 slash between, 20 px wide, since the cap height has no room
  to stack them.

`tools/fonts/compact_v2.py` drew every glyph the basic set lacked, the
accented letters and the Bold, and never overwrites a glyph already in a
grid; the grids in `fonts/compact/` are the source.

**The reading pass** (Standard, 2026-12-13). Compact Standard was
redrawn in places for reading in Books and Memos, over six rounds of
proposals set as Books sets them. 47 glyphs changed. Bold followed
the same day: the same 47, built from the new Standard by Bold's rule
below, with w drawn by hand (three 3 px strokes, 15 px wide) and the curly
quotes widened away from their 1 px gap.

- **Ends that point.** A 1 px step at the end of a stroke read as a point
  at this size. A round letter's end now follows its O (or o, or 0) down
  to 4 px from the top line or the baseline and stops square, 2 px deep:
  C, G, 2, 3, 5 and ?. 6's bar stops 1 px short of the right edge. S and
  $ keep open ends, 1 px shorter than before.
- **c, a and s** go boxier: the outer corners lose one pixel, not three,
  and the ends turn down in a 2 x 2 block. e's end is 1 px shorter.
- **Single letters.** f bends square and its bar runs 2 px left of the stem
  and 3 right (9 px wide); t's bar is 6 px, 2 either side (8 px wide); r is
  a flat arm with its top left corner cut (7 px wide); l has a short
  foot; w is 12 px on the 2 px grid; y's bowl closes 1 px above the
  baseline; Q's tail sits in its corner; 1's flag loses its tip.
- **Punctuation.** Parentheses, brackets and slashes run 1 px above the
  capitals and 1 px below the baseline, and the parentheses curve in two
  1 px steps at each end. The hyphen sits 1 px above the middle of the
  x-height, toward the capitals'. The colon's dots sit halfway up
  the figures (rows 8-9 and 14-15), and the semicolon's on the same rows.
  The double curly quotes are two single quotes 1 px apart. The em
  dash is 12 px, M's width, with 2 px of paper on its left and 4 on its
  right, so 4 on each side in a line (2026-12-14: it had sat as tight as
  a letter). The en dash is 7 px.
- The accented letters on a changed base (Ç, ç, à-å, è-ë, ý, ÿ) take the
  new base and keep their accents.

**Kerning** (Standard and Bold, 2026-12-13). Compact is the one font in
the collection with kerning pairs, 117 in each style, the same in both.
The t first went 1 px wider: the reading pass had left its bar 1 px from
the next letter, where every other lowercase pair has 2, and th read as
one shape. Then the pairs close up paper that overhanging letters leave:
T before a lowercase letter, . or , -2; Yd Ye Yg Yo Yq -1; V and Y before
. and , -2; F and P before . and , -3; LT LV LY -2; r, f and v before .
and , -1; the hyphen beside T or Y -3, 7 or 1 -2, and I, V or X -1, on
either side; and every letter and figure before j, whose hook reaches 3
px left of its stem and so left 5 px of paper, -3 (g, j and y, whose own
descenders meet the hook, -1), for 2 px, as between other letters
(2026-12-14, "Project"). Each was set by the narrowest paper between the two letters on
any row they share, which is 2 px for most lowercase pairs.

**Round 1** (Standard and Bold until 2026-12-02, and Large and Large
Bold until they were dropped on 2026-12-03) was after the fonts of HandEra's 330, a Palm OS handheld of
2001 known for its higher-resolution screen and its choice of fonts,
drawn fresh here. The owner remembers them as "medium chunky but still
thin and small variants available". The 330's screen was 240 x 320
pixels, about 110 to the inch ("a 1.5x higher density LCD screen" than
Palm's, Wikipedia's HandEra article; 2.2 x 2.9 in, a review at
the-gadgeteer.com, 2001), so one HandEra pixel is about two of this
panel's, and round 1 is drawn on a grid of 2 x 2 blocks, each block one
of the 330's pixels: every stem, every edge, the line and the ascent
fall on a block's edge. Its bold styles were the
regular widened by a block to the right, so verticals were two blocks
(4 px). Its glyphs were drawn by hand, block by block
(`tools/fonts/compact_hand.py`), the rest from the skeletons stroked on
the block grid.

## The display digits

| Font | Line | Baseline | Figures | Stems | Where | Glyphs |
|---|---|---|---|---|---|---|
| Digits Large | 145 px | 116 | 87 px tall, 68 px apart | 15 x 12 | Clock's time, Set Time's fields, Timer's countdown | 16: the figures, `:`, `.`, `-`, `−`, space, the box |
| Digits Medium | 58 px | 47 | 36 px tall | 7 x 5 | Calc's display, Set Date's fields (with the months' names) | 100: printable ASCII, `×`, `÷`, `−`, `…`, the box |

They are the same skeletons as the text styles, drawn at those sizes with
heavier pens. Their line and baseline are the Inter Bold 120 and 48 px
fonts' they replace, so those screens keep their layout. Two sizes cover
every big number: the time's and the countdown's, and Calc's and the
date's. "am" and "pm" beside the time are in Bold.

## Glance

Glance is for text meant to be glanced at, not read outright: a reminder
of what was read, or an invitation to tap. The owner, 2026-12-11: "it's
almost for text that you'd not suppose to read outright, but is supposed
to invite you to tap, or to remind you what you already read." Its first
use is the titles in Datebook's week bars ([datebook.md](datebook.md#the-week-and-month-views)).
It is not a font of the collection: never the System font, never a choice
in Preferences > Text or an app's Font, and not in the Fonts app.

| Style | Line | Baseline from the line's top | Capitals | x-height | Descender | Stems (across x down) |
|---|---|---|---|---|---|---|
| Glance | 16 px | 13 | 10 | 7 | 3 | 1 x 1 |

- **The metrics** are Palm's stdFont at 1.5 times (an 11 px line, capitals
  7, x-height 5), rounded: half of Classic's Palm x 3, three quarters of
  Compact's Palm x 2. Ascenders stand at the cap height, as Compact's do;
  i's and j's dots rise 1 px over it, to keep 2 rows of dot over 2 of
  paper. The line has 3 rows over the capitals.
- **One style.** It was drawn in two weights to compare, 1 px stems and
  2 px, in Figma rounds of 2026-12-11 and 12; the owner chose the 1 px.
- **A limited set:** a to z, A to Z, 0 to 9, space and `. , : ' - / & ( )`,
  73 glyphs with the box. An accented Latin letter draws as its base
  letter, marked ([Letters the fonts lack](#letters-the-fonts-lack)), and
  anything else as the box.
- **The kit** (principle 8). A 1 px pen both ways and 1 px of paper after
  every glyph. A round corner loses its one corner pixel, the inside left
  square. Diagonals step 1 px every 2 rows in 1 px rows (V, W, M, N, X,
  Y, v, x, /, 4, 7), or 1 px every row in 1 px rows where a letter needs
  it (M, W, z, 2, &, Q's tail); K and k step as V does, so they are no
  darker than the stems.
  Dots are 2 x 2 standing alone and as wide as the stem over i and j.
  Counters are 3 px across at least. Figures are one width (6 px). No
  overshoot.
- **Departures**, the owner's from the rounds: the colon's dots are
  centred on the figures, as a clock's time has them; the parentheses
  and the slash reach 1 px over the capitals and 1 px under the baseline;
  l has a foot, its last row 1 px to the right, so it does not crowd
  what follows; m's top has a 1 px notch over its middle stem; x and k
  step 2, 1, 1, 1, 2 rows, the x-height being too short for even steps.

Its grid is `fonts/glance/glance.txt`, the source, edited by hand; the
compiler puts it in `ui::fonts::kGlance` and `src/ui/font_data_glance.cpp`.
The drawing tool of the rounds, and the 2 px weight, stay on the probe
branch they were drawn on and are not in the tree. The host tests check
its metrics, its set and the rules every font keeps, and write its
specimen (`ui-mono-font-specimen-glance.png`, and `-4x`).

## Letters the fonts lack

The four fonts hold 215 glyphs: ASCII, Latin-1 and a few marks. A book or
a memo can hold letters past that, such as "ő" in "Erdős", "ł" in "Łódź"
or "ğ" in "Doğan". Each such letter draws as the letter it is built on,
with a mark under it to say a letter was swapped. Since 2026-12-14; before,
it drew as the empty box.

- **Which letters.** Latin-1's letters (for Glance, which lacks them),
  Latin Extended-A and -B (U+0100 to U+024F) and Latin Extended Additional
  (U+1E00 to U+1EFF). `tools/fonts/base_letters.py` writes the table,
  `src/ui/base_letters_data.h`, from Unicode's canonical decompositions:
  each letter's first character, one step. The firmware follows the steps
  until it reaches a letter the font has, so "ǖ" draws as the font's "ü"
  and "ễ" as its "ê", keeping what accent it can. Run the script after
  editing it. The host tests run it with `--check`.
- **By hand,** for letters with no decomposition but a plain base: Ø ø (O,
  o), Đ đ (D, d), Ħ ħ (H, h), ı (i), ȷ (j), Ŀ ŀ and Ł ł (L, l), Ŧ ŧ (T, t),
  ſ (s), ƀ (b), Ƶ ƶ (Z, z) and Ǥ ǥ (G, g). Ŀ and ſ have compatibility
  decompositions, listed here since their base is plain.
- **Left as the box:** the ligatures with compatibility decompositions
  (Ĳ ĳ, Ǆ ǅ ǆ, Ǉ to ǌ, Ǳ ǲ ǳ, ŉ). Each would draw as two letters, and text
  is measured and drawn one character to one glyph. Letters with no plain
  base (ŋ, ĸ, ə, ẞ and the like) are the box too.
- **The table** is two runs of 16-bit entries, 0 where a character has
  none: 626 entries, 1252 bytes in flash, for 517 letters. A lookup is an
  index, and only a character the font lacks looks there.
- **The mark** is 1 px tall, one blank row under the baseline (the row at
  `ascent + 1` of the line: row 20 of Compact's 22, row 29 of Classic's
  33), across the letter's ink, not its advance. So marks under two
  letters side by side stay apart, and a mark under one letter is not an
  underline of a word. It is the text's tone, in every font and style,
  and at twice the size in `Surface::textTwice`.
- **Descenders.** A descender in the mark's row parts the mark around it,
  with a blank pixel on every side, as a browser's underline skips ink:
  Classic's "g" keeps a mark left of its stem, "p" one right of its stem.
  Where a descender leaves no room for 2 px of mark, the mark crosses it
  across the letter's ink: Compact's "g", "j" and "y", whose descenders
  fill the 4 rows under the baseline.
- **Measuring.** `shownGlyph()` (`font.h`) gives the glyph, the character
  it stands for, and whether it is marked. `drawnGlyph()` and so every
  measure (`Surface::textWidth`, `textSpanWidth`, `wrapText`, the Reader's
  layout, the editor's caret) take the base letter's advance, and
  `kerning()` looks a substitute up as its base letter, so "Tő" kerns as
  "To" in Compact.
- **Not marked:** the first letter of a card app's name on its icon
  (`icons.cpp`) draws as its base letter, with no mark, and the splash
  screen's text never holds such letters. A combining accent after a
  letter (text in decomposed form, "o" then U+030B) is not handled: the
  accent draws as the box after the letter.
- **Renders:** `ui-mono-substitute-letters.png` (each family's Standard
  and Bold), `-3x.png` (Compact's and Classic's, at 3x), and
  `ui-mono-memo-substitute-letters.png` in each family's folder.

## Where each is used

| Text | Drawn in |
|---|---|
| Title tab, dialog and alert titles, menu bar titles, the title row's picker and value, form labels ("Font:"), Tasks' headings, Preferences' first screen headings | The screen's font's Bold: Memos' and Tasks' own Font, else the default font |
| Menu and popup items, picker values, command buttons, alert text, Preferences' first screen's rows, Clock's date, Timer's captions, the build id | The screen's font's Standard |
| The keyboard's keys (and the device bar's time until it went: "12:59" in Bold is wider than an 80 px slot) | The default font's Standard |
| The launcher's labels, the floating bar's labels | Compact's Standard, whatever the default font is |
| Calc's keys and its pending operation, Sync's button | The default font's Bold (Large Bold until 2026-12-03) |
| The sleep screen's date, or "Asleep" | Classic Standard, whatever the default font is ([power.md](power.md)) |
| The rest of the sleep screen | Compact Standard, whatever the default font is |
| An alert's question mark or exclamation mark | Drawn, 6 px strokes in a circle, the same in every font (`chrome::alertMark`) |
| A memo's text, Memos' list, Tasks' list and a task's note | Memos' or Tasks' Font, Standard; its list numbers and priorities in that font's Bold |
| The launcher's labels | The launcher's Font (Display Options, Compact at first), Standard |
| Big numbers | Digits Large or Digits Medium (above) |
| The titles in Datebook's week bars | Glance, whatever the default font or Datebook's Font is |

## Preferences > Text

One row, **Default font** (Classic, Thin, Compact or Block, [above](#the-collection-and-the-default-font)),
and Default, which brings back Classic. Until 2026-12-01 the panel also
had Spacing, the launcher labels' letter spacing, which is now the
launcher's own ([launcher.md](launcher.md#display-options)), and Size,
Weight and Rendering, which chose among Inter's cuts and went with
Inter; stored settings that named them still load
([launcher.md](launcher.md#launcher-label-text)).

## The source: grids in `fonts/`

A folder a set: `fonts/classic/`, `fonts/thin/`, `fonts/compact/` and `fonts/block/` each hold a
family's two styles, `standard.txt` and `bold.txt`,
and `fonts/digits/` the display digits, `digits-medium.txt` and
`digits-large.txt`, and `fonts/glance/` [Glance](#glance), `glance.txt`. Each file is a font's glyph grids. A header gives the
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
  sides of each glyph, as Block and the Nouveau draft are, may have a
  `T` or a `/` whose ink fills its advance).
- Glyphs are in code order. `#` lines before the first glyph are comments.
- `kern U+XXXX U+YYYY n` lines among the header's set kerning pairs
  ([below](#kerning)).

**Editing a glyph.** Change its rows in the grid file (or try it in the
[font workbench](#the-font-workbench) first), then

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
grid's width. A `Font` carries its line, its ascent, and since 2026-12-12
its capitals' height and descender (`caps`, `descent`, from the grid's
header), so text can be placed by its capitals (Datebook's week bars do);
the two bytes sit in what was padding, so a `Font` is no larger.
`Surface::text` draws such a font as whole pixels of the ink tone, in Mono
and in Gray4 alike.

**How the first draft was drawn.** `tools/fonts/draw_glyphs.py` drew every
grid. Each glyph is a skeleton of stroke centre lines, set out against a
style's metrics, with corners rounded on the 3x grid, and stroked with the
style's pen; the same skeleton made all four of Palm's styles of Classic
and Thin (two of them dropped since, the other two redrawn in round 2) and
both digit sizes, which are all it writes now. For Compact it draws on the block grid (`grid=2`),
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
Standard only, each in a folder (`nouveau/standard.txt`; Compact v2's,
Classic v2's and Thin v2's left when they became Compact, Classic and
Thin, and Block's when it became a font of the collection), and `test-card.txt`, the Fonts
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
draws a `T` after an `A` 2 px closer than the advance alone would. Nouveau's draft has 128 pairs and
Compact Standard and Bold 117 each. The compiler checks each (a whole
number from -127 to 127 and not 0, each pair once, both characters in the
font), sorts them and emits them as the font's `kerns`, `kernCount`
(`KernPair` in `font.h`: two 16-bit characters and a signed byte, 6 bytes
a pair).

Every way text is measured and drawn applies them the same: `Surface::text`
and `textWidth`, and the memo editor's wrapping, span widths and cursor
placing in `text.cpp`, so wrapping, centering and drawing always agree.
A pair is looked up by binary search on the two characters, between each
character and the one before it in the same line; tracking is added on
top. A font without pairs pays one test of `kernCount` a character.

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
`ui-mono-font-specimen-thin.png`, `ui-mono-font-specimen-compact.png`,
`ui-mono-font-specimen-block.png`) and
the digits' (`ui-mono-font-specimen-digits.png`) and Glance's
(`ui-mono-font-specimen-glance.png`), and each font at 4x
(`ui-mono-font-specimen-<family>-<style>-4x.png`,
`ui-mono-font-specimen-digits-large-4x.png`), with Gray4 versions. They
also run every screen test again with Thin, with Compact and with Block
as the default font, and write those screens to `thin/`, `compact/` and
`block/` folders.
`ui-mono-memo-families.png` shows a memo with each font as the default,
`ui-mono-memo-families-own.png` with each as Memos' own and Classic the
default:

```
./scripts/host_test.sh dist/screens
```

## The font workbench

A local web page for trying small changes to the fonts in seconds, with
no Figma round and no flash: kerning pairs and a glyph's pixels and
advance, seen at the panel's pixels, then saved into the grids as a plain
edit. It works on the grids of the checkout it runs from.

```
./scripts/font_workbench.sh          # prints http://127.0.0.1:8765/
```

It serves on 127.0.0.1 only, from `tools/fonts/workbench/` (Python's
standard library and one page of plain JavaScript; nothing is fetched
from the network). The page:

- **Draws text as the firmware does**: advances, kerning, the baseline
  and the line, and the memo editor's wrapping (`text.cpp`'s
  `wrapText`), at 1:1, zoomed 2x to 8x, or at the panel's actual size
  (220 px to the inch, given the screen's own pixels to the inch). The
  Memo column wraps at 436 px; the Memo page is the 480 px column of the
  memo view, its lines `pitch()` apart on dotted rules. Kerning can be
  turned off to compare, and the family's other style shown below.
  A letter the font lacks draws as its fallback box (the firmware draws
  a letter built on one the font has, such as an accented one, as that
  letter with a mark; every font here has its accented letters).
- **Kerning.** Click between two letters to pick the pair; ← and → (or
  the buttons) move it 1 px closer or wider, everywhere at once. The
  pair shows its value and whether it is in the file; the list of the
  font's pairs filters, edits and removes them. "Apply to both styles"
  (on by default) keeps Standard and Bold in step, as Compact keeps
  them. The page holds to fontc's rules: -127 to 127, 0 being no pair,
  each pair once, both characters in the font.
- **Glyphs.** Double-click a letter, or type it or its `U+` code: a grid
  to click or drag pixels in, columns added or dropped on either side
  (the advance), the font's caps, x-height, baseline and descent drawn,
  the glyph as it is in the file beside it, and the glyph in context
  words, edited and as saved. Undo and redo cover every edit.
- **Compare** sets the sample as saved and as edited, each line holding
  the same characters, and marks the pixels that differ. Unsaved lists
  every edit; Show diff gives the change Save would make.
- **Save** writes the `.txt` files, changing only the lines edited:
  a pair's line, a glyph's rows, a new pair inserted among the pairs it
  sorts with (a new `W` pair goes in the first, sorted run; one for the
  hyphen or before `j` in that block). Everything else stays byte for
  byte, so `git diff` shows only the tweak. It refuses a file changed on
  disk since the page read it. Unsaved edits are kept in the browser
  across a reload. **Compile** runs `scripts/generate_fonts.sh`. It
  never commits.

`tools/fonts/workbench/test_font_file.py` (run by the host tests) saves
every grid file with no edits and checks it comes back byte for byte, and
that each kind of edit changes only its own lines.
`tools/fonts/workbench/firmware_line.cpp` draws a line with the
firmware's `Surface::text`, to check the page's drawing against it
(its header has the build line); on 2026-12-25 88 lines (`sample_text.py`'s
and kerning-heavy ones, in each family's two styles) matched the page's
`window.workbench.pixels()` pixel for pixel, a paragraph wrapped at
436 px broke at the same places as `wrapText`, and the Memo page at 1:1
matched the host test's `compact/ui-mono-memo-font-compact.png` from the
title's rule through its 19 lines (the page draws every line; the memo
view stops at the action bar, and draws its title and scroll bar).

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
| Compact v2 as Compact's Standard and Bold (the app as it had grown since) | 1,731,734 | 71,748 |

Compact v2's bitmaps are 2,801 bytes (Standard) and 3,198 (Bold), with
215 glyphs each, on 2026-12-02. Classic v2's are 6,501 (Standard) and
7,634 (Bold), against round 1's 6,060 and 7,901, on 2026-12-03; the app
was then 1,727,910 bytes. Block's are 6,697 (Standard) and 8,402 (Bold),
and with their glyph tables and font records it takes 22,035 bytes; the
app was then 1,741,994 bytes, with the Block draft's grid gone from the
drafts, on 2026-12-03. Dropping Large and Large Bold (the same day) took the app to 1,671,766 bytes, 70,228 fewer, and its static RAM to 71,684, 56 bytes less.

Glance takes 1,646 bytes: 450 of bitmaps, 1,168 of its glyph table and 28
the font, on 2026-12-12; with the week bars' titles the app grew 2,816
bytes, to 2,033,808.

The drafts and the test card's glyphs are 19,827 bytes of it (their
symbols in `ui::fonts::drafts`), Nouveau's 128 pairs 768 of those. The
rest is the Fonts app's new views and the kerning code. The 80 bytes of
RAM are the Fonts app's copy of a font with its pairs left out, for
"Kerning off".

The 4 KB of RAM the third step saved is the table the 4-bit text drawing
kept, a tone for each of 16 coverage levels over each of 256 tones. The
88 bytes of RAM the families added were the four styles in use, copies of
the chosen family's fonts (20 bytes each), and the family's byte; with
Large gone, two styles are in use. The app
slot was 2,097,152 bytes then, so a family of this size was about 2% of it.
