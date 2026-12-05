# The black border

The X4's bezel covers a few pixels at the panel's edges (not measured
yet). Anything drawn near an edge looks flush with the bezel: a popup
8 px from the top lines up with it seen straight on. The owner,
2026-12-04: "add a Display pref to Prefs. in it offer a toggle for a
"black border" all the way around the UI. start with 8 px. maybe we'll
make it a variable later."

Checked in the host tests and the simulator only; not yet on the device.

## What it does

- **Preferences > Display** has one row, **Black border:**, a picker of
  Off and On, as the Light panel's Light row is. Off by default. Display
  is under Device on Preferences' index, first (Display, General, Light,
  Storage, Wi-Fi); the Panel menu lists it there too. It sits with Light,
  the screen's other panel.
- **On** draws an 8 px black frame around the whole 480 x 800 image,
  upright and turned, on every screen: the device bar, menus, popups,
  dialogs, the keyboard and the keyboard strip. The width is one named
  constant, `chrome::kBorderW` in `src/ui/chrome.h`.
- **Choosing On or Off** closes the popup and redraws the whole screen
  once with a full refresh. Each list keeps its first item on screen, as
  when the screen turns.
- **It is stored** with the other settings (format 9 adds its byte; older
  records load with it off) and in a snapshot's settings as
  `black-border: On` or `Off`. A restore that changes it lays the screen
  out again as choosing it does.
- **Logs:** `ui: popup open kind=black_border`, then
  `ui: black_border=on why=preferences` (or `off`, or `why=restore`).

## Inset, not covered

The interface is laid out inside the frame, so nothing is hidden under
it and a tap goes to what is drawn where it lands.
[layout.md](layout.md#the-black-border) has the details. In short:

- **The app area shrinks.** Every screen already lays out in the app area,
  through `App::area()` and `App::areaRect()`, and already copes with
  areas of several sizes: 480 x 720 upright, 720 x 480 turned and 468 x
  480 beside the keyboard strip. With the frame on, the area is 8 px
  smaller on each side that meets the screen's edge: 464 x 712 upright,
  712 x 464 turned. Drawing and taps both go through the area, so they
  stay matched.
- **The device bar stays put.** Its slots sit over the device's touch
  zones, so it keeps its place and size (design axiom 3, what stays the
  same stays still). The frame is drawn over its outer 8 px, which are
  black already, so the bar looks the same either way. Its icons and the
  clock are centered in their slots and clear of the frame.
- **Dialogs keep their place on the screen.** Upright they were drawn 8 px
  from the screen's left and right edges, the frame's width, so they fit
  inside it where they are. Their sides now meet the frame. Turned they
  are centered in the area as before.
- **Popups and menus** keep the 8 px gap they keep to the area's edges,
  now to the frame.
- **Screens laid out for a fixed 480 px width** (Preferences' panels,
  Timer) are centered across the narrower area, as they are centered
  turned, and upright give up 8 px of blank margin on either side. Sync's
  upright layout keeps its 16 px left margin, and its rules and lines end
  at the frame on the right. The other screens lay out for the area's
  width as they do turned.
- **The keyboard and the strip keep their place on the screen.** The
  blank outer sides of their edge keys go under the frame.
- **A tap on the frame** is taken where the area meets it, so what is drawn
  along the area's edge (the edge keys, the title tab, a list's first
  column) keeps the frame's pixels as part of its target.
- **The sleep screen** is black to its edges already, so the frame changes
  nothing there; it is not drawn over it.
- **The timer's blink** inverts the screen; the frame stays black.
