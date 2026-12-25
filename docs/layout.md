# Layout that follows the font

Memos, Tasks, Preferences and the launcher lay themselves out for the
line of the font they draw in, so a small font gains room, not only
smaller letters. The owner, 2026-12-04, after trying Compact in Memos:
the top bar, the content rows and prose "should also sensibly adapt to
some kind of line height paramer. for right now that'll be set per
font." Calc, Clock, Timer, Fonts and Sync, which do not scale with a
line, keep Classic's sizes for now.

Round 2 (2026-12-04) carried it through each screen. The owner's answers
to round 1's questions: an app "should by default use it's font
preference throughout"; "the launcher icons should use compact for now
without customization, but the rest of the launcher should use the
selected font"; "dialog should respect line height as well"; and the
buttons get "2px border, a 4px chamfer at the corner, and scale the
padding/gap to fit well with the font size (limited to your touch target
min".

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
| Memos (list and memo) | Memos' Font, or the default font for System |
| Tasks (list and note) | Tasks' Font, or the default font |
| The launcher | The default font; its icons' labels always Compact |
| Preferences, and its Restore list | The default font |
| Files | The default font |

**Everything on a screen is in its font** (`App::screenFont()`): the title
row and the menu bar in the font's Bold, the rows and prose, the buttons,
the menus, the popups and the dialogs and alerts opened over it, each laid
out for the font's line. A dialog takes the font of the screen it opens
over, so Delete Memo over a memo in Compact is in Compact, and Preferences'
Wi-Fi password dialog is in the default font. While a screen draws, and
while a tap or a key is taken, `fonts::kStandard` and `kBold` are the
screen's font (`App::UseFont`), so what a tap measures is what was drawn.
Two things stay in the default font on every screen: the floating bar (its
labels in Compact) and
the keyboard. Calc, Clock, Timer, Fonts and Sync draw in the default font
at Classic's sizes, dialogs included; Set Time and Set Date keep Classic's
sizes too, since their display digits and spinners are one size in every
font.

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
| Title row (`titleH`) | its tapped band, `tapH(52)`, a 3 px rule and a row of paper | 56 | 48 |
| A list's first row (`listTop`) | `below(64)` | 64 | 53 |
| A list row (`rowH`) | `tapH(62)` | 62 | 44 |
| Prose line pitch (`pitch`) | `px(52)` | 52 | 35 |
| A prose line's dotted rule (`ruleBelow`) | `px(38)` | 38 | 25 |

- **What follows from them:** a memo's line-refresh band is the multiple
  of 8 that reaches past its rule (56 px at Classic's line, 40 at
  Compact's); a task's extra wrapped line is one line.

## Buttons, dialogs, popups and the launcher's cells

The same rules, named in `LineLayout`:

| Part | Rule | Classic | Compact |
|---|---|---|---|
| Command button height (`buttonH`) | `tapH(56)` | 56 | 44 |
| Over the keyboard (`buttonKeyboardH`) | `tapH(52)` | 52 | 44 |
| Its label's top (`buttonTextTop`) | `px(14)` and half what the floor adds | 14 | 12 |
| Its width (`buttonW`) | Classic's width scaled, widened to keep `buttonPad()` either side of its label | as before | OK 93, Cancel 107 |
| Least room beside the label (`buttonPad`) | `px(4)` | 4 | 3 |
| Gap between buttons (`buttonGap`) | `px(16)` (Edit Categories' `px(8)`) | 16 | 11 |
| Dialog title band (`dialogTitleH`) | `px(56)`, the title `px(12)` down | 56 | 37 |
| Dialog height (`dialogH`) | what is above its buttons scaled, a button, the room under it scaled | as before | Task Details 305, Delete Memo 227 |
| Popup and menu item (`popupItemH`) | `tapH(60)` | 60 | 44 |
| A compact list's item (`popupCompactItemH`) | `tapH(48)` | 48 | 44 |
| An item's text (`popupTextTop`) | in the item's middle | 15 | 12 |
| Launcher cell | the icon's 98 px band and one line of Compact | 120 | 120 |

- **Buttons** (`chrome::commandButton`) are rectangles with each corner
  cut by a 4 px chamfer at 45 degrees and a 1 px border (`kButtonBorder`),
  one pixel a row along the cut. Every button is white, so the primary
  looks as the others do; a form's pickers and framed fields draw the same
  border (owner, 2026-12-08: "pickers and buttons should all use the same
  1px border"). Until then the border was 2 px, Gray4 filled the primary
  light gray and the others checkered. A row of buttons is `chrome::rowButton()`:
  each Classic width scaled and widened for its label, `buttonGap()`
  apart. The lower-left buttons sit on the [action bar](#the-action-bar),
  8 px above the area's foot or the keyboard's rule.
- **A framed field** that a tap opens something from (`chrome::fieldRow`:
  Preferences > General's Set Time and Set Date, Event Details' Time and
  Note, Task Details' Note) draws the buttons' 1 px border alone,
  `chrome::buttonBorder()`, with no fill (owner, 2026-12-08). Fields typed
  into (Wi-Fi's password, a category's name) keep their 3 px rounded
  frame.
- **A dialog is Classic's scaled** (`chrome::DialogBox`, `dialogRect()`):
  its width, every place in it from its top and left edges, and its title
  band; tapped parts in it (pickers, fields, list lines, the priority
  boxes, App > Category…'s rows) at least the floor; its buttons along its
  foot as buttons are. It keeps its anchor: its foot where Classic's was
  (or above the keyboard), centered across, and turned, centered as
  before. An alert's question or exclamation mark stays 64 (or 56) px in
  every font, and its text starts 20 px (scaled) after the mark.
- **Popups and menus** have items `popupItemH()` apart; the chosen item's
  text still sits over the picker's, and a popup's width and the menus'
  are Classic's insets scaled.
- <a id="lists-and-menus"></a>**A list's and a menu's frame** is a 2 px
  border, square (`chrome::kListBorder`), and in Mono a hard shadow the
  box's shape, `px(6)` to the right and down (`chrome::listShadow()`: 6 px
  at Classic's line, 4 at Compact's), in a 1 px checkerboard. The
  checkerboard's phase is the screen's, so every list's lines up. A menu has no border at its top, where it hangs from the title
  row's rule. The owner, 2026-12-09: "now that we have our stipple trick, i
  wonder if a select options list can be 1px border + a stipple shadow?",
  then, on the device, "let's try 2px width on the border", since 1 px was
  "a little weak right now when it overlays something busy (on the left
  side)". The rule across a list, above a category picker's Edit
  Categories…, is drawn as the border is ("an interior dividing line
  should match line weight to the border"). The shadow only
  darkens what is under it (owner, 2026-12-09): it is the checkerboard's
  black pixels alone (`Surface::checkerOdd()`), in the opposite phase to
  the launcher icons' stipple. White under it comes out stippled, an icon's
  gray solid black, and black stays black; in the icons' phase the shadow
  would vanish over their gray. A list keeps 8 px from the area's
  right and bottom edges, so its shadow stays on the area. Gray4 keeps its
  soft shadow. Dialogs and alerts draw a frame of their own and have none.
- **The launcher's cells** are 120 px in every font, since their labels
  are always Compact; the grid starts at y 56 in every font, under the
  launcher's bar ([launcher.md](launcher.md#the-launchers-bar)), which is
  the same in every font. Until round 2 the launcher had a Font of its
  own, Compact to start with, and laid out for it, so in Classic its title
  row was 48 px and then 56; until the bar (2026-12-25) the grid started
  under the default font's title row, 56 px at Classic's line and 48 at
  Compact's.

## The title row and the action bar

An app's title row and the action bar along its foot are the first part
of PxOS without the device bar
([without-the-device-bar.md](without-the-device-bar.md)), built
2026-12-24. Neither adds a setting. Since 2026-12-25 the device bar is
gone, and the app area is the whole screen: 480 x 800 upright, 800 x 480
turned (`chrome::areaRect()`).

- **The title row** (`chrome::titleTab()`): the app's title at the row's
  left in the screen's Bold, black on white, where the tab's white text
  was, with no rounded black tab round it. The picker, value or category
  at the right and the 3 px rule under the row are as before. A tap
  anywhere on the row opens the menu bar, but on a picker, which keeps its
  job, or Datebook's arrows. The launcher has no title row: its own bar
  floats at its top ([launcher.md](launcher.md#the-launchers-bar)). Dark,
  every title row looks as before, since dark mode had already dropped
  the tab's box.
- <a id="the-action-bar"></a>**The action bar** (`App::actionBarTop()`,
  `actionBarShown()`): every screen with command buttons along its foot
  has them on a band across the area, under a 2 px rule. The buttons sit
  8 px under the rule and 8 px above the band's foot, in every font
  (`kActionPad`); the foot is the area's, or with the keyboard open the
  keyboard's rule, so the bar sits on the keyboard. The screen's content
  and its scroll bar end at the rule (`scrollBottom()`), and so do a list's
  rows and a Preferences panel's window.
- **Its buttons** (`chrome::actionButton()`) are 44 px tall in every font,
  keyboard open or not (`chrome::kActionButtonH`, the touch floor), with
  their labels in Glance, the capitals in the button's middle; Glance has
  no ellipsis, so "Details…" reads "Details...". Their widths are as a
  command button's in the font in use (`rowButton()`). Since 2026-12-25,
  the owner: "let's try the mini font on the labels for the action bar".
  The smaller labels let Classic's buttons come down from 56 px (52 over
  the keyboard) to the floor Compact's already stood at (the session's
  reading), so the bar is the same height in every font. Sync's Wi-Fi…,
  which stands where the bar's buttons do with no rule, looks as they do.
  Dialogs' buttons and a page's own (Timer's presets) keep
  `commandButton()`.

| | Every font |
|---|---|
| The rule's top, upright, keyboard closed | y 738 |
| The buttons' top | y 748 |
| Over the keyboard (rule at 536): the rule's top | y 474 |

Until 2026-12-25 Classic's rule stood at y 726 (466 over the keyboard)
and its buttons at y 736, Compact's as now. Upright with the keyboard
closed, Datebook's Saturday day now fits above the bar at Classic's line,
with no scroll bar.

- **Which screens:** the Memos list, a memo and every note, Tasks,
  Datebook, a card app's records, Restore, Timer, Fonts, a card app's
  script screen when it has buttons, an open Preferences panel and the
  Reader's Contents. The launcher, Preferences' index, Calc, Clock, Files,
  Drive and the Reader's page have none. Sync's Wi-Fi… stays in its page,
  under the sentence it answers (beside the log, turned), so it has none
  (chosen by default).
- **Datebook's buttons** had been on trial 8 px above the (since retired) device bar with a
  1 px rule 8 px above them (owner, 2026-12-12): the action bar is that
  trial made the system's, its rule 2 px. `datebookRuleY()` is the bar's
  rule.
- **A card app's buttons** may stand in more than one row; the bar holds
  them all, its rule above the top row.
- **What it costs:** content that ended at the buttons' top now ends at
  the rule, 2 px higher at Classic's line with the keyboard closed (the
  buttons moved down from 16 px above the foot to 8) and 14 px higher
  over it, where the buttons had sat 4 px above the keyboard's rule. A
  Preferences panel's window, which ended 8 px above Done, gains 6 px.
  Every count of rows held but one: a memo in Compact shows 9 lines above
  the keyboard, not 10.

## Preferences' form

Every Preferences panel but Buttons is one form (`App::formTop()`,
`formBlockTop()` and the sizes beside them in `app.cpp`), each size
Classic's scaled by the line. A row is one of three kinds:

- **A row with a control** (a picker, or a framed field that opens a
  dialog, as Set Time's) is **stacked**: its label on its own line from
  the left margin, its control under it, full width.
- **A row that only shows a value** (most of Storage, Wi-Fi's network,
  General's battery) is **one line**: its label from the margin, its value
  on the same line in a column.
- **A row for a setting that is on or off** is **one line** too: its label
  at the margin and a toggle at the right ([Toggles](#toggles)).

The owner chose stacked forms over a column of labels beside their
controls, 2026-12-08 ("let's try stacked forms for prefs. the columns just
keeps being a pain"), then, the same day on the device, stacking as "an
_option_. specifically for picker controls. Storage for example looks
pretty rough right now." The rule for each kind of row is the session's
reading of that: stacked for anything framed that a tap opens something
from, one line for anything that is only read.

| Part | Rule | Classic | Compact |
|---|---|---|---|
| A label | Bold, from the left margin, `px(16)` | x 16 | x 11 |
| The first row | `px(16)` under the title row (`formBlockTop()`) | y 72 | y 59 |
| Label to box (`formLabelH`) | the label's line and `px(4)` | 37 | 25 |
| A control's box (`formBox`) | a field's (`fieldRect`), from the margin to `px(8)` short of the scroll bar's place | 428 x 56 | 436 x 44 |
| A control's text (`formValueX`) | 16 px into the box | x 32 | x 27 |
| A stacked row (`formPitch`) | the label's line, `px(4)`, the box and `px(22)` | 115 | 84 |
| A one-line row (`formValueH`) | `tapH(60)` | 60 | 44 |
| A value's text (`formValueColumn`) | after the widest of every panel's value labels and `px(16)` | x 195 | x 123 |
| A row of buttons | the buttons' height and `px(16)` | 72 | 55 |
| A group's heading (`formHeadingH`) | a Bold line, `px(4)`, a 2 px rule, `px(14)` | 53 | 39 |

- **A picker** (`chrome::formPickerRow`) is framed with the one 1 px
  border buttons and fields share (`chrome::buttonBorder()`), a down
  chevron at its right end; its value starts where a field's text does.
- **A value's column** is one place on every panel, worked out from a
  fixed list of the panels' value labels, so it does not move with the
  rows a panel shows (Storage leaves out rows that do not apply). A label
  wider than the list's pushes its value along, never under it. Values are
  cut with an ellipsis where a control's box would end.
- **Buttons in a panel** (Storage's, Wi-Fi's) are a row of buttons from
  the left margin (`chrome::rowButton()`), with no label, the row's own
  height (chosen by default).
- **A group** (Display's Black border) is headed as the Buttons panel's
  groups are: Bold from the margin, a 2 px rule under it to the right
  margin (chosen by default; the index draws its rule beside the name).
- **The form is as wide as the area** in every orientation, from its left,
  as the index is (`formW()`); Done stays at the area's left margin. The
  Buttons panel keeps its 480 px layout, centered turned (`prefsDx()`)
  (chosen by default).
- **A panel taller than its window** pages by the window less 52 px
  (Classic's). Storage pages by its two parts, the card and the store,
  where the window holds each whole (upright with the keyboard closed, in
  Classic and Compact), and otherwise scrolls the same way with a rule
  between the parts. General is one page upright in every font.
- **The space between rows** was 14 px after a box and 52 px a line (9 and
  35 at Compact's) until 2026-12-09, when the owner asked for "more space
  between form nodes". 22 and 60 are the most that keep General one page
  upright at Classic's line.
- **The index's lines of names** are at least 56 px in every font
  (`kIndexNamesMinH`): 56 at Classic's line (was 48) and Compact's (was 44)
  (chosen by default).
- `App::prefsControlAt(i)` gives the open panel's control `i` as drawn,
  for the tests and scenarios to tap.

### Toggles

Dev Mode (General), Light (Light) and Wi-Fi (Wi-Fi) are each a toggle: an
elongated frame holding two words, **No** and **Yes**, the one selected
white on a black block (`chrome::toggle()`). The owner, 2026-12-09, after
seeing a checkbox on the device: "what if we do a elongated [ no | yes ]
kind of shape and a very clear [inversion] highlight on the selected one",
with "some padding between the control itself and the selection effect", so
that which is selected is never in doubt.

| Part | Rule | Classic | Thin | Block | Compact |
|---|---|---|---|---|---|
| The frame | twice the wider word and `px(16)` each side, and the ring; `px(48)` tall, at least 36 | 174 x 48 | 164 x 48 | 178 x 48 | 120 x 36 |
| The black block | half the frame's inside | 81 x 36 | 76 x 36 | 83 x 36 | 54 x 24 |

- **The frame** is the 1 px border buttons and pickers share. Its right
  edge is the pickers' boxes', and its middle the label's capitals'.
- **A white ring** of 5 px, in every font, keeps the block off the frame,
  so it reads as space on the panel and not as a thick border. The block's
  own corners are cut 3 px.
- **Only the block moves.** The halves are the same size and the words
  keep their places, font and weight in both states. There is no line
  between the words, which could be read as part of the selection.
- **The words** are `chrome::kToggleWords`. General's clock is a toggle
  of its own words, **12-hr** and **24-hr**, with no label: it sits beside
  Set Time's field, in the field's height, its target from 16 px left of
  its frame to the area's right ([clock.md](clock.md#12-or-24-hours)).
- **A tap on a word** selects it, so one on the word already selected does
  nothing; a tap on the label flips it (`App::ToggleRow`,
  `App::tapToggle()`). The row's whole height is tapped, split at the
  control's middle: No's target starts 16 px left of the frame, and Yes's
  runs to the area's right edge. A change is logged
  `ui: toggle name=<name> on=<0|1>`.

Show lowercase letters (Keyboard) is a picker of Yes and No, since its
label does not fit beside a toggle at Classic's line. The Reader's Full
screen, in its own Preferences dialog, is a picker of Off and On. All of
them were pickers until a checkbox was tried on 2026-12-09.

`test_toggles` (`test/host/test_ui_toggle.h`) renders the rows
(`ui-mono-toggle-<row>-<on|off>`) and the control enlarged
(`ui-mono-toggle-close-5x`).

### The picker of panels

A panel's name at the right of its title row is a picker
(`chrome::titlePicker()`, as Memos' category picker): a tap opens a popup
of every panel, in the index's order and with its names, the panel shown
chosen; a choice goes straight to that panel's first page, and the panel
shown closes the popup and leaves the page as it was
(`PopupKind::PrefsPanel`, logged `ui: prefs panel=<name> from=picker`).
Until then the name was there as plain text that took no tap. The owner,
2026-12-08: "the upper right should be a dropdown picker to allow
switching between pref panes", which is what the title row's upper right
is for ([design-notes.md](design-notes.md)). The index has no picker.

## The touch floor

There is no stylus, so anything tapped keeps **44 px**, about 5.1 mm at
219 ppi, whatever the font: `kTouchMin`. `tapH(c)` is `px(c)` raised to
it, and what the floor adds is shared above and below what the row holds,
so its text stays in the middle. At Compact's line the floor sets:

- the title row's band (35 by the line, 44), so the title row is 48 px;
- a list row in Memos, Tasks and Restore (41, 44);
- the Preferences index's lines of names (32, 44);
- a picker's and a field's hit area (37, 44);
- the Buttons panel's push buttons (44 at every line) and its rows (52 at
  Classic's line, 48 at least for their tiles);
- the Storage panel's buttons (37, 44);
- every command button (37, 44; over the keyboard 35, 44);
- popup and menu items (40, 44; a compact list's 32, 44);
- Edit Categories' list lines (33, 44), App > Category…'s rows (43, 44),
  Task Details' priority boxes (35, 44), and the name and Wi-Fi fields
  (37, 44).

Classic's sizes are all above the floor, so it changes nothing there.

## A new font

A font that joins the collection gives its line for layout in its
`kFamilies` entry: its own line height, unless its screens should be laid
out tighter or looser than its letters. Nothing else needs a number of its
own: every screen that follows the line takes its sizes from the rules
above.

## The black border

Preferences > Display ([display.md](display.md)) lays the interface out
inside a black border whose width is set for each of the panel's edges:
Off, 4, 8 or 12 px (`Settings::border`, by `Edge`). The edges are the
device's, so turned each keeps its width: `chrome::heldBorder()` gives the
widths on the screen's sides as held. It works through the app area,
which every screen already lays out in:

| | Without | 8 px every edge | Top 8, bottom 12, sides 4 |
|---|---|---|---|
| Upright area (`App::areaRect()`) | 0, 0, 480 x 800 | 8, 8, 464 x 784 | 4, 8, 472 x 780 |
| Right edge up | 0, 0, 800 x 480 | 8, 8, 784 x 464 | 8, 4, 780 x 472 |
| Right edge down | 0, 0, 800 x 480 | 8, 8, 784 x 464 | 12, 4, 780 x 472 |

`chrome::borderedAreaRect(o, border)` gives the area inside the border,
each side moved in by its width (until the device bar went, the side
against the bar was kept); with no border it is `chrome::areaRect()`.
`App::wholeAreaRect()` is it, and `App::area()`, `areaRect()` and
`stripKeysRect()` start from it. Since drawing (`App::draw()` shifts each
screen to the area's corner and clips it there) and taps (`App::tapAny()`
takes a tap into the area's coordinates) both go through the area, they
stay matched, and a screen that lays out for the area's size needs nothing
of its own. The border is drawn last, over everything, and only where the
area does not reach.

What needed a change, and why:

- **Upright dialogs drawn at fixed places** (Set Time, Set Date, the
  alerts): `App::dialogShift()` moves them up by the top's width, so they
  keep their place down the screen (where they were above the device bar,
  ending 88 px above the foot: they were not moved when it went), and centers them across the area,
  `(area().w - 480) / 2`, so uneven sides leave an even gap. They are 464
  px wide: with left and right over 16 px together their outer pixels go
  under the border.
- **Dialogs placed in the area** (Task Details, the category dialogs,
  Wi-Fi's, the timer's alert, an app's Preferences): their foot upright is
  `App::dialogFoot()`, 8 px above the area's bottom: 792 on the screen
  without a border (712, Set Time's, until the device bar went).
- **The keyboard**, 480 px wide, keeps its place across the screen
  (`App::kbShiftX()` is the area's left edge, negated), and sits on the
  area's foot, so above the bottom side's border; the strip, 480 px tall, keeps its place down the screen
  (`stripKeysRect()`). Neither is centered in the area, so uneven sides do
  not move them.
- **An app's Preferences dialog turned** has less height: eight rows
  need a 38 px pitch inside 8 px top and bottom, where 40 was the least
  before (`kAppPrefsCompactMinPitch`). With 12 px at both, its foot's last
  2 px go under the border.
- **The Reader's page** has none at the left and right as held, whatever
  is set (`App::border()`, [reader.md](reader.md#a-page)).
- **A tap on the border** is clamped into the area (`App::tapAny()`).
- **Changing a width** lays everything out again as turning the screen
  does (`App::places()`, `keepPlaces()`), with one full refresh.

The launcher's cells are 114 px upright and 115 turned, so four and six
still fit across 456 and 784 px. A screen laid out for 480 px (Preferences'
panels, Timer) is centered across the area as it is turned, and gives up
blank margin on each side; at 12 px on both sides Timer's widest line and,
in Compact, a panel's Done button lose a 1 px column to the border.
