# Scrolling by dragging, and flicking a page

A list of many pages turns a page at a flick up or down anywhere on it
([below](#flicking-a-page)), and scrolls by dragging near its right edge. The thin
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
- **Held still** for 250 ms, it is a drag too. The bar shows at once, at the
  page that is showing, wherever the finger is, and follows the finger once
  it has moved the 12 px. Lifted before that, it changes nothing.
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

## Flicking a page

Anywhere else on the list, a flick turns one page, so that paging needs
neither the strip nor the device bar's Up and Down. It was the first step
to a screen with no device bar, which went on 2026-12-25
([without-the-device-bar.md](without-the-device-bar.md)).

- **Where:** wherever the strip is (the screen draws the thin scroll bar,
  and nothing is open over it), from the scroll bar's top to its bottom,
  left of the strip. The title row above it (which opens the menu bar)
  and the keyboard or the action bar below it take their taps as they
  always did. The memo and note
  editors, a book's page and the dialogs keep their own touch.
- **Which way:** a flick up shows the next page, as the list follows the
  finger up; a flick down the page before. This is WxOS's way
  ([wxos.md](wxos.md#paging)). It was the opposite of the device bar's
  Scroll slot (retired with the bar), where a flick up was Page up: the
  slot was a button that pointed, and the list is something the finger
  pushes.
- **A flick** is decided when the finger lifts, by `classifyNav()`'s rules
  with no short direction (`flick.h`): at least 24 px up or down, more up
  or down than across, down at most 600 ms. A flick across does nothing.
  On the first or last page, one past the end does nothing; in Datebook it
  goes to the next or previous day, as Up and Down do.
- **A touch there waits,** as one in the strip does, so that a flick that
  starts on a row does not also open the row. One that stays within 16 px
  of where it came down is a tap there, taken **when it lifts**, or **once
  it has kept still for 200 ms**, whichever comes first. A quick tap is
  down for well under 200 ms, so it costs that much and no more; a slow
  press is not left waiting for its lift. A tap that was taken by keeping
  still does nothing more when it lifts, even if the finger then moved.
- **Away and back:** a finger that went further than 16 px and came back
  is neither a tap nor a flick, and does nothing.
- **Anything else that happens ends it,** with nothing done: another touch,
  a button, sleep, or the firmware saying the lift will not come. A screen
  changed under it (a dialog opening, the screen turned) makes its lift do
  nothing.

A list of one page has no scroll bar, so there a tap acts as the finger
comes down, as everywhere else in PxOS.

## The bar

White, 76 px wide, with a 2 px line down its left, and the thin bar's arrows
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
- A page the finger is only passing is not drawn. Its refresh would show the
  page after the finger had left it, and hold up the one where it stops. So a
  step waits while the finger would be more than half a page away, or 50 px
  in a long list, by the time a refresh was done at the speed it has. Once it
  has been slower than that for 50 ms, the step is drawn. A drag that slow
  all along never waits, none waits more than 600 ms, and a lift never does.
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
| `kScrollRestMs` | how long a finger that keeps still is a tap | 250 ms |
| `kScrollShowMs` | how long a drag lasts before the bar shows | 120 ms |
| `kScrollAheadMs`, `kScrollSpeedMs` | how far ahead it looks for where the finger will be, and how far back for its speed | 400, 60 ms |
| `kScrollNearPx` | as far away as that, and a step waits, where half a page is less | 50 px |
| `kScrollSettleMs` | how long a finger has been slow before a step that waited is drawn | 50 ms |
| `kScrollHoldMs` | the longest a step waits | 600 ms |
| `kScrollStickPx`, `kScrollStickPagePx` | how far past a page's part the next is taken; how tall a page must be for that | 4, 16 px |
| `kScrollSlideOffPx` | how far left of the bar lifting changes nothing | 44 px |
| `kScrollDropMs` | silence that ends it | 30 s |
| `kWideBarMiddle` | where the track and the arrows are across it, from its left | its middle, 38 px |
| `kWideBar...`, `kScrollHandle...`, `kScrollCaret...`, `kScrollGrip...` | the bar's other parts | |
| `kScrollThumbMinH` | the thin bar's thumb, at least | 12 px |

A screen that wants the strip for itself is named in `App::dragsToScroll()`
(`src/ui/app_scroll.cpp`); it gives up flicks on its content too.

The flick's numbers are in `src/ui/flick.h`: `kFlickUpMinPx` (24 px, here
either way), `kTapMaxAcrossPx` (16 px), `kFlickMaxMs` (600 ms), and
`kContentRestMs` (200 ms), how long a finger kept still waits before it is
a tap. All four are guesses on this panel; the `ui: contact` lines are how
to tune them.

## The log

Pages count from 1. Nothing in it says what is in the list.

| Line | When |
|---|---|
| `ui: scroll start why=move page=1 pages=8 waited_ms=105` | a touch became a drag, so long after it came down, by moving, or by keeping still: `why=hold` |
| `ui: scroll step page=5 pages=8 held_ms=160` | the bar drawn, after it waited so long for the finger to slow with the panel free; the `ui: shown` line after it has `drawn=bar` |
| `ui: scroll end why=lift from=1 to=5 pages=8 moved=276 passed=4 drawn=1 held=1 held_ms=500 ms=2035` | it ended: how far down the finger went, how many pages it passed, how many of them were drawn, how many steps waited and how long in all, drawn in the end or not, and how long after it started. `why` is `lift`, or what ended it: `touch`, `key`, `redraw`, `changed`, `sleep`, `lost`, `no_lift` |
| `ui: scroll shown n=12 lift_ms=600` | the page is on the panel, so long after the lift |
| `ui: scroll tap waited_ms=80` | a touch there was a tap, so long after it came down |
| `ui: contact from=200,500 to=200,387 held_ms=90 move=up reason=flick` | a contact on the list lifted, where it came down and lifted in the area's coordinates: `move` is `up` (the next page), `down`, `left`, `right`, `go` (a tap there) or `none`, and `reason` is `flick`, `tap`, `short`, `slow`, `wandered` (went away and came back), `tapped` (taken already by keeping still) or `changed` (the screen changed under it). A page turned is the `ui: page to=2/8` line after it |
| `ui: contact tap why=hold at=200,400 held_ms=200` | one kept still was taken as a tap, so long after it came down |
| `ui: contact dropped why=key` | one was ended before it lifted, by a button (`key`), another touch (`touch`), `sleep`, or its lift missed (`no_lift`) |

## Over the cable

With [developer mode](developer-mode.md) on, a drag a step at a time, and
what is on the screen after each:

```
.pio-core/penv/bin/python scripts/device.py --out ~/pxos-shots \
  "down 462 150" "move 462 400 600" "shot bar" "up" "shot after"
```

`flick 462 150 462 500 90` is a quick one; `flick 200 500 200 380 90`, left
of the strip, turns to the next page. The finger stays down from one
run of `device.py` to the next, for the 30 s.

## Where it is

`src/ui/scroll_drag.h` is the touch, the page and the bar's parts, with
nothing of the App in it. `src/ui/app_scroll.cpp` is the App's side, and
`chrome::wideScrollBar()` draws the bar. `loop()` in `src/main.cpp` gives the
App the finger's place each pass (`App::move()`) and asks it for a step when
the panel is free. The Reader's line of a book is dragged by the same rules
([reader.md](reader.md#the-strip)). The tests are `test/host/test_ui_scroll.h` and
`sim/scenarios/ui-scroll.txt`.

A flick on the list is `ContentFlick` and `classifyContent()` in
`src/ui/flick.h`, and the end of `app_scroll.cpp`. A tap by keeping still
goes through the input queue as a press does: `App::move()` notices it,
`followTouch()` in `src/main.cpp` queues it, and `App::restTap()` takes it.
Its tests are the `content_flick*()` cases in `test_ui_scroll.h` and
`sim/scenarios/ui-flick-content.txt`.
