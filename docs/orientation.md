# Orientation: holding the organizer turned

The organizer can be held upright, as it always was, or turned a quarter
either way. The design is page "Rotation" of the project's Figma file
(`52wsaxxVcZibSB6XjRVV3g`), whose proposals the owner accepted on
2026-11-30, with the keyboard as row 4e.

## Choosing it

- **Preferences > General > Orientation:** Upright (the default), Right
  edge up, Right edge down. Choosing one closes the list and turns the
  screen at once, still on Preferences.
- **Rotation**, an action any device bar slot or button can take
  (Preferences > Buttons). No control has it by default. It turns the
  screen from Upright to the turned orientation last chosen, Right edge up
  until one has been, and from either turned orientation back to Upright.
- Both are saved with the other settings (format 6,
  [launcher.md](launcher.md#saved-settings-from-v01)) and kept across a
  restart.

Every turn is one full refresh, and the screen is the same after it: the
same app, the first launcher icon, list row or memo line still in view, the
cursor's line in view, and the keyboard still open. A menu or popup closes;
a dialog stays and is centered again. The log says
`ui: orientation=right_edge_up why=rotation` (or `why=preferences`), and
`why=boot` at every start.

## What the reader sees

Held **right edge up**, the device's right edge is the top. The device bar
stays on the panel's bottom edge, so it becomes an 80 x 480 strip at the
reader's right. Everything else lays out upright in a 720 x 480 area beside
it. Held **right edge down**, the bar is at the reader's left and the area
starts after it; the area is drawn as right edge up, 80 px across.

- **The bar** keeps each slot where it is on the device, and only the
  icons turn, in place, to read upright (owner's direction, 2026-11-30:
  "the device bar button slot items should stay put, they should just
  rotate in place"). Held right edge up, the bar's left end is at the
  bottom of the strip, so slot 1 is at the bottom and the last slot at the
  top; held right edge down, slot 1 is at the top. Slots are 120, 96 or
  80 px for 4, 5 or 6 slots. Up and Down point up and down and still page
  back and on, and a flick on a Scroll slot is up or down as the reader
  sees it. The Navigator layout's bar is a 96 px strip, its 5-way control
  in the middle and its four slots in their places on the device; up on the
  control is the reader's up ([navigator.md](navigator.md)).
  Preferences > Buttons lists the slots by number, 1 first, held
  any way: the number names a place on the device, and a list that ran 5
  to 1 would need explaining.
- **The Keyboard and Rotation icons** show what the slot will do, as the
  device is held: see [The bar's arrows](#the-bars-arrows).
- **Launcher:** 6 icons across in cells of 115 x 131 px, 3 rows, 18 a page
  (upright: 4 x 5 of 114 x 131). Icons and labels keep their size.
- **Title row, scroll bar, menus and popups** run across the area; the
  scroll bar sits at its right edge, by the bar.
- **Memos:** rows and lines keep their pitch, and fewer fit: 5 memos a page
  above New, 6 lines of a memo above Done and Details. Lines are 676 px
  long, so fewer wrap. New, Done and Details keep their place at the lower
  left.
- **Preferences' index** lists the panels three to a line, in columns
  232 px apart from x 24, under the same section headings as upright,
  ruled to 16 px from the bar ([launcher.md](launcher.md#preferences-index)).
- **Preferences' panels** keep their upright layout, 480 px wide, centered
  in the area (120 px across), with Done at the form's lower left, 72 px
  above the area's bottom. A panel shows through a window from the title
  row to 8 px above Done (y 400); one taller than that (General, Buttons,
  Text) has two pages, which Up and Down turn between, as it does above
  the keyboard. Storage, taller still, has three: each page moves it up by
  the window less a row, and the last shows its bottom
  ([storage.md](storage.md#preferences--storage)). Before Done, General
  fitted the area whole.
- **Popups** too tall for the area are laid out in two columns, filled
  down the first: the Buttons panel's ten actions.
- **Dialogs and alerts** keep their upright size and are centered in the
  area.
- **The sleep screen** is centered on the whole 800 x 480 screen, its
  column of lines 480 px wide, white on black as upright.
- **The keyboard** is a strip beside the text: see
  [The keyboard strip](#the-keyboard-strip).

### The keyboard strip

Turned, the keyboard opens as a strip of keys beside the bar (design row
4e), not below the screen:

- **Keys** are 62 x 48 px, 4 across and 10 rows, a 248 x 480 strip, with a
  4 px rule on the text's side. Right edge up it is at x 472 to 720, the
  rule at 468; right edge down it is beside the bar at the reader's left,
  x 80 to 328, and its rule at 328.
- **Letters:** Tab and Delete, two keys wide, on top; A to Z, a comma and a
  full stop, four to a row; Shift, 123 and a two-key Return; Space, four
  keys wide, at the bottom. The letters are always in A to Z order on the
  strip, whatever Preferences > Keyboard > Layout says; Layout applies
  upright. Show lowercase letters applies to both.
- **Numbers and symbols** use the same grid: Tab, Delete, Return and Space
  where they are; #+= (or 123, from symbols) where Shift is and ABC where
  123 is; and the upright layouts' other keys in their upright order,
  four to a row. That is 24 keys each: the bottom row's full stop is left
  out, since the third row has one, and the seventh row is empty.
- **Tab** types four spaces. Memos has no tab character, and this adds
  none.
- **The screen beside it** lays out in the 468 px left, keeping the full
  height: a memo shows 6 lines above Done and Details, 424 px long; the
  title row and its picker end at the strip; the launcher shows 4 across
  and 3 rows; Preferences' 480 px form is drawn 6 px to the left; its
  index keeps three names to a line in columns 152 px apart from x 12, so
  no name changes line.
- **Taps** on the strip type, on any screen, as the keyboard below does
  upright: the launcher jumps to an app's letter, the Memos list starts a
  memo. With a menu, popup or dialog open, a tap on the strip is a tap
  outside it.
- **Turning with the keyboard open** keeps it open: upright it is the
  keyboard below in the chosen Layout, turned the strip.

### The bar's arrows

The owner asked that "icons like the rotation button, keyboard, and maybe
even menu should have their arrows indicate what they would do and be
orientation appropriate" (2026-11-30). A later round on the Figma page
"Prefs index" (rows 4a to 4d) redrew Rotation, Full refresh and Menu to
show what they do rather than an arrow to read, and the owner chose them
the same day. Each is drawn in the reader's frame in 3 px white strokes
like the others, inside an 80 px slot with at least 6 px clear on every
side, upright and turned.

- **Rotation** draws the screen it will become, with no arrow: the
  outline of the next orientation, solid, whose bar edge is a thick band,
  over the outline of the screen as it is held now, faint, the two sharing
  a corner. Upright, when Rotation goes to Right edge up (the default),
  the solid outline is wide with its band at the right, where the bar
  will be; toward Right edge down it is the mirror image, its band at the
  left. Held turned, the solid outline is tall with its band at the
  bottom, over a faint wide one. The faint outline is light gray in
  Gray4, the design's #8c8c8c at the panel's nearest level, and a row of
  3 px dots about 6 px apart in Mono, as the design's Mono drawing has it.
  The two outlines are 39 x 23 px, 39 px square together.
- **Keyboard** is the keyboard alone while the keyboard is closed. While
  it is open, a chevron joins it on the side the keyboard goes back toward
  when the slot is tapped (`keyboardCloseArrow()`): upright it points
  down, below the keyboard, since the keyboard closes back down to the
  bottom; turned the keyboard is the strip beside the bar and closes back
  into it, so right edge up the chevron points right, and right edge down
  it points left. The owner's words: "no chevron saying to extend the
  keyboard. chevron appears to 'retract'. same principle. keyboard itself
  shouldn't move on change" (2026-11-30). The keyboard itself never moves:
  it is centered in the slot and drawn at the same pixels open and
  closed, and the chevron sits in the space kept for it, 4 px past the
  keyboard's edge on that side (`keyboardChevronBox()`). The earlier
  principle, in the owner's words: "make it so the keyboard itself doesn't
  move when it changes ... this is the principle of 'minimize jumpiness'"
  (2026-11-30). Before, a chevron showed in both states, pointing the way
  the keyboard would open while it was closed; and before that the
  keyboard and chevron were centered together, so the keyboard shifted 10
  or 11 px when the chevron changed sides.
- **Menu** draws the menu bar with its list hanging from it, meeting the
  bar in one line as the menus' dropdowns do. It is the same held any way,
  since the menu bar opens at the top of the area held any way.
- **Full refresh** draws the screen caught mid-flash: a page with its
  top-left half solid and the rest still showing three lines. It pictures
  the screen, so it is the same held any way.
- **Home** is the launcher's grid under a small roof (page "Prefs index",
  row R2-3, "Proposed A: a light roof, 2 px"), at the drawing's own size:
  three tiles across and two down, each a 10 x 10 ring of 3 px with 2 px
  corners, 13 px apart, under a 2 px roof from x 20 to 60 rising 10 px;
  42 x 38 px in all. It pictures the launcher, so it is the same held any
  way, drawn upright to the reader. Its Mono pixels equal the drawing's
  Mono version pixel for pixel. It replaced a house outline. A first
  version shaped the grid as the launcher is held (4 x 5 upright, 6 x 3
  turned), which the owner found too big: "it's the same 'arrow' whether
  it's rotated or not. just use your propsal A icon" (2026-11-30).
- **The others** (Up, Down, Scroll, Light, the time) are unchanged: none
  moves anything, or its arrow already means up and down as the reader
  sees them.

The bar redraws only with the whole screen: opening or closing the
keyboard and every turn redraw it, and a keypress that redraws only the
cursor's line leaves it as it is.

### The side buttons

Where the side buttons physically sit is not recorded. The design assumed
one on each long edge, the Left button on the left. Held right edge up the
Right button is then on top, so the two **trade** actions: the upper one
runs what the Left button's row sets (Page up by default) and the lower one
Page down. Held right edge down the Left button is on top already, and
nothing trades. Turned, Preferences > Buttons names the two rows **Upper
button** and **Lower button**. The trade is one rule, `ui::controlForKey()`
in `src/ui/app.cpp`: if the buttons turn out to sit elsewhere, that is the
one place to change.

## How it works

`src/ui/orientation.h` holds the one transform, pure and constexpr. It
names three coordinate systems:

| System | Size | What uses it |
|---|---|---|
| portrait | 480 x 800 | The touch controller. FreeInk's X4 Pro profile swaps and flips the GT911's raw axes so that its reports equal the upright screen. |
| panel | 800 x 480 | The display's native frame, as FreeInk stores it: portrait (x, y) is panel (y, 479 - x). |
| screen | as held | What the reader sees: 480 x 800 upright, 800 x 480 turned. |

Right edge up, screen (x, y) is portrait (479 - y, x), so the screen is the
panel's own frame. Right edge down, screen (x, y) is portrait (y, 799 - x).

- **Drawing.** A `Surface` is the screen as held: its width and height
  follow its orientation, in the same 384,000 tone bytes. `presentMono()`
  and `presentGray()` place each screen pixel where `screenToPanel()` puts
  it: upright as before, right edge up a straight row copy, right edge down
  the rows reversed.
- **Touch.** `App::tap()` and `App::release()` take portrait coordinates,
  as the firmware reads them, and turn them into screen coordinates with
  `portraitToScreen()`, the inverse of the drawing's transform.
- **Layout.** Screens draw in the app area's coordinates (`chrome::areaRect`):
  the surface's shift moves them onto the screen, so right edge down needs
  no layout of its own. Layout numbers that depend on the area's size are
  worked out from it; upright, every screen draws byte for byte as before
  (the host tests' renders, compared with `main`'s, differ only where the
  Orientation row and the tenth action are).
- **Host tests** check every corner of the screen held each way, to the
  portrait frame and the panel and back, that every pixel lands on its own
  panel pixel, and that a pixel drawn at a corner reaches the panel and the
  gray planes there.

### Typing fast

A keypress that changes only the cursor's line redraws and presents only
that line's band (`App::cursorLineBand()`), and the windowed refresh, when
it is turned on, refreshes only that band. FreeInk's windowed refresh needs
its x and width on whole bytes of the panel's native x axis. Upright, that
axis runs down the screen, so the band's top and height are kept on
multiples of 8. Turned, it runs across the screen, and its rows are free:
the band is the text beside the strip and the strip's rule, 472 px, which
start at the panel's x 0 either way (right edge down, the screen's 328 to
800 is the panel's 0 to 472), so they are whole bytes. The strip and the
bar are not redrawn. `ui::panelRect()` turns the band into the panel's
frame for `displayWindow()`.

Draw times on the host (`scripts/draw_bench.sh`, mono, a Mac; not device
times, but the ratios carry over): a keypress's tap, draw and present
takes about 18.8 us upright and 18.6 to 19.6 us turned on the strip. With
the band the screen's full width, 800 px, it took 24 to 28 us. A whole
present takes about 100 us held any way.

### The simulator and the renders

The firmware logs `ui: orientation=...` at boot and on every turn. The
simulator reads that line and saves each `SHOT` as the reader holds the
device, 800 x 480 when turned. The host tests write their renders through
the same writer (`test/host/portrait_png.h`), so the two match byte for
byte. Scenarios `ui-turned` and `ui-turned-typing`
([simulator.md](simulator.md)) run it.

## Where it departs from the design

- **The scroll bar's middle** is 12 px in from the area's right edge, as
  upright (x 708). The design draws it at x 704.
- **Preferences turned** is drawn as the upright form, centered, as the
  design's General panel is; the design does not draw the other panels
  turned. A panel taller than 480 px pages in two.
- **Two-column popups** are this build's answer to the Buttons panel's ten
  actions, which do not fit 480 px in one column. The design does not draw
  them.
- **The bar icons** follow the page "Prefs index" (rows 4a to 4d), with
  the departures listed in the development journal for 2026-11-30 ("Bar
  icons that show what they do"). The Keyboard icon is today's drawing
  laid out so the keyboard holds still, as the owner asked there; the
  page draws no such version.
- **The bar's order turned** replaces the design's "slot 1 at the top"
  (page "Rotation"), which the owner accepted and then changed on
  2026-11-30 after trying it: each slot stays where it is on the device.
- **The strip's numbers and symbols** are not drawn in the design; they
  follow the coordinator's reading of it, above.
- **A memo's lines beside the strip** are 424 px long (44 px less than the
  text's 468, as everywhere), where the design draws 416.

## To try on the device

None of this has been seen on the X4 Pro.

- Home in a bar slot, upright and turned: that the grid under its light
  roof reads as Home at arm's length, and that the roof's 2 px stroke
  holds up after fast refreshes.
- Preferences' index turned and beside the strip: three names to a line,
  each name easy to hit in its 232 x 48 px cell (152 x 48 beside the
  strip).

- Turn to Right edge up from Preferences, hold the device with its right
  edge up, and check that the screen reads upright and taps land where the
  finger is, in every corner and on each bar slot. Each slot should be
  under the same part of the panel as upright, slot 1 at the bottom.
- That Rotation's solid outline reads as the screen it will become,
  upright and turned, its faint outline visible but quiet in Mono's dots
  and in Gray4's light gray, and the Keyboard's chevron, shown only while
  the keyboard is open, reads as the way it will retract, with the keyboard
  holding still when it is opened and closed.
- The same for Right edge down.
- Which side button is on top when turned, and whether the trade gives the
  upper one Page up as intended.
- That one full refresh clears the old layout's ghost.
- Typing turned on the strip, with the windowed refresh on and off: that
  the keys are big enough at 62 x 48 px, and Tab's four spaces.
- Right edge down, the strip beside the bar under the left hand.
