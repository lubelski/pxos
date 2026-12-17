# WxOS: a second shell on the same device

WxOS is a second interface for the X4 Pro, built beside PxOS in this
repository. PxOS keeps its Palm-style shell. WxOS takes its patterns from
webOS and from what an e-paper screen is good at. The two are parallel
tracks: each has its own shell and its own build, and they share everything
below the interface.

This page records what the design rounds of 2026-12-16 decided, what is
still open, and what the first build covers. Nothing here has run on the
device. Where a number is given without a source it is a starting point,
not a measurement.

## What is shared and what is not

Shared with PxOS, unchanged: the record store, storage and the microSD
card, power, the clock, sync, the drawing layer (`ui/gfx`), the simulator
and the host tests.

WxOS's own: its shell, its type sizes, its menus, and each app's screens.
An app's data and logic are shared where they are already separate from its
screens (`calc`, `datebook`, `memos`, the store).

Kept from PxOS as goals: drawing in 1 bit almost everywhere (gray may come
for images), paging rather than smooth scrolling, the thin scroll bar, and
apps that live on the microSD card.

Dropped: the title tab and menu bar, the device bar at the bottom, 5-way
navigation and item selection, and the font families a person chooses
between.

## The three places

- **Home** is a row of cards, one for each open app, turned by a flick
  sideways. A tap opens a card and a flick up closes it. Cards have no
  shadow. Under the row, the favourites and a mark for the launcher run
  along the bottom.
- **The launcher** is a sheet over Home with every app in it, A to Z, and a
  search field. It has no categories and no pages. It turns by a flick up
  when the apps do not fit. It closes by its X button, by a tap on the area
  above the sheet, and by the pad below the screen.
- **An app** fills the screen under the top bar.

The pad below the screen goes Home from an app. Proposed, not decided, and what
the first build does: from Home it opens the launcher, and a long press anywhere raises the favourites
over the app.

## The top bar

Two lines. The status line is 24 px: the time in the centre, the battery at
the right. Under it the app's line holds a large title at the left and an
ellipsis of three circles at the right, with a 2 px rule below.

The title is only a title. The app's menu is behind the ellipsis. A
category or other filter is an item in that menu. Proposed, not decided,
and what the first build does: when a filter is chosen its name shows
beside the title as plain text, in Small on the title's baseline.

The device's menu (light, Wi-Fi, dark, turning the screen, sleep) opens
from the status line.

## Menus

One widget serves both menus.

- The first menu is a popover: a white box with a solid black shadow, 4 px
  right and below, and a small caret that points at what opened it.
- Between options: a stippled 1 px line that stops short of the box's
  sides. Between sections: a solid rule from edge to edge.
- An item that leads on shows its current value, then a chevron.
- A deeper menu is a new layer over the first. It starts on the row that
  opened it, steps sideways, and has a compact centred title, no caret and
  no back row. The row that opened it stays in view, marked with a stipple
  fill. The layer below stays where it was. A tap on it closes the layer
  above.
- A layer's content does not change in place. Depth is always another
  layer.

Open: whether the box's border and section rule are 2 px or 1 px (drawn at
2), and whether the current choice in a layer is marked by the stipple fill
or by a tick (drawn with the fill).

## Paging

A flick up or down on content turns a page, decided when the finger lifts,
by `ui/flick.h`. The first build uses its `classifyNav()` with no short
direction: a flick needs 24 px whichever way it goes, and a contact that
moves no more than 16 px is a tap where it came down. PxOS's Scroll slot
takes a flick down at 8 px, because the slot sits on the glass's bottom
edge; content in the middle of the screen has no such edge, and at 8 px a
careless tap would turn the page. The scroll bar
is PxOS's thin one with an arrowhead at each end, shown only when there is
more than one page. The arrowheads are marks, not buttons. A drag in the
screen's right edge still jumps a long way, as in PxOS.

A scroll bar beside a menu's shadow reads poorly. That is accepted for the
first version.

## Type

Five sizes, used by apps directly. They are not a preference, unless an app
offers one of its own.

