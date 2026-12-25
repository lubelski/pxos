# Fonts

Fonts is a viewer of the pixel fonts every screen draws in
([fonts.md](fonts.md)), so they can be judged on the panel itself: every
character of a font at the panel's own pixels, one character enlarged with
its metrics, sample text, and the sizes side by side. The owner asked for
"a font viewer app so I can look at each char of a font on device. some
example sentences. size. etc" (2026-12-01). There was no design round; the
layout below is the build's, within the conventions the other apps use,
and the renders in its pull request are the review.

It is a viewer: it changes no settings and writes no records. The font it
shows is its own choice, apart from Preferences > Text > Default font, and
the screen's own text (the title, the pickers, the buttons, the labels)
stays in the default font; only the specimen changes.

The screens are written by the host tests as `ui-mono-fonts-*.png`,
`ui-mono-turned-fonts-*.png` and their Gray4 versions
(`./scripts/host_test.sh dist/screens`), and by the simulator's `ui-fonts`
case.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The app | `src/ui/app_fonts.cpp` | The pickers, the four views, their layout and taps, and where it was left (`kFontsState`). |
| Its icon | `src/ui/icons.cpp` | "Aa": a capital A and a small a on one baseline, in the icons' 4 px strokes. |
| The fonts | `src/ui/fonts.h`, `src/ui/font_data.h` | `fonts::family()` gives a family's two compiled styles, whatever the default font is; the digits are `fonts::kDigitsMedium` and `kDigitsLarge`. `fonts::shownFamily()` is the picker's list: the collection's four, then the drafts. |
| The drafts and the test card's glyphs | `fonts/drafts/`, `fonts::drafts` | Round 2's draft families, Standard only, and `test-card.txt` ([below](#round-2s-drafts)). |
| Filing it in Utilities | `src/store/categories.cpp` | A launcher member new since the device was seeded is filed by its seed's name ([below](#where-it-lands-on-the-launcher)). |
| Tests | `test/host/test_ui_fonts.h` (part of `test_ui.cpp`), `test/host/test_categories.cpp` (`test_launcher_new_member`), `sim/scenarios/ui-fonts.txt` | |

## The screen

Under the title row (the tab "Fonts", which opens its menu, Options >
About), one row of two pickers, then a rule, the specimen, and a row of
buttons in the lower left.

- **The font: two pickers.** The family's (Classic, Thin, Compact, then
  round 2's drafts, [below](#round-2s-drafts)) at the left, and the
  style's after it: Standard, Bold, Digits Medium, Digits Large (Large
  and Large Bold were between Bold and the digits until 2026-12-03). The display digits are one set for every
  family ([fonts.md](fonts.md#the-display-digits)), so they are styles
  here, the same whichever family is chosen; the font's name in the log is
  then theirs alone ("Digits Large"). The family's list shows each family
  in itself, as the Default font picker does; the style's is in the default
  font. The style picker sits after the widest family's name, so it keeps
  its place whichever family is chosen.
- **The views: push buttons** in the lower left, Characters, Samples and
  Sizes, as Palm's Date Book had Day, Week and Month: one tap each, the
  chosen one black. Characters opens the fourth view, one character, by a
  tap on a glyph.
- **Nothing else moves.** Choosing another font or view redraws the
  specimen; the title row, the pickers' places, the rule and the buttons
  stay as they were (the host tests check the title row, the style picker
  and the buttons' row are the same pixels before and after a family is
  chosen).
- **Pages.** A view taller than its room pages as the apps' lists do: the
  side buttons, the floating bar's Page up and Page down when set, and the scroll bar at the
  right, which shows only when there is more than one page.

### Characters

Every glyph of the font, in code order, at the panel's pixels: printable
ASCII, Latin-1 and the rest of the 215 (100 and 16 for the digits), ending
with the empty box a missing character draws as. The cells are the font's
widest glyph and 14 px across, spread over the row, and its line and
12 px down, with a dotted rule under each row as a memo's lines have; each
glyph is centered in its cell by its advance, the top of its line 6 px
into the cell. Upright that is 10 by 11 a page in Classic Standard (two
pages), 5 by 3 in Digits Large. A tap on a glyph opens it.

Choosing another font keeps the first glyph on the page in view, by its
character, where the new font has it.

### One character

The glyph enlarged, each of its pixels a black block one pixel short of
its pitch, so a white line parts every block from the next; a dot marks
each pixel's corner where the blocks are 6 px or more (smaller, the dots
read as gray), and two thin rules mark the glyph's advance. The rows shown
are those any glyph of the font inks, so a glyph sits in the same place as
the one before it. The baseline is a solid line, and the cap height and
the x-height dashed lines, across the font's widest glyph, so they stay
put from glyph to glyph; the scale is the font's, not the glyph's, for the
same reason.

Beside it, the glyph at its real size, on the same baseline. Under it (or
beside it, turned, where that draws it larger), the facts: its code point
and the character ("space", "no-break space" and "missing" for the three
that show nothing), its advance, and the font's line height, baseline
(from the line's top), cap height and x-height, in pixels. The cap height
and the x-height are read off the font's H (0 for Digits Large) and x;
Digits Large has no x, so its x-height says "none" and draws no line. The
host tests check those readings against [fonts.md](fonts.md)'s tables.

Done goes back to the grid, on the page that holds the glyph; the two
chevron buttons beside it, and Up and Down, step to the previous and next
glyph, round from the last to the first. Choosing another font keeps the
character, or shows the new font's first where it has none, so the same
letter can be compared across families and styles.

The scale is the largest whole number, from 2 to 16, at which the font's
widest glyph and its inked rows fit with the facts: upright 11 for Classic
Standard, 12 for Compact Standard, 4 for Digits Large.

### Samples

Sample text set in the font, each kind under a caption in the System
font's Bold:

- a pangram, "The quick brown fox jumps over the lazy dog.";
- a few sentences of the kind Memos and Tasks hold;
- figures and punctuation, with the dashes, quotes and the ellipsis;
- the accented letters the font has, its Latin-1 capitals and then its
  small letters.

For the digits, the strings they are drawn for: Digits Medium, Calc's
numbers ("1,234.56 12 × 3 = 36 …") and Set Date's "29 Nov 2026"; Digits
Large, Clock's "9:41", Timer's "4:59" and the sleep screen's day, "29".
Each text is wrapped to the room as a memo is; a caption goes to the next
page with its first line. Upright every text style's samples fit one page;
Digits Large takes two.

### Sizes

The family's two styles and the two digit sets, a row each: the style's
name and its line height ("Line: 33") in the default font at the left, and
a sample in that font beside it ("Handgloves", "1,234.5", "9:41"), cut to
the room. The chosen style is marked by a bar at its row's left, and a tap
on a row chooses that style, as the style picker does. Upright all four fit
one page (six did, with Large and Large Bold, until 2026-12-03).

### The keyboard

The keyboard opens over Fonts as on any screen. A character typed on it
(Shift for a capital) opens that character enlarged, from any view, when
the font has it; a character it lacks is logged and nothing changes.

### Round 2's drafts

The second round of the fonts ([font-principles.md](font-principles.md))
is drawn as drafts of the basic set, 83 characters (space, a to z, A to
Z, 0 to 9 and 20 marks), Standard only, to be judged on the glass before
any is finished. The family picker lists them after the collection's
four, each marked as a draft: Nouveau (draft) is the one left. It is not in the collection: Preferences > Text and
the apps' Font lists offer the four full fonts. A draft replaces its
cousin there once drawn in full, with a bold and accents
([fonts.md](fonts.md#the-collection-and-the-default-font)), as Compact v2
did on 2026-12-02 and Classic v2 and Thin v2 on 2026-12-03: they are
Compact, Classic and Thin now, and no longer drafts. Block, which had no
cousin, joined the collection as its fourth font the same day
([fonts.md](fonts.md#block)). Classic's grid is three pages since,
nine glyphs across, its widest glyphs (the em dash, the fractions) being
32 px.

- **Standard is a draft's only style.** Its style picker lists Standard
  alone, Sizes shows the one row, and choosing a draft shows its
  Standard whatever style was chosen before. Choosing one of the
  collection's families after it keeps Standard.
- **Missing characters draw as the box.** Each draft ends with the empty
  box in its own pen (H's stems, bar and side bearings around 6 px of
  paper, cap height tall), added when it came into the repo. So Samples shows a box for every dash, accented letter and
  bracket the basic set lacks, and the accented letters' block is
  absent.
- **Kerning.** Nouveau is the one font with kerning pairs (128). Its
  Samples end with a text full of them, "Kerning on" and again "Kerning
  off", the same font with its pairs left out, so the difference shows
  side by side ([fonts.md](fonts.md#kerning)).

### The test card

Options > Test Card opens a fifth view: round 2's questions that only the
device settles, as T-19.7's notes listed them, each item's versions side
by side at the panel's pixels with a label over each:

| Row | Versions, left to right | From |
|---|---|---|
| Joins | `n b q` notched, solid, cut | Nouveau's first draft; Nouveau; Nouveau with joins cut a stem wide |
| Lines | a box of 1 px lines, of 2 px | drawn |
| Gaps | a black box crossed by 1 px of paper, by 2 px | drawn |
| Dot | Classic Standard's `i`: square dot (today), cut 4 x 4 dot, plus | the diagonal audit's candidates |
| Ascenders | "The hill", ascenders 0, 1 and 2 px over the capitals | Nouveau's `h` and `l`, raised |
| Round | `non` with `o` level with `n`, then `o` reaching 1 px past top and bottom | Nouveau's `o`, its sides 2 px longer |

The glyphs are the test card font's, `fonts/drafts/test-card.txt`, at
private-use code points (its header lists them); the lines and gaps are
drawn. Upright it is one page; turned, two. The pickers stay, and
choosing another family leaves the card as it is. A view's button leaves
it, none of them chosen while it shows; it is stored as the view 4, so
the app reopens on it.

## Where it was left (as-fonts)

As the other apps do ([launcher.md](launcher.md#where-each-app-was-left)),
Fonts keeps its state as an `Unsaved` record, `as-fonts`, 30 bytes: the
family (0 to 4, the draft at 4), the style (0 to 3: Standard, Bold,
Digits Medium, Digits Large; version 2 of the record, since 2026-12-03, as
version 1 had Large and Large Bold at 2 and 3, and loads them as Standard
and Bold), the view (4 is the test
card), its page, and the glyph view's character by
its code point. It is written when the person leaves the app (Home,
another app, sleep, Restart), only when something changed, and read when
the app opens, so it reopens on the same font, view, page and character.
A deep sleep's wake reopens it from the same record (the sleep record's
screen 11). A value out of range loads as the default (Classic Standard,
Characters, the first page, A).

## Where it lands on the launcher

On a new device the launcher's categories are seeded with Fonts in
Utilities, with Calc, Clock and Timer.

On a device whose categories were seeded before Fonts, which is any device
that has run a build since the launcher had categories, the first boot of
this build finds Fonts with no category stored. It files it once, by its
seed's name: in the launcher's category named Utilities (ignoring case),
when there is one, else Unfiled. The field is saved either way, so it is
never filed again and moving it later with App > Category… sticks. The
log says `ui: category member new app=launcher member=fonts number=3`
(number=0 for Unfiled). Restoring a snapshot from before Fonts files it
the same way, since a snapshot names every app it knew. Before this, an
app a later build added was always Unfiled; Fonts is the first app added
since the categories came, so nothing else changes.

Renaming Utilities before this build runs leaves Fonts in Unfiled, since
the seed is found by name; the name was chosen over the category's number
so that a category deleted and another made with a reused name behave as
the name suggests.

## Limits

- **The real size is the panel's pixels.** Only the device shows how the
  fonts read at the panel's 219 pixels to the inch; the renders are the
  same pixels, larger on a computer's screen.
- **No glyph names.** The glyph view shows the character and its code
  point, not its Unicode name: a table of 215 names would be flash for
  little.
- **Digits Large is enlarged only 4 times upright** (its figures are 87 px
  tall), so its blocks are 3 px; turned, 3 times.
- **Not run on the device.** It runs in the host tests and the simulator,
  and builds as firmware.

## What to try on the device

- The test card, upright, at arm's length: the joins, the dots, the
  ascenders and the round `o`. The 1 px and 2 px lines and gaps after a
  full refresh, and again after a few fast refreshes (turn the pages of
  Characters and come back), to see how each holds up.
- Each draft's Samples beside its cousin in the collection, and Nouveau's
  kerning on and off.

- Open Fonts from Utilities (or All) on a device that had the launcher's
  categories before: it should be in Utilities.
- Step through Classic, Thin and Compact in the glyph view with one letter,
  and read the samples in each at arm's length.
- Check that the enlarged view's blocks and dots read as blocks, not gray,
  in Classic Standard and Digits Large.
- Leave the app, come back, and sleep and wake: it should reopen where it
  was.
