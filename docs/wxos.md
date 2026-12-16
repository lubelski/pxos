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

The pad below the screen goes Home from an app. Proposed, not decided: from
Home it opens the launcher, and a long press anywhere raises the favourites
over the app.

## The top bar

Two lines. The status line is 24 px: the time in the centre, the battery at
the right. Under it the app's line holds a large title at the left and an
ellipsis of three circles at the right, with a 2 px rule below.

The title is only a title. The app's menu is behind the ellipsis. A
category or other filter is an item in that menu. Proposed, not decided:
when a filter is chosen its name shows beside the title as plain text.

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
as `ui/flick.h` already decides it for PxOS's Scroll slot. The scroll bar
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
so. The Reader keeps 1-bit fonts by default. A reader with smoothed fonts
is planned for a later revision.

## Search

Typing in the launcher lists the apps that match, then what is inside apps.
Proposed, not decided: Memos, Tasks, Datebook and Contacts first. Each
letter redraws the list above the keyboard.

## Not designed yet

The keyboard, dialogs and alerts, notices, a turned screen, and the
Reader's own bars.

## Not known until tried

- Whether a card can be the app's screen made smaller. A 480 px screen
  scaled to 0.6 in 1 bit may not stay readable. The other ways are to draw
  the app again at card size in Mini type, or to scale and dither.
- What a card is in memory: an app that keeps its state when left, or a
  picture of its last screen.
- How a flick read at lift feels with a fast refresh of about half a
  second, and whether the touch panel reports a touch that starts in its
  last 20 px. Only the device can answer these.

## The first build

Simulator only. The status line, the card row, the launcher grid, Memos and
Tasks under the new top bar, one ellipsis menu with a Category layer, and
flick paging. It answers the first two questions above and gives renders to
judge the rest by.
