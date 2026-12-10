# The black border

The X4's bezel covers a few pixels at the panel's edges, a different
amount at each edge (not measured yet). Anything drawn near an edge looks
flush with the bezel: a popup 8 px from the top lines up with it seen
straight on. The owner, 2026-12-04: "add a Display pref to Prefs. in it
offer a toggle for a "black border" all the way around the UI. start with
8 px. maybe we'll make it a variable later." Then, after using it on the
device, 2026-12-05: "the top is perfect at 8px. the right and left
probably need 4px. we should just add settings all 4 sides each. 4px 8px
12px. as options."

Checked in the host tests and the simulator only; not yet on the device.

## What it does

- **Preferences > Display** has "Black border:" on a line of its own,
  then four rows, **Top:**, **Bottom:**, **Left:** and **Right:**, each a
  picker of Off, 4 px, 8 px and 12 px. Every edge is Off by default.
  Display is under Device on Preferences' index, first (Display, General,
  Light, Storage, Wi-Fi); the panel picker lists it there too. It sits with
  Light, the screen's other panel. "Bottom border:" in Block's Bold is
  wider than any panel's label column, so the heading names the border
  once and the rows name the edges, as the Keyboard panel's "Show
  lowercase letters:" has a line of its own.
- **The edges are the device's own,** named as it is held upright. The
  bezel is physical, so when the screen turns each edge keeps its width
  and the interface's inset follows it: held right edge up, the device's
  right edge is the reader's top, its left edge the bottom, its top edge
  the left, and its bottom edge, with the device bar, the right. Right
  edge down is the opposite quarter turn.
- **A width** draws that many pixels of black along that edge of the
  whole 480 x 800 image, on every screen: the device bar, menus, popups,
  dialogs, the keyboard and the keyboard strip. The widths are
  `kBorderWidths` in `src/ui/settings.h`.
- **Choosing a new width** closes the popup and redraws the whole screen
  once with a full refresh. Each list keeps its first item on screen, as
  when the screen turns. The width already set closes the popup as any
  choice does.
- **It is stored** with the other settings: format 10 holds each edge's
  width in pixels, four bytes in place of format 9's one. A format 9
  record with the border on loads as 8 px on every edge, the frame it drew;
  off loads off. Older records load with it off. A snapshot's settings
  have `black-border-top: 8 px`, then `-bottom`, `-left` and `-right`
  (`Off`, `4 px`, `8 px`, `12 px`); an older snapshot's
  `black-border: On` restores as 8 px on every edge. A restore that
  changes it lays the screen out again as choosing it does.
- **Logs:** `ui: popup open kind=black_border control=N` (N the edge: 0
  top, 1 bottom, 2 left, 3 right), then
  `ui: black_border top=8 bottom=12 left=4 right=4 why=preferences` (or
  `why=restore`), each edge's width in pixels.

## Inset, not covered

The interface is laid out inside the border, so nothing is hidden under
it and a tap goes to what is drawn where it lands.
[layout.md](layout.md#the-black-border) has the details. In short:

- **The app area shrinks.** Every screen already lays out in the app area,
  through `App::area()` and `App::areaRect()`, and already copes with
  areas of several sizes: 480 x 720 upright, 720 x 480 turned and 468 x
  480 beside the keyboard strip. With a border, each side of the area that
  meets the screen's edge moves in by that edge's width. Drawing and taps
  both go through the area, so they stay matched.
- **The device bar stays put.** Its slots sit over the device's touch
  zones, so it keeps its place and size (design axiom 3, what stays the
  same stays still). The bottom edge's border is drawn over its outer
  pixels, which are black already, so upright the bar looks the same.
  Turned at 12 px, the tip of the open keyboard's icon (3 px) goes under
  it; at 8 px nothing does.
- **Dialogs** upright keep their place down the screen and are centered
  across the area. They are 464 px wide, drawn 8 px from the screen's
  edges, so with left and right adding up to 16 px or less they fit, an
  even gap each side; with more, as 12 px on both sides, their outer
  4 px go under the border. Turned they are centered in the area as before.
- **Popups and menus** keep the 8 px gap they keep to the area's edges,
  now to the border.
- **Screens laid out for a fixed 480 px width** (Preferences' panels,
  Timer) are centered across the narrower area, as they are centered
  turned, and give up some of their blank margin on either side.
- **The keyboard and the strip keep their place on the screen,** whatever
  the sides' widths; they are not centered in the area. The blank outer
  sides of their edge keys go under the border.
- **A tap on the border** is taken where the area meets it, so what is
  drawn along the area's edge (the edge keys, the title tab, a list's first
  column) keeps the border's pixels as part of its target.
- **The sleep screen** is black to its edges already, so the border
  changes nothing there; it is not drawn over it.
- **The timer's blink** inverts the screen; the border stays black.
