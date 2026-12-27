# Display

Preferences > Screen holds the screen's own settings: under Appearance,
the appearance, Light or Dark ([below](#appearance)), the orientation
([orientation.md](orientation.md)) and the sleep screen; under
Frontlight, the light ([light.md](light.md)); and under Layout, the black
border and the floating bar, each a row that opens a page of its own.
Until 2026-12-27 the appearance, the sleep screen and the black border
were a Display panel, and the light a Light panel.

## The black border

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

### What it does

- **Preferences > Screen > Black Border** is a page of four rows,
  **Top:**, **Bottom:**, **Left:** and **Right:**, each a picker of Off,
  4 px, 8 px and 12 px. Every edge is Off by default. The Screen panel's
  Black border row, under Layout, opens it and shows Off, the width all
  four edges share, or Custom. "Bottom border:" in Block's Bold is wider
  than any panel's label column, so the page names the border once and
  the rows name the edges.
- **The edges are the device's own,** named as it is held upright. The
  bezel is physical, so when the screen turns each edge keeps its width
  and the interface's inset follows it: held right edge up, the device's
  right edge is the reader's top, its left edge the bottom, its top edge
  the left, and its bottom edge the right. Right
  edge down is the opposite quarter turn.
- **A width** draws that many pixels of black along that edge of the
  whole 480 x 800 image, on every screen: menus, popups, dialogs, the
  floating bar, the keyboard and the keyboard strip. The widths are
  `kBorderWidths` in `src/ui/settings.h`.
- **Choosing a new width** closes the popup and redraws the whole screen
  once with a full refresh. Each list keeps its first item on screen, as
  when the screen turns. The width already set closes the popup as any
  choice does.
- **WxOS shares it:** its device menu sets the same four widths, stored
  in the same record, and its screens lay out inside them
  ([wxos.md](wxos.md#screen-edges)).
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

### Inset, not covered

The interface is laid out inside the border, so nothing is hidden under
it and a tap goes to what is drawn where it lands.
[layout.md](layout.md#the-black-border) has the details. In short:

- **The app area shrinks.** Every screen already lays out in the app area,
  through `App::area()` and `App::areaRect()`, and already copes with
  areas of several sizes: 480 x 800 upright, 800 x 480 turned and 548 x
  480 beside the keyboard strip. With a border, each side of the area
  moves in by that edge's width. Drawing and taps both go through the
  area, so they stay matched.
- **The device bar** (until 2026-12-25) stayed put: its slots sat over
  the device's touch zones, and the bottom edge's border was drawn over
  its outer pixels. With it gone, the bottom edge insets the area as the
  others do, and the floating bar and the keyboard sit inside it.
- **Dialogs** take their width and place from the area, as everywhere
  ([layout.md](layout.md#dialogs)): the area's width less a margin each
  side, their top under the title row, so a border narrows them and moves
  them down by its top, and they keep their margin inside it. Until
  2026-12-27 they were 464 px wide, drawn 8 px from the screen's edges,
  and with more than 16 px of border across their outer pixels went under
  it.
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

## Sleep screen

Screen's third row, under Appearance after Orientation: Sleep screen, a
picker of Text (the default), Pictures and Book cover, for what the panel
shows while the device sleeps. [power.md](power.md#the-sleep-screen) says
what each draws and when the cover is made. Since 2026-12-27 it is a
stacked row, its label over its box, as every picker on the panel is;
until then it sat on its label's line so the Display panel stayed one
page. The Screen panel pages. It is stored: format 16 adds a byte at the record's end
(53 bytes), and an older record loads Text. A snapshot's settings have
`sleep-screen: Text`, `Pictures` or `Book cover`.

## Appearance

The X4 Pro's frontlight has warmth, so the device gets used in the dark,
where a white screen is a lamp. The Reader had a dark page first
([reader.md](reader.md#a-dark-page)). This is the same for the whole
system. The look was settled over four rounds of mockups in Figma
(2026-12-14).

Checked in the host tests and the simulator only, not yet on the device.

### What it does

- **Preferences > Screen > Appearance** is a toggle of Light (the
  default) and Dark, the panel's first row, above the Black border group.
  Choosing the other one redraws the whole screen once with a full
  refresh, so the panel leaves no ghost of the other appearance. A restore
  that changes it does the same.
- **The floating bar's Dark** switches between the two as well, from any
  screen: `ui: appearance dark why=bar`
  ([launcher.md](launcher.md#the-home-button-and-the-floating-bar)).
- **The app area is white on black.** Everything, including the keyboard's
  strip turned, is light on black. The floating bar is white on black in
  either appearance; Dark, a 1 px white border sets it off from the screen
  (owner, 2026-12-25).
- **Icons and the keyboard** look as they do with their pixels turned over.
- **The title tab** has no box: its title (the time, the app's name, "5
  Dec") is plain white on black, as the rest of the row. The rule under
  the row stays. Since 2026-12-24 an app's title has no box in light mode
  either ([layout.md](layout.md#the-title-row-and-the-action-bar)).
- **The launcher's bar** turns over with the rest: a black bar with a
  white border and a white shadow, its time, battery, fan and pill white
  ([launcher.md](launcher.md#the-launchers-bar)).
- **Dialogs** draw the same frame turned over: a white border, the title
  white on black at the left with a white rule under it, the rule over the
  buttons white, and the default button white with black text. A black
  shadow would vanish on black, so a black margin of `dialogShadow(type)`
  px (4 px at Classic's line) runs all round the box instead and covers
  what was under it ([layout.md](layout.md#dialogs)). Until 2026-12-27 the
  margin was `listShadow(type)` px with rounded corners, round a rounded
  frame whose title band was outlined.
- **Lists, menus and popups** have no stippled shadow. Where Mono's
  shadow would fall, `listShadow(type)` px right and below, is plain black,
  covering what was under it. A list's chosen row stays a filled
  highlight, white with black text, and so does the open menu's title in
  the menu bar.
- **Books' library** draws its covers with no shadow.
- **Datebook's week:** its own events are a 2 px outline, not a filled
  block, their titles white. Events from the Mac's calendars keep their
  1 px outline. The view buttons keep their filled choice.
- **Books' page is dark,** as its own Dark page draws it, whatever
  Books' Page preference says. Page chooses only with Light
  ([reader.md](reader.md#a-dark-page)).
- **Gray4** turns each of its four levels to its mirror: black and white
  swap, and so do dark and light gray.
- **Not changed:** the sleep screen, already white on black (or a
  picture, which is drawn as itself), and the
  splash and the Drive image's screens, which draw before or without the
  App. The timer's blink still turns the whole screen over.
- **It is stored** with the other settings: format 14 adds a byte at the
  record's end (52 bytes), and an older record loads Light. A snapshot's
  settings have `appearance: Light` or `appearance: Dark`.
- **Logs:** `ui: toggle name=appearance on=1` (0 for Light), then
  `ui: appearance dark why=preferences` (or `light`, or `why=restore`).

### How it is drawn

The page is drawn dark by the software, not by turning the panel's output
over blindly, since faux shadows and filled tabs cannot be turned over and
still look right. It is done in two steps, both in the drawing code:

1. **Dark mode's rules.** While a screen draws, `chrome::dark()` is true
   (`chrome::DarkDrawing`, set by `App::draw()`; both are `ui::dark()` and
   `ui::DarkDrawing` from `src/ui/dark.h`, which WxOS's dark mode shares,
   [wxos.md](wxos.md#dark-mode)). The shared parts in
   `chrome.cpp` then draw by the rules above, still as dark on light: the
   tab's title in ink with no box, and paper where a shadow or margin
   falls. Datebook's week and Books' covers
   check it too. No other app's code changes.
2. **One turn, in one place.** At the end of `App::draw()`, before the
   black border, the tones of what was just drawn are turned over
   (`255 - tone`), in `App::darkRect()`: the whole screen but the device
   bar, or all of it on a full-screen page with the bars hidden. The paper
   left by step 1 comes out black.

The other way to build it, every app drawing with tone roles (paper and
ink) that a theme sets, would touch about 500 places where the apps name
black or white, each a chance to change a Light screen. The turn changes
none of them, and Light draws exactly as before.

**Partial redraws.** The tone buffer always holds what the panel shows,
dark included. A draw clipped to the cursor's line turns over only that
band, since the turn is clipped to what was drawn. The two draws that
paint over the last screen without clearing it, the drag's wide scroll
bar and Books' line, turn their rectangle back to light first, draw,
and turn it over again. Turning over twice gives back every tone exactly.
Presenting is unchanged: `presentMono()` sends what was drawn, and the
refresh kinds are the same as in Light. The host tests check that a line
typed, the drag's bar and Books' line leave the screen as a whole
draw would, dark.

**Cost.** One pass over the drawn pixels, in place: no buffer and no
stack frame worth counting on the 16 KB loop task.

### What is left to check on the device

- Ghosting. A fast refresh of white text on black may leave more of the
  last screen behind than black on white, above all with the frontlight
  on. Full refresh (a bar action) clears it.
- That the line refresh of the cursor's band and a fast refresh of a menu
  over a black screen look as they do in the renders.
- How Gray4's mirrored levels look, if Gray4 is ever used.
