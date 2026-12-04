# Layout that follows the font

Memos, Tasks, Preferences and the launcher lay themselves out for the
line of the font they draw in, so a small font gains room, not only
smaller letters. The owner, 2026-12-04, after trying Compact in Memos:
the top bar, the content rows and prose "should also sensibly adapt to
some kind of line height paramer. for right now that'll be set per
font." Calc, Clock, Timer, Fonts and Sync, which do not scale with a
line, keep Classic's sizes for now.

## The parameter

Each font of the collection has a **line for layout**,
`fonts::Family::layoutLine` in `src/ui/fonts.cpp`. Each starts as the
font's own line height, and a host test checks that it still is:

| Font | Line for layout |
|---|---|
| Classic, Thin, Block | 33 px |
| Compact | 22 px |

A screen takes the line of the font it draws in:

| Screen | Font |
|---|---|
| Memos (list and memo) | Memos' Font, or the default font for Default |
| Tasks (list and note) | Tasks' Font, or the default font |
| The launcher | Its Display Options > Font (Compact to start with) |
| Preferences, and its Restore list | The default font |

The screen's title row draws in that font's Bold, and so does the menu bar
that takes its place when a menu opens. The device bar, the dialogs and
popups, and the buttons in a screen's lower left (New, Done, Details…)
stay as they were.

## What scales

The rules are in one place, `LineLayout` in `src/ui/line_layout.h`:

- **Every size is Classic's, scaled by the line.** `px(c)` is `c × line
  / 33`, rounded. Classic's sizes are the design, so at a 33 px line
  every screen is what it was, pixel for pixel.
- **A place under the title row** keeps Classic's distance from the row,
  scaled: `below(y)`. Preferences' rows, the memo text's first line and a
  list's first row are placed this way.
- **A few sizes are named** for what they are:

| Size | Rule | Classic | Compact |
|---|---|---|---|
| Title row (`titleH`) | its tapped band, `tapH(52)`, and a 4 px rule | 56 | 48 |
| A list's first row (`listTop`) | `below(64)` | 64 | 53 |
| A list row (`rowH`) | `tapH(62)` | 62 | 44 |
| Prose line pitch (`pitch`) | `px(52)` | 52 | 35 |
| A prose line's dotted rule (`ruleBelow`) | `px(38)` | 38 | 25 |

- **What follows from them:** a memo's line-refresh band is the multiple
  of 8 that reaches past its rule (56 px at Classic's line, 40 at
  Compact's); a launcher cell is its icon's 98 px band and one line of its
  label (131, 120); a task's extra wrapped line is one line.

## The touch floor

There is no stylus, so anything tapped keeps **44 px**, about 5.1 mm at
219 ppi, whatever the font: `kTouchMin`. `tapH(c)` is `px(c)` raised to
it, and what the floor adds is shared above and below what the row holds,
so its text stays in the middle. At Compact's line the floor sets:

- the title row's band (35 by the line, 44), so the title row is 48 px;
- a list row in Memos, Tasks and Restore (41, 44);
- the Preferences index's lines of names (32, 44);
- a picker's and a field's hit area (37, 44), and so the Buttons panel's
  rows, 56 px apart at Classic's line, are 44 apart, not 37, so their
  pickers never overlap;
- the Storage panel's buttons (37, 44).

Classic's sizes are all above the floor, so it changes nothing there.

## A new font

A font that joins the collection gives its line for layout in its
`kFamilies` entry: its own line height, unless its screens should be laid
out tighter or looser than its letters. Nothing else needs a number of its
own: every screen that follows the line takes its sizes from the rules
above.
