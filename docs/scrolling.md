# Scrolling by dragging

A list of many pages scrolls by dragging near its right edge. The thin
scroll bar is good for reading and too thin to touch, so a drag there shows
a wide one over the list, and in it the page that letting go would turn to.
The list does not change until the finger lifts.

To try on the device: every number below is a guess.

## The touch

- **The strip** is the last 44 px of the app area, from the top of the thin
  scroll bar to its bottom. It is there wherever a screen draws that bar:
  there is more than one page, and nothing is open over it. The memo and
  note editors have none, nor has a book's page, nor a list in a dialog.
- **A touch there waits.** Everywhere else PxOS acts as a finger comes down.
  In the strip, 12 px of movement, more up or down than across, is a drag.
  Lifted before that, it is a tap, which then does what it always did: an
  arrow, a row, a button.
- **The page** is the one whose part of the bar the finger is beside, the
  first or the last past its ends. Where a page's part is at least 16 px
  tall, the finger goes 4 px past it before the next one is taken.
- **Off to the left,** 44 px past the bar, the handle goes back to the page
  that was showing, and lifting there changes nothing.
- **Anything else that happens ends it,** with nothing chosen: another
  touch, a button, a dialog, the timer, sleep, the list read again, or 30 s
  with no word of the finger.

In a list of so many pages that some have no pixel of the bar, a drag gets
near, and the arrows and the buttons do the rest.

## The bar

White, 88 px wide, with a 2 px line down its left, and the thin bar's arrows
and track down its middle. The handle is as tall as one page is of the bar,
at least 100 px. Where a page is less than that, a caret on the handle's
right is at the middle of the page's own part, where a finger kept to the
left does not hide it. At the bar's ends it stops on the handle's straight
edge. One outline goes round both, and three lines across the handle say
that it can be dragged.

The thin bar's thumb is at least 12 px tall, which in a list of 167 pages
would be 3.

## Few refreshes

A fast refresh takes the panel about half a second, whatever its size. So:

- The finger is followed while the panel is busy, and only the App's idea of
  the page changes. At the end of a refresh `App::scrollStep()` draws the
  page it is at then, if it is not the one drawn last. Pages passed on the
  way are never drawn.
- The bar is not drawn until a drag has lasted 120 ms. A quicker one goes
  straight to its page.
- A step draws the bar's rectangle and nothing under it, since it covers
  that.
- A lift during a step's refresh draws the page then, and the panel starts
  on it as soon as it is free.
- No full refresh comes in the middle: the one that comes every few closes
  of a menu or a dialog needs one to be open, which ends the drag.

## To tune

All at the top of `src/ui/scroll_drag.h`.

| Constant | Is | Now |
|---|---|---|
| `kScrollStripW` | the strip's width | 44 px |
| `kScrollDragPx` | movement that makes it a drag | 12 px |
| `kScrollShowMs` | how long a drag lasts before the bar shows | 120 ms |
| `kScrollStickPx`, `kScrollStickPagePx` | how far past a page's part the next is taken; how tall a page must be for that | 4, 16 px |
| `kScrollSlideOffPx` | how far left of the bar lifting changes nothing | 44 px |
| `kScrollDropMs` | silence that ends it | 30 s |
| `kWideBarMiddle` | where the track and the arrows are across it, from its left | its middle, 44 px |
| `kWideBar...`, `kScrollHandle...`, `kScrollCaret...`, `kScrollGrip...` | the bar's other parts | |
| `kScrollThumbMinH` | the thin bar's thumb, at least | 12 px |

A screen that wants the strip for itself is named in `App::dragsToScroll()`
(`src/ui/app_scroll.cpp`).

## The log

Pages count from 1. Nothing in it says what is in the list.

| Line | When |
|---|---|
| `ui: scroll start page=1 pages=8 waited_ms=105` | a touch became a drag, so long after it came down |
| `ui: scroll step page=5 pages=8` | the bar drawn; the `ui: shown` line after it has `drawn=bar` |
| `ui: scroll end why=lift from=1 to=5 pages=8 moved=276 passed=4 drawn=2 ms=2035` | it ended: how far down the finger went, how many pages it passed, how many of them were drawn, and how long after it started. `why` is `lift`, or what ended it: `touch`, `key`, `redraw`, `changed`, `sleep`, `lost`, `no_lift` |
| `ui: scroll shown n=12 lift_ms=600` | the page is on the panel, so long after the lift |
| `ui: scroll tap waited_ms=80` | a touch there was a tap, so long after it came down |

## Over the cable

With [developer mode](developer-mode.md) on, a drag a step at a time, and
what is on the screen after each:

```
.pio-core/penv/bin/python scripts/device.py --out ~/pxos-shots \
  "down 462 150" "move 462 400 600" "shot bar" "up" "shot after"
```

`flick 462 150 462 500 90` is a quick one. The finger stays down from one
run of `device.py` to the next, for the 30 s.

## Where it is

`src/ui/scroll_drag.h` is the touch, the page and the bar's parts, with
nothing of the App in it. `src/ui/app_scroll.cpp` is the App's side, and
`chrome::wideScrollBar()` draws the bar. `loop()` in `src/main.cpp` gives the
App the finger's place each pass (`App::move()`) and asks it for a step when
the panel is free. The tests are `test/host/test_ui_scroll.h` and
`sim/scenarios/ui-scroll.txt`.