| Name | Line | Use |
|---|---|---|
| Display | 64 px | digits and a few marks |
| Title | 32 px | the app's title, headings |
| Main | 28 px | lists and text |
| Small | 22 px | secondary lines |
| Mini | 18 px | status line, captions |

The line heights are the design's. Each size still has to be drawn as a
1-bit font. Until then a build may stand in the nearest PxOS font and say
so. The first build's stand-ins (`src/wx/type.h`): Display is Digits
Medium (a 58 px line, figures only), Title Classic Bold (33), Main Classic
Standard and Bold (33), Small Compact (22), and Mini Glance (16, which has
no % or ellipsis). Each is placed in the design's line by its capitals. The Reader keeps 1-bit fonts by default. A reader with smoothed fonts
is planned for a later revision.

## Search

Typing in the launcher lists the apps that match, then what is inside apps.
Proposed, not decided: Memos, Tasks, Datebook and Contacts first. Each
letter redraws the list above the keyboard.

## Not designed yet

The keyboard, dialogs and alerts, notices, a turned screen, and the
Reader's own bars.

## Not known until tried

- How a flick read at lift feels with a fast refresh of about half a
  second, and whether the touch panel reports a touch that starts in its
  last 20 px. Only the device can answer these.

## What the first build settled

Both answered in the simulator's and host tests' pixels
(`test/host/test_wx.cpp`, `wx-thumbnails.png` and `wx-home-*.png`).

**Whether a card can be the app's screen made smaller.** Three ways were
drawn, the card 288 x 480, the screen at 0.6:

- Scaled: the screen averaged down and cut at half. Text in Main and Title
  stays readable, since their 3 px strokes keep more than half their ink.
  But a 1 px rule falls across two rows of the card at most places, each
  less than half covered, so about half the list's rules vanish, and which
  ones depends on where the row falls. The status line's Mini time turns
  to a smudge.
- Dithered (Atkinson's error diffusion): every rule survives as a dotted
  line and the text is still readable, a little ragged. It needs nothing
  of the app.
- Drawn again at card size, in Mini: crisp, every line where it should
  be, and smaller text than the scaled ways, since Glance is a 16 px line.
  It needs a card drawing for each app.

The build draws Memos' and Tasks' cards again (Drawn) and any other app's
screen made smaller and dithered. Scaling needs a second 480 x 800 tone
buffer (384,000 bytes) while each card is drawn; drawing again needs none.

**What a card is in memory.** PxOS keeps nothing of an app once it is left
but a few numbers of its place (`App::saveAppState()`: Memos' memo, cursor
and list page and category; Tasks' the same), in an app preference record
of the kind Unsaved, and opens it there again. A WxOS card is the same: the
app and its place (`wx::Card`: the category its list shows and its page),
a few bytes. Its picture is drawn again from the store each time Home is
drawn, so it never shows what is no longer so, and no picture is kept. A
picture kept would be 17,280 bytes a card at 1 bit; keeping one would only
pay once drawing an app's card again is slower than a refresh.

## The first build

Simulator and host tests only. The status line, the card row, the launcher
grid, Memos and Tasks under the new top bar, the ellipsis menu with its
Category and Sort by layers, and flick paging. Opening or editing a record,
search, the device's menu, sleep, and settings are not built. A device
build compiles (`pio run -e x4pro-wx`) and has not run on a device.

Geometry is the design's round 3 (rows J and K): the menu's layer starts
halfway down the row that opened it and steps 46 px toward the middle; the
list's rows are 56 px, eleven a page; the scroll bar's arrowheads are 9 px
across, its rail 1 px and its thumb 5 px. The launcher shows PxOS's 60 px
icons in the design's 64 px squares, and the favourites PxOS's icons too.

Seen once drawn in real pixels:

- Tasks' due-date headings take a whole 56 px row each, so a page shows
  fewer tasks than its eleven rows suggest.
- A layer over the first menu hides the lower half of the row that opened
  it, its label included; the stipple marks what is left of it.
- The light stipple that marks a row (one pixel in eight) reads faint in
  1 bit; a denser one would mark more and crowd the text.
- The scroll bar and a menu's shadow still touch at the screen's right
  edge, as accepted for the first version.
