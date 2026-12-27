# The 5-way navigator and focus (v1)

**Retired 2026-12-25.** The 5-way Nav was a layout of the device bar, and
the device bar went ([without-the-device-bar.md](without-the-device-bar.md)):
asked whether the bar should stay as a setting, the owner said "go away
entirely". With the bar went the control, and the focus cursor it moved,
which nothing else reached: the side buttons page, and taps choose. The
code (`focus.h`, `app_navigator.cpp`) and its tests are gone; the gesture
classifier `classifyNav()` stays in `flick.h` for the content flick.
Settings saved with the 5-way Nav load with the floating bar's default
slots. The page below is kept as the record of what was tried.

Some Palm devices had a 5-way navigator: up, down, left, right, and a
centre press to select. The owner asked to try one on PxOS's device bar
(2026-12-06): "this should probably be a setting that branches it into two
modes rather than trying to shoehorn it into the original mode." This is
that second mode, **5-way Nav** (called Navigator in the code and until
the Side Buttons page was regrouped), and the focus cursor it moves. It was designed
in three rounds on the Figma page "5-way navigator" of the
[PxOS design file](https://www.figma.com/design/52wsaxxVcZibSB6XjRVV3g);
the owner's comments there decided what is below unless it says otherwise.

v1 is for trying on the device. It covers the launcher, the Memos and
Tasks lists and Files' ([files.md](files.md)). Dialogs, Preferences, Datebook,
Books and the other apps come later (below).

## The setting

Preferences > Screen > Floating Bar > **Bar**, the panel's first row, push buttons
([launcher.md](launcher.md#the-buttons-panel)):

- **Button Bar** (the default): the bar as it has always been, 80 px tall
  with 4, 5 or 6 equal slots ([launcher.md](launcher.md#the-device-bar)).
- **5-way Nav**: a 96 px bar with the 5-way control, a square 96 px on a
  side, in its middle, and four slots of 96 px, two each side. The app area
  becomes 480 x 704 upright, 704 x 480 turned.

With 5-way Nav the panel hides the slot count (it always has four) and its
Bar group shows its four slots, the control between the second and third.
They are slots of their own: each layout keeps its slots' actions, so going
back to Button Bar brings that bar back as it was. Their defaults are **Menu, Keyboard |
control | Esc, Time**. Up and Down leave the default bar, since the control
moves up and down, and Home stays on the bottom button. The rule that Home
stays on a control the device shows holds across the layouts, but a
change of layout is never refused (owner, 2026-12-07: "bar layout can be a
top level choice and it should not be possible to get blocked"). When the
controls the new layout shows would have no Home, the bottom button takes
it: it is on the device in every layout, and has Home by default, where
Palm's Home key sat. The panel's Home line says "Home moved to the bottom
button.", and the log `ui: buttons home_given control=bottom_button
why=bar_layout`. The hidden slots keep their Home, so the other layout
comes back as it was. Default on the panel goes back to Button Bar. A change of layout lays the screen
out again for the new area, each list keeping its first item, with one full
refresh, as the black border does.

Settings format 12 stores the layout and the 5-way Nav's four actions at
the record's end; older records load as Button Bar with the default four.
`settings.txt` keeps the words it had: `bar-layout: Slots` (Button Bar) or
`Navigator` (5-way Nav), and `nav-slot-1` to `nav-slot-4`.

## The control

Drawn at rest only: four white triangles at equal reach and a ring in the
middle, on the bar's black. It never shows that a move landed (owner, round
2: "not sure we have to show a move for the first round"); the focus moving
on screen is the sign.

A contact that starts anywhere on its square does nothing when the finger
lands. When it lifts, `classifyNav()` (`src/ui/flick.h`) compares where it
started with the last point the touch controller reported and how long it
was down, on the screen as the reader holds it:

- down for more than 600 ms (`kFlickMaxMs`): nothing (`slow`);
- otherwise the longer axis says which way (a tie goes up or down), and it
  is a flick that way if it travelled at least **24 px** (`kFlickUpMinPx`),
  or **8 px** (`kFlickDownMinPx`) toward the screen's edge the bar sits on
  (`flick`);
- otherwise, if it moved at most 16 px each way (`kTapMaxAcrossPx`), a
  tap: **Go** (`tap`). A tap anywhere on the square is Go; its edges take
  no taps of their own (owner, round 2: flicks, and a tap in the middle);
- otherwise nothing (`short`).

Why one direction needs less travel: the control meets the screen's edge
where the bar is, and a finger running off the glass stops being reported a
few pixels on. The Scroll slot's log showed that for flicks down
([launcher.md](launcher.md#scroll-an-experiment)): 8 to 38 px of travel.
Upright the short way is down; turned right edge up, the reader's right;
right edge down, the reader's left. Left and right had never been measured
when these were set.

Every contact on the control is logged when it lifts, for tuning from the
device's log:

    ui: nav start=240,752 end=240,712 dx=0 dy=-40 ms=120 result=up reason=flick

Turned, the bar is a 96 px strip as the Button Bar is, the square in its
middle, and each slot keeps its place on the device
([orientation.md](orientation.md)): right edge up, Menu at the strip's
bottom and Time at its top. Up on the control is the reader's up.

## Esc

A new action, **Esc**, that any control can take (it is in every Buttons
action list, upright two columns of six). It lets go of the focus: nothing
focused, the screen as it was before the first move (owner, round 1:
"blur/esc goes to nil focus for v1"). With nothing focused it does nothing
(`ui: esc nothing_focused`).

Its icon is an arrow going up and to the left with an open head, 2 px
strokes (owner's choice, round 3, option A). It is `drawEscIcon()` in
`src/ui/icons.cpp`, alone, so the word "Esc" can replace it there if the
arrow reads badly on the device.

## Focus

The focused item is drawn **inverted with 3 px corners** (`kFocusRadius`,
`src/ui/focus.h`): on the launcher a block over the icon and its label,
centered on both, with even margins above the icon and below the label; in
the Memos, Tasks and Files lists the row, from 8 px in to the scroll bar.

The block keeps **8 px from the screen's edges** (`kFocusEdgeGap`, owner,
round 3). The grid does not move: a block that would come closer is drawn
smaller by the same amount on both sides, so it stays centered on its item
(owner: "ensure that the selection graphic is symmetric over the icon").
On the launcher that is the first column's cells, upright and turned.

What moves it (`focusStep()`, `App::navigate()`):

- **With nothing focused**, Go or any flick focuses the first item on the
  page, and opens nothing.
- **A flick** moves to the next item that way in the same row or column.
  Where there is none, the move stops and nothing is redrawn: right at a
  row's end, left at its start, down into a shorter row with nothing below.
  Nothing wraps (the coordinator's default for v1).
- **In a list longer than a page** (and a launcher of more than a page),
  down from the page's last row turns to the next page and focuses its
  first row, in the same column; up from the first row turns back and
  focuses the last (owner, round 1, 4c: A).
- **Go** opens the focused item as a tap would: an app opens (at once: its
  cell already shows inverted, so the tapped cell's first refresh is not
  needed), a memo opens, and a task opens its Details, as Details… does.
- **Esc** lets go.
- **Leaving the screen** lets go: opening an app or a memo, Home, a page
  turned by other means (a side button, the scroll bar, Up or Down), or a
  tap anywhere on the screen. A menu or popup opened over the focus keeps
  it; a flick while one is open closes it, as a tap outside does.

The owner's launcher example: Go focuses Calc; right, right, down moves to
Clock, Datebook, then Reader below it; Go opens Reader; Esc instead lets
go.

On a screen that takes no focus (every other screen in v1, and Tasks while
a task is typed, and any screen with the keyboard open), up and down turn
the page as Up and Down do, and left, right and Go do nothing
(`ui: nav ignored why=no_focus`). With a dialog open the control does
nothing (`why=dialog`).

The log says each step: `ui: focus item=3 move=right`, `ui: focus stop
item=8 move=right`, `ui: focus go item=7`, `ui: focus clear why=esc
from=bar`, `ui: focus clear why=left`. The App's description (`ui: shown`
lines, `dev screen`) ends ` focus=N` while item N is focused.

## What a move costs

Each move that lands is one fast refresh, about 0.6 s, the same as any tap
that changes the screen. On the panel only the two items' pixels change:
the old block goes back to black on white and the new one inverts; the bar
and everything else are drawn the same. A move that stops, and Esc with
nothing focused, ask for no refresh. A move past a page's edge is one fast
refresh for the new page with its item focused. Go is what a tap on the
item costs, less the launcher's inverted-cell refresh.

The App draws the whole screen for each (it has no band for a block, as it
has for the cursor's line). A windowed refresh of only the two blocks would
save about 40 ms of the 0.6 s ([display.md](display.md)), so it was not
worth a second drawing path for v1.

## Later

Designed for, not built: a dialog's buttons (a 3 px ring with a 3 px gap,
round 2), Preferences, Datebook, Books and the other apps; Esc
stepping up a level; flicks scrolling a page that is longer than the
screen. A screen joins by giving its page's items to `App::focusPage()` in
reading order, `cols` across, each with a key that names it in the whole
list, and saying what Go does in `App::goFocused()`. A layout that is not
a grid would bring its own step function beside `focusStep()`.

## Trying it

The simulator's `FLICK:x,y,x2,y2[,ms]` step and developer mode's
`dev flick X Y X2 Y2 [MS]` ([developer-mode.md](developer-mode.md)) make a
contact that lifts somewhere else. Upright with 5-way Nav, the control's
middle is (240, 752): `dev flick 240 752 240 712` is up, `dev flick 240
752 240 764` down, `dev flick 240 752 280 752` right, `dev tap 240 752`
Go.
