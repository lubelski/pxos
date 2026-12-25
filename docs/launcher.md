# Launcher and Preferences (v0.2)

The organizer's shell: a Palm-style launcher, the device bar and menus every
screen shares, and a Preferences app. Every later app opens from the
launcher and reads its settings from Preferences.

The design is the Figma file
[X4 Pro organizer](https://www.figma.com/design/52wsaxxVcZibSB6XjRVV3g).
Page "Remaster v2" is v0.1: an "HD remaster" of Palm OS, with Palm's layout,
proportions and behavior rebuilt for a 480x800 touch screen. Page "v0.2"
holds the changes after v0.1 ran on the device: a lighter refresh when an
overlay closes, one line where a dropdown meets the menu bar, shadows on
dropdowns, and the configurable device bar. The icons are original drawings.
The design's type is Inter; since 2026-12-01 every text is drawn instead in
the project's own Palm-like pixel fonts ([fonts.md](fonts.md)), drawn fresh
for this panel. No Palm logos, names, trademarks or bitmap fonts are used.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Device glue | `src/main.cpp` | Reads touch, the bottom button and the side buttons, draws, refreshes, keeps settings in NVS. |
| Drawing layer | `src/ui/gfx.h` | The portrait screen as one byte of tone per pixel, anti-aliased shapes, text, and presenting to the panel. |
| Render mode | `src/ui/config.h` | The one place Mono or Gray4 is chosen. |
| Fonts | `src/ui/font.h`, `fonts.h`, `font_data.h`, `font_data_*.cpp` | The pixel fonts, 1 bit a pixel: the collection (Classic, Thin, Compact and Block) and the display digits, compiled from `fonts/` by `scripts/generate_fonts.sh`; `fonts.h` holds the default font's styles in use and each app's Font choices ([fonts.md](fonts.md)). |
| Shared parts | `src/ui/chrome.h` | Title row, device bar, scroll bar, command buttons, pickers, menus, popup lists, dialogs. |
| Preferences' index | `src/ui/prefs_index.h` | The table of sections and panels, and the index laid out from it. |
| Icons | `src/ui/icons.h` | The apps' icons, their numbers and names, and the device bar's icons, from the design's geometry. |
| The shell | `src/ui/app.h` | Screens, overlays, what each tap and key does, and which refresh it needs. |
| Settings | `src/ui/settings.h`, `clock.h` | What Preferences stores, its byte format, the controls and their actions, the label style, and the clock. |
| Build id | `scripts/build_id.sh`, `scripts/pio_build_id.py` | The id the launcher shows, from git at each firmware build. |

Everything under `src/ui/` is plain C++ with no Arduino or SDK headers. The
host tests (`test/host/test_ui.cpp`) and the simulator run the same code.

## What it does

- **Launcher.** The twelve apps, A to Z: Calc, Clock, Datebook, Drive, Files, Fonts,
  Memos, Prefs, Reader, Sync, Tasks and Timer, in a grid of 4 across upright (6 turned) from its top left,
  filed under the launcher's categories
  ([below](#the-launchers-categories)). The title tab shows
  the time, then the battery, then the build id, then the category picker
  ("All"). The battery icon fills in quarters to the level the gauge
  reads, with a lightning bolt after it while charging and a question
  mark in an empty outline when the level is not known
  ([power.md](power.md#the-battery)). The twelve fit one page every way,
  with the keyboard open too, so there is no scroll bar; a longer list
  (a later build's) pages as before: Up and Down in the device bar, the
  scroll bar's arrows, and the side buttons (by default) turn a whole
  page, and the scroll bar shows only when there is more than one. Tapping an icon shows its
  cell inverted, then opens the app. Its labels' font and spacing are its
  own, in Options > Display Options… ([below](#display-options)). With the keyboard open, see
  [The keyboard on every screen](#the-keyboard-on-every-screen).
  Until 2026-12-01 the launcher also showed 17 placeholder apps
  (Calendar, Card Game, Contacts, Converter, Expense, Files, Journal, Mail,
  Notes, Puzzle, Reader, Security, Sketch, Sync, Units, Weather, World
  Clock) on a screen saying each was a placeholder; they went, with their
  icons and that screen, so that everything on screen does what it says
  (owner's direction: a "real production" posture).
- **The card's apps** ([card-apps.md](card-apps.md)) are among these, A to Z
  and in their categories, while a card that has some is in. Their icons
  are 60 x 60 px pictures, the part of a cell that all of PxOS's own lie in
  (`kIconSize` in `src/ui/icons.h`), or a card with the app's first letter.
- **Device bar,** on every screen: 4, 5 or 6 equal slots, each set in the
  Buttons panel. By default five: Menu, Keyboard, the time, Up, Down. Slots
  do not draw a pressed state. See [The device bar](#the-device-bar).
- **Home** is an action like the others, on the bottom button by default.
  It goes to the launcher from any screen, closing whatever is open, on
  the category the launcher last showed. On the launcher, with nothing
  open, it steps to the next category, as Palm's did
  ([below](#the-launchers-categories)).
- **Title row and action bar.** An app's title sits at the left of its
  title row, black on white with no tab; the launcher keeps its black tab.
  Command buttons sit on an action bar along the area's foot, under a 2 px
  rule, and on the keyboard while it is open
  ([layout.md](layout.md#the-title-row-and-the-action-bar)).
- **Menus.** The Menu action, or a tap on the title, opens the
  full-width menu bar with the first menu's dropdown. The dropdown hangs
  from the bar's rule with no top border, so the two meet in one line.
  Another title switches menus. An item, a tap outside, or Menu again closes
  it. Every item does what it says: the items that opened a "Not
  implemented" box went on 2026-12-01 (the launcher's App > Delete… and
  Info…, and the Edit menu, Undo, Cut, Copy and Paste, in Memos, a memo,
  Tasks and a task's note, which comes back when there is a clipboard).
  The launcher's App menu holds Category…
  ([below](#app--category)); its Options > Preferences opens Preferences, as Palm's launcher did,
  and Options > Display Options… its own dialog ([below](#display-options)). An
  app's Options menu has Preferences… only when the app has preferences of
  its own, and it opens that app's dialog (Memos: Font and Sort by, see
  [memos.md](memos.md#preferences); Tasks: seven, see
  [tasks.md](tasks.md#preferences); Reader: Font, see
  [reader.md](reader.md#menus-and-preferences); Datebook: Font, Day starts
  and Day ends, see [datebook.md](datebook.md#preferences)); Timer, Fonts and Restore's
  list have none, so their Options menu holds About only; Sync's holds
  Forget This Mac and About, and Calc's
  holds Recent Calculations… and About ([calc.md](calc.md#menus)), and
  Clock's Set Time…, Set Date… and About ([clock.md](clock.md)). Until
  2026-11-30 every app's Options > Preferences opened the Preferences app.
- **Memos** is a real app: memos to read, type, add and delete, kept in
  flash. See [memos.md](memos.md).
- **Tasks** is a real app: a to-do list grouped by due date, with
  priorities, ticks and notes. See [tasks.md](tasks.md).
- **Datebook** is a real app: a calendar of events with a Day, a Week and
  a Month view, titles typed in place on the day, and Details for the
  date, the time and the note. Filed under Main. Its icon is a page of a
  desk calendar, its rings at the top and one day marked, in the icons'
  4 px strokes. Not the placeholder Calendar of before 2026-12-01: a new
  app, number 25. It takes the third cell, so Fonts and every app after it
  moved one cell on (Memos to `TAP:57,247` upright, Prefs to `171,247`,
  Tasks to `57,378`, Timer to `171,385`; Drive moved them on again). See [datebook.md](datebook.md).
- **Calc** is a real app: a pocket calculator with a memory and Recent
  Calculations. See [calc.md](calc.md).
- **Clock** is a real app: the time large, the weekday and the date,
  moving on each minute; its Options menu has Set Time… and Set Date….
  See [clock.md](clock.md).
- **Timer** is a real app: a countdown that runs through sleep and goes
  off wherever the person is, blinking the screen and pulsing the light.
  See [timer.md](timer.md).
- **Sync** syncs the memos with PxOS Sync on a Mac, after Palm's HotSync:
  one large button, the Mac found on the network by itself, the steps as
  they happen, and a sentence for every way a session ends. Filed under
  Main. See [sync-app.md](sync-app.md).
- **Drive** puts the microSD card on a computer as a USB drive: one large
  button, Share, never on plug-in by itself. PxOS checks, saves and
  restarts into the Drive image in `app1`, which restarts back, and Drive
  then shows how the share went. Filed under System. App number 26. See
  [drive.md](drive.md).
- **Files** shows what is on the microSD card, its folders and files, and
  changes none of it. Filed under System, with Drive. Not the placeholder
  Files of before 2026-12-01: a new app, number 27. It takes the fifth cell,
  so Fonts and every app after it moved one on. See [files.md](files.md).
- **Reader** is a barebones EPUB reader: the books in `pxos/books` on
  the card, a page at a time in the organizer's fonts, each opening where
  it was left. Filed under Main. Not the placeholder Reader of before
  2026-12-01: a new app, number 24. See [reader.md](reader.md).
- **Fonts** is a viewer of the pixel fonts: every glyph of a font at the
  panel's pixels, one enlarged with its metrics, sample text, and the
  sizes side by side. See [fonts-app.md](fonts-app.md).
- **Keyboard** opens and closes the docked keyboard, on every screen. See
  [The keyboard on every screen](#the-keyboard-on-every-screen).
- **Build id.** The launcher's title row shows which build is running, in
  Standard after the battery, cut with an ellipsis to end 12 px before the
  category picker: `b<commit count> <short hash>`, with
  `+` after the hash when the build had uncommitted changes, for example
  `b58 0dde9f2`. `scripts/build_id.sh` makes it from git, and
  `scripts/pio_build_id.py` writes it to a generated header at every
  firmware build. The boot line (`ui: boot ... build="b58 0dde9f2"`) and
  `dist/MANIFEST.txt` carry it too. The simulator and the host tests show
  `sim`, so their screenshots do not change from commit to commit.
- **Preferences** opens on its index: the panels under section headings,
  names only, two to a line upright and three turned, as the Palm TX
  listed its preferences. See [Preferences' index](#preferences-index).
  A name opens its panel; the panel's Done goes back to the index. A
  panel's name at the right of its title row is a picker of every panel,
  which goes straight to the one chosen
  ([layout.md](layout.md#the-picker-of-panels)).
- **Preferences > General.** Set Time and Set Date open dialogs with a
  selected field, up and down spinners, and (for time on the 12-hour
  clock) am and pm. Beside Set Time, 12-hr or 24-hr chooses the clock
  every time on screen follows ([clock.md](clock.md#12-or-24-hours)).
  Auto-sleep is a popup list: 1, 2, 5 and 10 minutes, and Never
  ([power.md](power.md)). Orientation is another: Upright (the default),
  Right edge up and Right edge down; choosing one turns the screen at once
  ([orientation.md](orientation.md)). Developer mode, last, Off or On, lets
  serial commands drive the interface ([developer-mode.md](developer-mode.md)).
- **Preferences > Buttons.** See [The Buttons panel](#the-buttons-panel)
  and [The device bar](#the-device-bar).
- **Preferences > Text.** The default font, the font of the collection
  the interface draws in and every app whose own Font is System
  (Classic, Thin, Compact or Block, [fonts.md](fonts.md#the-collection-and-the-default-font)).
  Default restores Classic. Until 2026-12-01 it also held the launcher
  labels' spacing, now in the launcher's [Display Options](#display-options).
- **Preferences > Storage.** Two pages. The card's: the microSD card as
  the boot check found it, Test card, which writes, reads back and
  deletes one file in the card's `/pxos/` folder, and Eject or
  Use card. The store's: each app's records, the card copy, the memo
  partition's use, the newest snapshot, Import… and Restore…, and
  Restart…, which restarts the device after an alert. See
  [sd-card.md](sd-card.md) and [storage.md](storage.md).
- **Preferences > Light.** The frontlight: Light, No or Yes; Brightness,
  1 to 5; Warmth, Coolest to Warmest. A choice takes effect at once, and a
  brightness or warmth turns the light on. Under Device on the index; its
  number in the sleep record is 5. See
  [light.md](light.md).
- **Preferences > Keyboard.** Two rows for the keyboard
  ([memos.md](memos.md)): Layout, QWERTY (the default) or Alphabetical, and
  Show lowercase letters, Yes or No (No by default: the keys show
  capitals). Under
  Personal on the index. Each panel keeps its own number in the sleep
  record (Storage 3, Keyboard 4, Wi-Fi 6), whatever order the index lists them in.
- **Preferences > Wi-Fi.** The switch, the network, the networks in range,
  and the password typed on the keyboard; the radio's work runs on a
  worker. Under Device on the index. See [wifi.md](wifi.md).
- **Settings persist** in NVS on the device (namespace `organizer`, one
  39-byte record with a CRC, format 7). Older records still load (see
  [Saved settings from v0.1](#saved-settings-from-v01)). In the simulator
  they last one run.
- **Each app's own preferences** (`src/ui/app_prefs.h`) are kept beside
  them, one NVS record per app under its own key (`ap-memos`), so an app's
  preferences never change the settings' format; see
  [App preferences](#app-preferences).

## Preferences' index

The design is the Figma page "Prefs index", rows R2-1 (upright) and R2-2
(turned), which the owner approved on 2026-11-30 ("just tiny tweaks. I
say go for it."), with one tweak for a panel opened from it: "keep
`Preferences` in the upper left. put the sub page name on the right of
the bar." Before, Preferences opened on General, with a Panel pop-up at
the right of the title row.

- **The index** is the screen Preferences opens on, from the launcher's
  icon or its Options > Preferences. A heading per section, ruled to the
  right edge, and under it the section's panels by name, alphabetical,
  filling each line left to right: two to a line upright, three turned.
  No icons and no descriptions ("I don't think we need icons at this
  level"). Today's sections are Device (Display, General, Light, Storage,
  Wi-Fi) and Personal (Buttons, Keyboard, Text); a section with no panels
  is not shown. Display ([display.md](display.md)) joined Device on
  2026-12-04, beside Light, the screen's other panel.
- **Layout** (`src/ui/prefs_index.h`). Headings in Bold, names in Standard
  ([fonts.md](fonts.md); until 2026-12-01 Inter Bold 20 and Medium 24). A heading's line is 32 px and a line of names 48 px,
  the first from y 59: upright the Device heading's text is at y 64 and
  its rule at 75, names at x 24 and 256 from y 101. Each name's tap
  target is its whole cell, the column's width and the line's 48 px, the
  first column from the area's left edge and the last to its right edge
  (or to the scroll bar): upright 248 x 48 and 232 x 48. Turned the
  columns are at x 24, 256 and 488; beside the keyboard strip they close
  up to 152 px from x 12, so no name changes line.
- **Bigger and bolder after the device.** The design drew Regular 24 on
  40 px lines. The owner tried that on the device: "prefs index is
  lovely. just make the touch targets a little bigger and the font a
  little bolder" (2026-11-30). The names went one step to Medium, which
  in Mono gives most stems 2 px where Regular's are 1 to 2; SemiBold was
  barely heavier again and came close to the headings' Bold. The lines
  went to 48 px, the most that keeps 18 names on one page upright.
- **A longer list.** The design was drawn to hold 15 to 20 names. When the
  lines do not fit their window, the list stops at its last whole line,
  the rules and the last column's targets end clear of the scroll bar,
  and Down or the scroll bar shows the rest, a page starting with the
  first line the last did not show whole, or with a heading that would
  have ended the last page. Eight names fit every way. Eighteen fit one page
  upright; above the keyboard upright, turned, and beside the strip they
  take two pages. The host tests lay out and render an 18-name list to
  check this; eight panels exist.
- **A panel opened from it** keeps its layout. The title tab still reads
  Preferences, and the panel's name sits at the right of the title row,
  a [picker of panels](layout.md#the-picker-of-panels) that lists them in
  the index's order: Display, General, Light, Storage, Wi-Fi, Buttons,
  Keyboard, Text.
  Done, at the panel's lower left on the action bar as a memo's is (16 px
  in), goes back to the index. The Buttons and Text panels' Default moved
  beside it. The panel shows through a window that ends at the bar's rule.
- **The menu**, from the title or the Menu control, is Options with About
  alone, as on Timer and Drive, which have no menus of their own either.
- **Adding a panel or a section** is a row in `kPrefsEntries` or
  `kPrefsSections` in `src/ui/app.cpp`, with the panel's number. The
  index, the panel picker and the panel's title come from that table.
- **Opening Preferences** reopens it where it was left: on the panel last
  open, or on the index if it was left there; Done goes to the index. The
  first time, with nothing stored, it is the index. See
  [Where each app was left](#where-each-app-was-left).
- **The sleep record** keeps the index (a bit in the panel's byte,
  [power.md](power.md#sleep-step-by-step)), so a wake from deep sleep goes
  back to it.
- **Logs:** `ui: prefs panel=general from=index` (or `from=picker`) when a
  panel opens, `ui: prefs done panel=general` on Done; the screen is
  `prefs:index` in `ui: shown` lines.

## The keyboard on every screen

The Keyboard control opens the docked keyboard (the memo keyboard,
[memos.md](memos.md)) on any screen, and closes it again. Before, it worked
only in a memo, and elsewhere opened a box saying there was nothing to type
in (owner's direction, 2026-11-29: "the keyboard should always be
open-able. opening it should shift the viewport size").

- **The screen above it** is laid out again in the 400 px between the title
  row and the keyboard's rule (y 56 to 456), the height a memo uses, and Up
  and Down page through it as usual. The scroll bar ends at the rule.
  - The launcher shows 3 rows of 4, 12 apps a page: the seven on one.
  - The Memos list shows 5 rows a page, with New where a memo's Done is.
  - Preferences' index keeps its lines where they are: the six names fit
    above the keyboard, so nothing moves when it opens. A longer list
    stops at its last whole line and pages.
  - A Preferences panel is drawn as it is and shows through the space
    from the title row to the action bar's rule, the bar sitting on the
    keyboard, as a memo's does; scrolled to its top or, after Down,
    further: the Keyboard and Light panels fit, the others take two pages.
    Popups open over their row wherever it is drawn.
  - Each list keeps its first item on screen when the keyboard opens or
    closes.
- **Closing it:** the Keyboard control again, or the keyboard's own Hide
  key, between 123 and the space bar ([memos.md](memos.md)).
- **What typing does:**
  - On the launcher, a letter jumps to the page of the first app, among
    those the category shows, whose name starts with it, as Palm's
    launcher did with Graffiti (owner's direction). With the seven on one
    page it moves nothing. Other keys do nothing.
  - On the Memos list, a letter, a digit, a mark, space or return starts a
    new memo with it, as Palm's Memo Pad did, in the shift and layout it
    was typed in. Shift and the layout keys work there; Delete does nothing.
  - In a memo, as before.
  - On the Tasks list, a letter, a digit, a mark or space starts a new
    task with it, as Palm's To Do did, and types into the description
    being typed in place ([tasks.md](tasks.md)). In a task's note, as in a
    memo.
  - On Calc, the keyboard opens on its numbers, and digits, the signs,
    Return (=) and Delete type into it ([calc.md](calc.md#the-docked-keyboard)).
  - On Fonts, a character typed opens it enlarged
    ([fonts-app.md](fonts-app.md)).
  - Anywhere else (Preferences, Clock, Timer) keys do nothing and the
    keyboard still shows. A menu, popup or dialog draws over it as over any
    screen, and takes taps first.
- **It stays open** across a screen change, from Home, an app's icon, a
  menu item or a memo in the list, until it is closed. A memo opened from
  the list with the keyboard up opens to be typed in, the cursor at its end.
- **Closing it** by the Keyboard control gives the screen its full height
  back. In a memo, Done closes it too and goes back to the list at full
  height, as before; so does Delete Memo. Sleep closes it.

Leaving Preferences scrolled to its bottom with the keyboard closed is not
possible: closing it goes back to the panel's top. The Buttons panel's
rows above the space are cut by the title row when it is scrolled, as a
scrolled list's would be.

### The Buttons panel

Regrouped on 2026-12-07 from one list of pickers (owner: "a giant list of
dropdowns", "pretty wonky") to the design page "Buttons panel" (rows 2 B,
3 B, 4a A and 4b A2), in `src/ui/app_buttons.cpp`:

- **Bar:** the bar's layout, first and apart from the controls, as push
  buttons: **Button Bar** (4, 5 or 6 equal slots) or **5-way Nav** (the
  navigator, [navigator.md](navigator.md)). The owner's names: "slots was
  always a wonky way to say this". With Button Bar, **Slots:** 4, 5 or 6
  follows, as push buttons; with 5-way Nav it is not shown.
- Three groups under headings with a rule: **Bar**, the bar's slots in
  order as a row of tiles, each its action's icon as the bar draws it with
  its name under it (with 5-way Nav the control sits between slots 2 and 3,
  and takes no tap); **Side buttons**, a row each, its tile and "Left: Page
  up" (turned, "Upper:" and "Lower:"); **Bottom button**, a row.
- A tap on a tile or a row opens the **action list**: the twelve actions,
  each its icon on a black tile and its name (owner: "quite sharp. self
  explanatory"), two columns of six upright at Classic's line, one column
  where two would not fit across (Block's wider names).
- **One line says where Home is**, always: "Home is on the bottom
  button." Nothing is refused. Taking Home off the last control, or a
  layout or count that hides it, goes through, and Home moves: to the
  bottom button, or to bar slot 1 when the bottom button is what gave it
  up. The line then says "Home moved to bar slot 1." until the next
  change on the panel (row 4b A2; owner: "ooh this is nice"). The design
  drew bar slot 1 for every case; the build's rule, the bottom button
  first, is the one that holds. The log says `ui: buttons home_given
  control=bar_slot_1 why=action` (`why=bar_layout`, `bar_slots`).
- Every part keeps the 44 px touch floor ([layout.md](layout.md)): push
  buttons 44 tall (4, 5 and 6 are 44 wide), tiles 60 tall and at least
  65 wide, rows 52.
- Turned, the panel is the same 480 px column centered in the area, as
  every panel is, and pages with the scroll bar, Up and Down.
- Default restores the shipped choices: Button Bar, five slots.
- The bar's layout is in the panel, not a picker in the title row: the
  title row's upper right is for getting around, not for settings whose
  effect reaches elsewhere ([design-notes.md](design-notes.md)).

The names in `settings.txt` and the log keep the words they had, so files
already written read the same: `bar-layout: Slots` or `Navigator`,
`ui: bar layout=Slots`. Only what the screen shows changed.

## The device bar

The bar's other layout, 5-way Nav (Preferences > Buttons > Bar), is a 96
px bar with a 5-way control in its middle and four slots of its own: see
[navigator.md](navigator.md). The rest of this section is the Button Bar
layout, the default.

The bar along the bottom of every screen has 4, 5 or 6 equal slots
(Preferences > Buttons > Slots; 5 by default), 120, 96 or 80 px each,
numbered from 1 on the left (owner's direction, 2026-11-29: "add options
for device bar for it to have 4, 5, or 6 slots"). Turned, each slot stays
where it is on the device ([orientation.md](orientation.md)). The bottom button, the
capacitive pad below the screen, is another control. FreeInk calls it the
Home key; the code and the logs call it the bottom button
(`ui: key bottom`). The two side buttons are two more.

| Action | In a slot | Pressed or tapped |
|---|---|---|
| Home | the launcher's grid, three tiles by two, under a small 2 px roof, the same held any way ([orientation.md](orientation.md#the-bars-arrows)) | Goes to the launcher |
| Menu | the menu bar, solid, with its list hanging from it | Opens or closes the menu bar |
| Keyboard | the keyboard icon alone while the keyboard is closed; while it is open, with a chevron the way it retracts: down upright, back into the bar turned. The keyboard stays put and only the chevron comes and goes ([orientation.md](orientation.md#the-bars-arrows)) | Opens or closes the keyboard, on any screen |
| Time | the time, as v0.1 drew it | Nothing |
| Up | an up arrow | Turns a page back |
| Down | a down arrow | Turns a page on |
| Nothing | a blank slot | Nothing; the slot ignores taps |
| Scroll | both triangles, one above the other | A flick up that starts on the slot pages up, a flick down pages down; a tap on its upper half pages up, on its lower half down. A press of a button set to it does nothing. An experiment: see [Scroll](#scroll-an-experiment) |
| Full refresh | a screen caught mid-flash: a page, its top-left half solid, the rest showing three lines | Redraws the screen as it is with a full refresh, to clear ghosting. Nothing else changes: an open menu, popup, dialog or keyboard stays open. See [Full refresh](#full-refresh) |
| Rotation | the screen it will become: the next orientation's outline, solid, with its bar edge a thick band, over a faint outline of the screen as it is held now ([orientation.md](orientation.md#the-bars-arrows)) | Turns the screen between Upright and the turned orientation last chosen, Right edge up until one has been. See [orientation.md](orientation.md) |
| Light | a sun: a ring with eight rays | Turns the frontlight on or off at the brightness and warmth Preferences > Light holds. Nothing on the screen changes, and an open menu stays. No control has it by default. See [light.md](light.md) |
| Esc | an arrow going up and to the left, its head open | Lets go of the 5-way navigator's focus; nothing when nothing is focused. The 5-way Nav layout's slot 3 by default. See [navigator.md](navigator.md) |

| Control | Default |
|---|---|
| Left button, Right button | Page up, Page down |
| Bar slots 1 to 5 | Menu, Keyboard, Time, Up, Down |
| Bar slot 6 | Nothing (shown only with 6 slots) |
| Bottom button | Home, where Palm's own Home key sat |

**Any action, anywhere; Home stays.** Any control may take any action, and
two controls may share one (owner's direction, 2026-11-29: "don't block two
slots having the same action"). Choosing an action changes only that
control. The one rule: Home stays on at least one control the device shows
("require a home control, yes"). A bar slot past the bar's count is not
shown and does not count. Nothing is refused for it (2026-12-07): choosing
another action for the last control with Home moves Home, and the panel
says where ([The Buttons panel](#the-buttons-panel)). Until then that
choice was refused with a "Home is needed" alert, which the owner got
stuck on.
On the side buttons' rows Up and Down read "Page up" and "Page down", as in
v0.1; they are the same actions. v0.2's swap rule is gone.

**Up centered.** Slot 5 to Home, the bottom button to Down, slot 3 to Up
and slot 4 to Time puts Up right above the bottom button, which pages down.
They are ordinary choices, not a mode. Giving the bottom button Down first
moves Home to bar slot 1; give slot 5 Home and slot 1 Menu again. The design assumes the bottom
button is centered under the screen (x = 240, the middle of slot 3). That
is not measured.

**While something is open.** Home closes it and goes to the launcher.
Menu closes an open menu and does nothing over a popup or dialog, as in
v0.1. With a menu or popup open, a tap on any other slot closes it, as any
tap outside does; with a dialog open, the other slots do nothing. A blank
slot ignores the tap whatever is open. The side buttons and the bottom
button act only as Home or Menu while anything is open. Full refresh works
whatever is open, from a slot or a button, and leaves it open. Rotation
works whatever is open too: a menu or popup closes, and a dialog turns
with the screen.

**Nothing** may sit on any number of controls; the last Home becoming
Nothing moves Home, as any other action does.

**Fewer slots, more slots.** Going down from 6 to 4 hides the last slots
and their rows; their actions stay saved, so going back up brings them
back as they were. A count is never refused (owner, 2026-12-07: "it
should not be possible to get blocked"): one that would hide the only Home
gives Home to the bottom button as well, with no alert, as a change of the
bar's layout does ([navigator.md](navigator.md#the-setting)); the log says `ui:
buttons home_given control=bottom_button why=bar_slots`. Every action's icon
fits a slot of 80 px: the host tests check that nothing of it touches the
slot's edges. Settings saved by older firmware load with 5 slots.

### Full refresh

The owner asked whether the bar's slots could take a full refresh ("did we
ever add 'full refresh' as an option for those slots as well?",
2026-11-30). Full refresh is an ordinary action in every picker, and no
control has it by default.

- It redraws the screen as it is and asks for one full refresh, which
  clears the ghosts that fast refreshes leave. It changes nothing on the
  screen: the same page, the same memo with its cursor, and whatever is
  open over it.
- Like every full refresh, it starts the count of closes again (see
  [Refresh policy](#refresh-policy)), so the next automatic full
  refresh comes after five more closes.
- While typing, it refreshes the whole screen, not only the cursor's line.
- Its icon is the screen caught mid-flash, as a full refresh looks when
  it runs: a page whose top-left half is solid white and whose rest still
  shows three lines of text. It is the design's "Proposed A: the flash"
  (Figma page "Prefs index", row 4c), which the owner chose on
  2026-11-30; it replaced a circular arrow, the web's sign for reloading.
- Each press logs `ui: full refresh asked` after the control's line
  (`ui: bar slot=3 action="Full refresh"`, `ui: key left action="Full refresh"`).

### Scroll, an experiment

The owner asked to "investigate a up-and-down (both triangles) where you
flick up over it to scroll up and flick down over it to scroll down"
(2026-11-29). Scroll is an ordinary action in every picker; it is called
an experiment here, not on screen.

- A contact that starts on a Scroll slot does nothing when the finger
  lands. When it lifts, the firmware compares where it started with the
  last point the touch controller reported, and how long it was down
  (`src/ui/flick.h`), on the screen as the reader holds it:
  - down for more than 600 ms (`kFlickMaxMs`): nothing (`slow`);
  - at least 24 px up (`kFlickUpMinPx`) or at least 8 px down
    (`kFlickDownMinPx`), and more up or down than across: a flick up or
    down (`flick`); further across than up or down: nothing (`sideways`);
  - otherwise a tap, if it moved at most 16 px across
    (`kTapMaxAcrossPx`): on the slot's upper half it pages up
    (`tap_upper`), on its lower half down (`tap_lower`). The halves are
    the icon's two triangles; the middle row counts as the lower half.
    More than 16 px across is nothing (`sideways`).
  Up and Down act as from a bar slot: they close an open menu or popup.
  A button set to Scroll does nothing on a press.
- A flick on a list's own content turns the other way: up there shows the
  next page, as in WxOS, since the finger pushes the list
  ([scrolling.md](scrolling.md#flicking-a-page)). The slot keeps its own
  way, a flick up being Page up, as its triangles point.
- Why a flick down needs so much less travel than a flick up: in the
  device's log, the last point reported for a finger running off the
  bottom edge was never below about y 782, so flicks down that started
  on the bar around y 744 to 761 showed 8 to 38 px of travel, and most
  were under the first threshold of 24 px (owner, 2026-11-30: "scrolling
  up generally works but scrolling down tends to not register"). A flick
  up has the whole screen. The same thresholds hold turned, where the
  bar is a vertical strip: its bottom slot meets the screen's edge in the
  same way, and the other slots lose nothing by it.
- Every contact that starts on the slot is logged when it lifts, with
  the rule that decided it:
  `ui: flick slot=6 start=440,735 end=440,793 dy=58 ms=120 result=down reason=flick`,
  `result=up reason=tap_upper`, `result=down reason=tap_lower`, or
  `result=none` with `reason=slow` or `sideways`. The firmware's
  `ui: up seq=... held_ms=... last=x,y` line, which every contact already
  logs, is the same release seen from the input side.
- Where the finger goes: the touch panel covers the whole glass, bar
  included, and a contact is followed until it lifts wherever it is, so a
  flick that starts on the slot and runs up off the bar still counts. The
  GT911 sends no point with a lift, only a frame with no contacts, so the
  last point is the last one it reported while the finger was down
  (FreeInk's `pollGt911()` keeps it, and nothing is dropped). Whether the
  controller stops reporting a little short of the edge, and whether a
  flick down past it can touch the bottom button below, is not measured.
- The simulator's `FLICK:x,y,x2,y2[,ms]` step moves a finger at an even
  speed ([simulator.md](simulator.md)).

## Saved settings from v0.1

A format 1 (v0.1) or format 2 (v0.1 with the Text panel) record stored four
controls in v0.1's actions: the Left key, the Right key, the Home pad and
the Menu button, each Applications, Menu bar, Page up or Page down. It loads
into the new controls:

- The actions become Home, Menu, Up and Down.
- The side buttons keep theirs.
- The bottom button takes the Home pad's, swapped into the default device
  bar as v0.2 did: the slot that had that action takes Home. A Home pad
  left at Applications gives the bottom button Home and the default bar,
  so v0.1's defaults load as v0.2's.
- The Menu button's is dropped. Menu stays in slot 1 unless that swap moved
  it (a Home pad set to Menu bar puts Menu on the bottom button and Home in
  slot 1).
- The clock, auto-sleep (then called auto-off) and label style load as
  stored. An auto-off of 3 minutes, no longer a choice, loads as 5.

Format 12 (50 bytes) is format 11 with five bytes at the end: the bar
layout (0 Button Bar, 1 5-way Nav) and the 5-way Nav's four slots' actions, and
allows Esc, the twelfth action ([navigator.md](navigator.md)). A format 11
or older record loads as Button Bar with the 5-way Nav's default slots;
firmware from before format 12 refuses a format 12 record and starts from
the defaults.

Format 11 (45 bytes) is format 10 with one byte at the end: developer
mode on (1) or off (0) ([developer-mode.md](developer-mode.md)). A format
10 or older record loads with it off; firmware from before format 11
refuses a format 11 record and starts from the defaults.

Format 8 (40 bytes) is format 7 with one byte at the end: the system
font, now the default font (0 Classic, 1 Thin, 2 Compact, named Medium and then Mini until 2026-12-01; [fonts.md](fonts.md#the-collection-and-the-default-font)).
A format 7 or older record loads with Classic, the only font it knew;
firmware from before format 8 refuses a format 8 record and starts from
the defaults, as it does for any record it cannot read. Compact came later
in format 8 without changing its bytes: a record that chose it is refused
by format 8 firmware from before Compact (Classic and Thin only), which
then starts from the defaults, as it did for Full refresh in format 5.

Format 7 (39 bytes) is format 6 with three bytes at the end: the light
on (1) or off (0), its brightness and its warmth (0 to 4). It allows Light,
the eleventh action (stored as 10). A format 6 or older record loads with
the light off, at brightness 3 and Neutral; firmware from before format 7
refuses a format 7 record and starts from the defaults.

Format 6 (36 bytes) is format 5 with two bytes at the end: the
orientation and the last turned one (0 Upright, 1 Right edge up, 2 Right
edge down; the last turned is never Upright). It allows Rotation, the tenth
action (stored as 9). A format 5 record loads upright, turning to Right
edge up; firmware from before format 6 refuses a format 6 record and starts
from the defaults.

Format 5 (34 bytes) stores nine controls, the sixth bar slot added before
the bottom button, allows Scroll, and ends with the bar's slot count and
the keyboard layout. Full refresh, the ninth action (stored as 8), came
later without changing format 5's bytes, so every older record loads as
it did. Firmware from before it refuses a record that uses it and starts
from the defaults, as it does with any record it cannot read. A format 4 record (31 bytes) stored eight controls in
seven actions and ended with Show lowercase letters; it loads with 5 slots,
slot 6 Nothing, and QWERTY. A format 3 record (v0.2, 30 bytes) is format 4
without its last field, and loads with Show lowercase letters Off. A format
3, 4 or 5 record loads as stored, repeated actions included. v0.2 let
Nothing take Home off every control; such a record, or one whose only
Home is on a slot the bar does not show, loads with Home on the bottom
button.

## App preferences

Palm OS kept each app's preferences apart from the system's
(`PrefGetAppPreferences`, `PrefSetAppPreferences`): keyed by the app,
versioned, at their defaults when none were saved. `src/ui/app_prefs.h`
does the same. An app declares an `AppPrefsSpec`: its name, a version, and
a few preferences, each a choice among named values (or a number). That
declaration gives it, with no change to the mechanism:

- its record in NVS, `ap-<app>`: `X4AP`, the version, the number of
  values, a byte per choice (4 per number), a CRC-32. Nothing saved, a
  damaged record, or a version this build does not know load the
  defaults; a record from before a preference was added at the end loads
  with that one at its default, so adding one needs no new version.
  The firmware logs `ui: app prefs load app=... key=... bytes=...
  result=loaded|none|damaged|version` at boot and `ui: app prefs saved
  app=... key=... bytes=... ok=1` after a change;
- its lines in every snapshot's settings.txt, `<app>-<key>: <choice>`,
  which Restore's "Restore settings too" applies
  ([storage.md](storage.md#snapshots));
- its Preferences dialog, a picker row per choice with OK and Cancel, from
  Preferences… in its Options menu.

The apps with preferences are listed once, in `src/ui/app.cpp`
(`kAppPrefsSpecs`): Memos, Tasks and the launcher (Display Options…, its
own menu item, [below](#display-options)) today, a new app's specs going
at the end so each app keeps its place. A second kind of spec, `Unsaved`, is for
an app's state, such as where the person was, as Palm's unsaved
preferences were: kept under `as-<app>`, never in a snapshot or a dialog,
and harmless to lose. Memos, Preferences, Tasks and Calc use it, below.

## Where each app was left

Every app reopens where it was left, from the launcher or from another
app, not only after a sleep. Each keeps an `Unsaved` record
([App preferences](#app-preferences)), declared in `src/ui/app.cpp`
(`kMemosState`, `kPrefsState`), `src/ui/app_tasks.cpp` (`kTasksState`)
`src/ui/app_calc.cpp` (`kCalcState`), `src/ui/app_timer.cpp` (`kTimerState`)
`src/ui/app_fonts.cpp` (`kFontsState`), `src/ui/app_reader.cpp`
(`kReaderState`) and `src/ui/app_datebook.cpp` (`kDatebookState`):

| App | Keeps | NVS key |
|---|---|---|
| Memos | The memo open, by its id, or 0 for the list; in a memo, the cursor's place if it was being typed in, else the first line shown, each as a byte offset into the text, so it survives a new wrap (another font, held another way); whether it was typed in; the list's page; the category the list showed (0 for All, else its number plus one) | `as-memos`, 30 bytes (26 before categories) |
| Preferences | The panel last open, and whether its index was showing | `as-prefs`, 18 bytes |
| Tasks | The task whose description or note was open, by its id, or 0 for the list; the cursor's place, or the note's first line shown, as a byte offset; whether it was typed in; the list's page; whether it was the note; the category the list showed ([tasks.md](tasks.md#where-tasks-was-left)) | `as-tasks`, 34 bytes (30 before categories) |
| The launcher | Its page, in memory and in the sleep record, as before; and the category it shows, 0 for All, else its number plus one, written at every change, not only on leaving, so a restart comes back to it | `as-launcher`, 14 bytes |
| Calc | The number shown, the operation waiting, the memory, and what = repeats ([calc.md](calc.md#where-calc-was-left)) | `as-calc`, 38 bytes |
| Timer | The countdown: its state, duration, end and what was left when paused. Written at every change, not only on leaving, since it runs wherever the person is ([timer.md](timer.md#where-it-is-kept-as-timer)) | `as-timer`, 30 bytes |
| Fonts | The font shown (its family and style), the view, its page, and the glyph view's character ([fonts-app.md](fonts-app.md#where-it-was-left-as-fonts)) | `as-fonts`, 30 bytes |
| Reader | The view, and seven books, the most recently opened first, each its key and its place (the chapter and a byte offset in its text); and the library's order ([reader.md](reader.md#where-it-is-left-as-reader)) | `as-reader`, 74 bytes |
| Datebook | The view (Day, Week or Month), the day shown plus one, and the event whose note was open, or 0. From the launcher it opens on today in that view; after a deep sleep, on the day it was left on ([datebook.md](datebook.md#where-datebook-was-left)) | `as-datebook`, 22 bytes |

- **Written when the person leaves the app:** Home, another app (the
  launcher's Options > Preferences from Memos), sleep, and Restart in
  Preferences > Storage. Never while typing or paging, and only when
  something changed, so NVS sees at most one write per app per change of
  app. A memo is saved first, as leaving it always did.
- **Read when it opens.** Memos opens the memo it was left in: with the
  keyboard open, to be typed in at the cursor's place if it was being
  typed in (else at its end, as any memo opened with the keyboard up);
  with it closed, reading, on the page with the cursor's line, or on the
  page that starts at the line first shown. Without a memo, the list's
  page. A memo deleted since, or gone after Import or Restore, opens the
  list; a place past the end of a text that Import or Restore shortened is
  its end. Preferences opens on its panel, or its index.
- **At a wake, one rule:** the sleep record decides the screen shown after
  a wake from deep sleep ([power.md](power.md)); an app's state decides
  only where that app opens when it is opened. Sleep writes both from the
  same moment, so they agree.
- **Logs.** The App: `ui: app state load app=memos memo=00000003
  offset=144 typing=0 list_page=1 result=memo` (or `result=list`,
  `result=missing`) as Memos opens, `ui: app state load app=prefs
  panel=light index=0`, and `ui: app state save app=... changed=1 why=home`
  (`why=app`, `sleep`, `restart`) as it is left. The firmware: `ui: app
  state read app=memos key=as-memos bytes=30 result=loaded` at boot and
  `ui: app state written app=memos key=as-memos bytes=30 ok=1` for each
  write.

## The launcher's categories

The owner asked for them with the cull: "in palmOS, pressing the home
button cycled categories ... add at least one [category] in addition to
unfiled and all when we do the fake icon cull" (2026-12-01), and agreed
the seeds and the rules below. The design is the Figma page "Categories",
rows 6a (the picker), 6b (Home), 6c and R2-6c (App > Category…, Proposal
A) and 7 (the card). The model is Memos' and Tasks' (`src/store/categories.h`,
[storage.md](storage.md#categories)).

- **The categories.** All and Unfiled built in, and the launcher starts
  with three of its own, seeded once as ordinary categories: Main (Datebook,
  Memos, Reader, Sync, Tasks), System (Drive, Files, Preferences) and Utilities (Calc, Clock, Fonts, Timer).
  They are renamed, deleted and added to with the same Edit Categories
  dialog the apps use, up to 15. Deleting one moves its apps to Unfiled,
  as Palm did; merging moves them to the other.
- **An app a later build adds** lands where a new device would put it. On
  a device seeded before it, the first boot that finds the app with no
  category stored files it once, in the category its seed names when the
  launcher has one by that name (Fonts: Utilities), else Unfiled, and
  keeps that, so moving it later sticks (`ui: category member new
  app=launcher member=fonts number=3`). Restoring a snapshot from before
  the app files it the same way. Until Fonts (2026-12-01) such an app was
  always Unfiled; no app had been added since the categories came.
- **A card app** is filed the same way the first time it is seen, by the
  category its app.txt names, under `card-` and its folder.
- **The picker** at the right of the title row lists All, the categories A
  to Z, Unfiled, then Edit Categories… under a rule, as in the apps.
  Choosing one shows its apps A to Z from the grid's top left, from its
  first page; a category with no apps says so ("No apps in Games"). The category
  shown is in `ui: shown` lines by its number (`category=1`, Main as it
  starts; 0 is Unfiled, and All says nothing).
- **Home on the launcher** with nothing open steps to the next category:
  A to Z, then Unfiled, then All, and round again, passing any with no
  apps, Unfiled included (Palm's launcher cycled its categories; that it
  skipped empty ones is this build's choice, owner agreed). With the
  seeds: All, Main, System, Utilities, All. Each step is one fast refresh
  (`ui: launcher category=2 apps=3 why=home`). Home over a menu or
  dialog on the launcher still only closes it. Home from an app opens the
  launcher on the category it last showed.
- **Kept across sleep and restart.** The category shown is the launcher's
  state, `as-launcher` in NVS ([App preferences](#app-preferences)),
  written at every change, from the picker, Home or a delete; a deep
  sleep's wake and a restart come back to it, and to the page the sleep
  record holds within it. A category deleted since shows All.
- **On the card,** categories.txt has the launcher's names
  (`launcher: Main`) and each app's category by name (`app-calc:
  Utilities`); snapshots carry them and Restore brings them back
  ([storage.md](storage.md#categories)).

### App > Category…

The launcher's App menu has one item, Category…: a dialog titled
Category listing every app A to Z by its whole name (Preferences, not
Prefs), each with its own picker of the launcher's categories (the
categories, Unfiled, Edit Categories…; no All). It edits a copy: OK
applies every change in one write, Cancel drops them. The launcher stays
on the category it showed.

- **Layout** (rows 6c and R2-6c, Proposal A). 464 px wide, rows 64 px
  apart, the first row's text 68 px below the dialog's top; the name at
  24 px in, the picker's chevron at 242 and its value at 272. OK and
  Cancel, 140 x 56, 12 px under the last row. Upright the dialog's foot is
  at y 694 (8 px above the keyboard's rule when it is open), and it grows
  a row per app: the seven from y 86.
- **A longer list** stops growing when the dialog would reach y 22 and
  pages: eight apps a page upright, five turned (where OK sits 4 px under
  the rows and the dialog 8 px from the area's top and foot), three above
  the keyboard. The launcher's scroll bar sits inside the dialog's right
  edge, its middle 20 px in, showing where the page is; Up and Down, the
  side buttons and its arrows turn a page; choices are kept across pages.
  Turned, the seven take two pages of five. The host tests page a 23-app
  list; today's build never shows one upright.
- **A row's picker** opens over its row, the chosen category over the
  row's value, as Task Details' does, moved up to stay on the screen.
  Edit Categories… opens Edit Categories over the dialog and comes back to
  it; a category deleted there moves the rows that held it to Unfiled.
- **Logs:** `ui: dialog open name=app_category apps=6 rows=6 pages=1`,
  `ui: app category row=5 category=1`, `ui: app category page=2/3`,
  `ui: dialog ok name=app_category changed=1 stored=1` (and `ui: category
  member app=launcher member=timer number=1` for each app moved), `ui:
  dialog cancel name=app_category`.

## Display options

The launcher's own preferences, as Palm's launcher had them: Options >
Display Options… opens a dialog with OK and Cancel, the same kind as
Memos' Preferences ([App preferences](#app-preferences), kept as
`ap-launcher`):

| Row | Choices | Default |
|---|---|---|
| Spacing | Normal, Wide (1 px more between letters) | Normal |

**The labels are always Compact** (owner, 2026-12-04: "the launcher icons
should use compact for now without customization, but the rest of the
launcher should use the selected font"). The rest of the launcher, its
title row, menus and dialogs, is in the default font and laid out for its
line ([layout.md](layout.md)); a cell is the icon's 98 px band and one line
of Compact, 120 px, in every font. From 2026-12-01 to 2026-12-04 the
dialog had a **Font** row, Compact to start with, and the launcher laid
out for it. The Font is retired (`AppPref::retired`): it keeps its place
in the `ap-launcher` record, so Spacing keeps its own, but no dialog shows
it, settings.txt has no `launcher-font` line (one in an older file is
ignored) and nothing reads a stored one. **Spacing** is applied when
drawing (`Surface::text`'s `tracking`), so it costs no font data. It shows
as the dialog closes with OK, and a snapshot's settings.txt holds it as
`launcher-spacing`. The Options menu is Preferences, Display Options… and
About, Palm's order.

![](screens/launcher-display-options.png)

## Launcher label text

The labels under the launcher's icons are in Compact's Standard
([Display options](#display-options)), each under its icon.

**Wrapping.** A label wraps at its last space when wider than the cell less
6 px. None of today's eight labels has a space. The label's top stays 90 px
into the cell; a second line sits one line lower.

**Where Spacing was.** Until 2026-12-01 Spacing was a row of
Preferences > Text, stored in the settings record's label bytes and as
`label-spacing` in settings.txt. It moved to Display Options with the
font collection. The settings record keeps the byte: an older record
with Wide loads with the launcher's Spacing Wide, its own byte then
written Normal, once (`App::moveOldSpacing()`, logged `ui: label spacing
moved to=launcher spacing=Wide why=boot`); a snapshot whose settings.txt
says `label-spacing: Wide` does the same on Restore (`why=restore`).

**What it was.** Until 2026-12-01 the panel also had Size (16, 18, 20 px),
Weight (Medium, SemiBold, Bold) and Rendering (Standard, Hinted, Dark), 27
cuts of Inter made ahead of time (Hinted by FreeType's auto-hinter), to
find the best small-label style on the glass. They went with Inter, when
every text moved to the pixel fonts. A stored record still holds their
three bytes and loads as before: they are written as v0.1's 20 px, Medium
and Standard and ignored when read (`kLabelStyleBytes` in `settings.h`).
A snapshot's settings.txt from before has `label-size`, `label-weight`
and `label-rendering` lines; Restore skips them.

## Stippled icons

The launcher's icons have a part gray, drawn as a 1 px stipple, the
checkerboard the dividers use in Mono (owner, 2026-12-08, after the
Reader's thin stippled rules: "I bet a bunch of them would look pretty
snazzy that way"). Three design rounds on the Figma page "Launcher
icons" chose them; what ships is [the picks](#the-picks), and the
rounds' other drawings stay behind build flags.

### The picks

| Icon | Gray | From |
|---|---|---|
| Calc | the display | A ("love it") |
| Clock | the face, the hands solid with a white edge | A ("sublime") |
| Datebook | the band under the rings | A ("A by a hair") |
| Drive | a memory card's label, under its three contacts | the one proposal, for the owner's review (2026-12-08) |
| Files | a folder's inside | chosen from three (2026-12-10) |
| Fonts | none | solid |
| Memos | the two lower lines; the first line solid, as a heading, on a white page | a mix of A and B ("let's mix it up") |
| Prefs | each track above its knob, solid below, ends square | B, "stubby instead of pointy" |
| Reader | the lines, their ends by the spine bent down along the pages' top edge | B, "bend the very edges of the lines" |
| Sync | none | solid |
| Tasks | the tick, 7 px wide, in a white box | new ("white bg, dark gray check") |
| Timer | sand in the upper bulb | A ("there's still time") |

Every gray area runs flush to its outline, and a solid mark on gray keeps
a white edge a pixel wide (round 2, "2 Flush"; the owner on the mix: "the
tool of using the gap some places but not others is very cool"). Memos'
other mixes (`drawMemosMix()`: 1 the page gray, the first line solid and
the others gray with white edges; 2 the lines solid, gray, solid) are
drawn for the design page only. `drawPickedIcon()` in `src/ui/icons.cpp`
draws the picks; `IconStyle::Picks` is the default, and
`-DX4_UI_STIPPLE_ICONS=0`, `1` or `2` builds the icons as they were, or
round 1's A or B, which then log `ui: stipple ...` at boot.


### Sync, redrawn

Sync's icon was drawn again from scratch (owner, 2026-12-08: "those
arrow heads are real jacked. riff away"; of seven options, "ship #3"):
two arrows round a rounded square, its stroke 4 px and its middle 36 px
across, corners of radius 6. Each head is a stair of whole pixels, a
14 px row and then a pixel in on each side a row, 7 rows, so its sides
are 45 degrees and the same both sides; the old heads were two stroked
lines meeting in a mitre, which Mono cut into uneven steps. The Sync app's
button draws the same mark, `drawSyncMark()` in `src/ui/icons.cpp`, at
the same size (the old mark there was the launcher's size too, radius
23 to 24). The other options are in the design page's "Round 5" row.
### Round 1: two proposals an icon

| Icon | Proposed A | Proposed B |
|---|---|---|
| Calc | the display gray | the case's face gray, display and keys solid on it |
| Clock | the face gray | the time from twelve to the long hand, a gray wedge |
| Datebook | the band under the rings gray | the page under the band gray, the marked day solid |
| Fonts | solid | solid |
| Memos | the page gray, the lines solid | the lines gray, as pencil |
| Prefs | the sliders' tracks gray | each track gray above its knob, solid below |
| Reader | the pages gray, the lines solid | the lines gray |
| Sync | solid | solid |
| Tasks | the box gray, the tick solid | (A) |
| Timer | sand in the upper bulb | sand in the lower bulb |

Fonts' "Aa" and Sync's arrows are strokes with no area to fill; gray
strokes would read as a lighter weight, not a part. Each icon's gray runs
flush to its outline (`Pen::kFlush`, round 3: the owner's pick of round
2's "2 Flush"), and a solid mark on the gray (a hand, a tick, a key) has
a white edge a pixel wide. Round 1 stopped the gray a pixel short of the
outline. The checkerboard's phase is the same everywhere; along a
straight outline the other phase would only shift the dots one pixel
along the edge, so it reads the same. The stipple is `Surface::checker()`, `checkerRoundRect()`,
`checkerEllipse()` and `checkerPolygon()`: a pixel is black where its x + y
on the screen is even, so fills side by side line up whatever the shift.
Gray4 draws the light gray there instead, as `chrome::divider()` does.
Inverted, as the 5-way navigator's focus draws a cell, the checkerboard
stays a checkerboard (its phase flips).

`IconStyle` in `src/ui/icons.h` picks Picks (the default), Solid,
StippleA or StippleB; build with `-DX4_UI_STIPPLE_ICONS=1` (A) or `2` (B)
to try one on the device. `test_icon_stipple` renders every icon in each style,
enlarged 4x and 1:1, upright and inverted (`ui-mono-icon-<app>-<style>*`),
a sheet of them all (`ui-*-icons-stipple-sheet`) and the launcher in each
style, upright, turned and with Clock focused (`ui-*-launcher-stipple-*`,
in every font's folder).

### Round 2: how the fill meets the outline

Proposed A on the device looked right as a whole (owner, 2026-12-08:
"writ large, the on-device looks amazing already"); round 2 asks how the
gray meets the outline, with Clock as the test case (`kClockVariants`,
`drawClockVariant()` in `src/ui/icons.cpp`):

| Variant | The face's gray | What it does to the ring |
|---|---|---|
| 1 Ref | 50%, a 1 px white gap at the ring, white edge on the hands (Proposed A) | the ring reads at its 4 px, clean on both sides |
| 2 Flush | 50%, no gap | the ring's inner edge turns ragged and it reads about half a pixel heavier |
| 3 Flush odd | as 2, the checkerboard's other phase | the same weight as 2; which pixels touch the ring differ, but on a circle both phases touch it in black about as often |
| 4 No halo | 50%, the gap, no white edge on the hands | the ring as 1; the hands read a little heavier and softer at their edges |
| 5 Bare | 50%, no gap, no white edge | the heaviest at 50%: ring and hands both lose their inner edges |
| 6 Light | 25% (one pixel in four), the gap and the white edges | a lighter face; the ring reads lighter too, since less dark sits beside it |
| 7 Dark | 75%, the gap and the white edges | a dark face; the gap and white edges stand out as white rings |
| 8 Bare light | 25%, no gap, no white edge | at 25% the dots seldom touch the ring, so the gap matters little |

25% and 75% are a 2 x 2 pattern in the screen's phase (black, or white,
where x and y on the screen are both even). The phase flip and the other
densities are drawn only here; the stipple primitive stays at 50%.

**The sampler build.** `-DX4_UI_STIPPLE_SAMPLER=1` (with
`PLATFORMIO_BUILD_FLAGS`) draws the eight variants in the launcher's
cells in order, labelled "1 Ref" to "8 Bare light", then Clock as it is,
"9 Solid", in place of the apps. A tap on a cell still opens the app that
would be there. The boot log then has a line `ui: stipple sampler=1
style=0 variants=8` after `ui: boot`; a build without the flag (and with
the Solid style) does not print it. `test_clock_fill_variants` renders
each variant (`ui-mono-icon-clock-v<n>*`), a sheet
(`ui-mono-clock-fill-variants-sheet`) and the sampler's launcher
(`ui-*-launcher-stipple-sampler*`).

### Round 3: every icon flush

The owner chose 2 Flush ("clock #2 is a solid winner"), so
every stippled icon, A and B, now fills flush to its outline and keeps the
white edge round solid marks on the gray; Proposed A's Clock is variant 2,
pixel for pixel. The sampler still shows all eight variants.

## Refresh policy

| Event | Refresh |
|---|---|
| A restart or power-on | Full for the [splash screen](power.md#the-splash-screen), then fast for the first screen |
| A wake from sleep | Full |
| A tap or key that changes the screen | One fast refresh |
| A launcher icon | Fast with the cell inverted, then fast with the app |
| Closing a menu, popup or dialog, however it closes | Fast, and full on every 5th close since the last full refresh |
| Leaving an app, for the launcher or another app | Full |
| A control set to Full refresh | Full, of the screen as it is |
| Turning the screen (Rotation, or Preferences > General > Orientation) | Full |
| A tap or key that changes nothing | None |

On the device in v0.1, a full refresh on every close took about 1.6 s with
a black flash, which the owner found too strong. A fast refresh takes about
0.6 s with no flash but leaves ghosts, so a full one still comes every few
closes and on leaving an app. The 5 is `kFullRefreshEveryNthClose` in
`src/ui/app.h`, to be tuned on the device. Every full refresh, boot
included, starts the count again. Closing a menu by choosing an item counts
as a close, whatever the item opens, except Preferences from another app,
which leaves that app. The launcher is not an app: Preferences from the
launcher's menu is a close. The windowed refresh is not used.

## Render modes and gray

The panel's 4-level gray path has never been tried on this device, so the
firmware draws in **Mono** by default. Gray4 is one build flag away
(`-DX4_UI_RENDER_GRAY=1`) and the simulator renders both.

| | Mono | Gray4 |
|---|---|---|
| Output | 1 bit: tone < 128 is black | Nearest of black, dark, light, white |
| Command button fill | None | Slight gray (normal) or light gray (primary) |
| Command button shadow | None: a 2 px border the same weight all round (owner, 2026-12-05; until then hard, 1 px right and down) | None (until 2026-12-05 soft, 2 px down, 4 px blur, 30%) |
| Dropdown and popup shadow | Hard, a 1 px checkerboard of black pixels over what is there, 6 px right and down ([layout.md](layout.md#lists-and-menus)) | Tight, 2 px down, 4 px blur, 30% |
| Scroll track | 1 px solid line | Light gray, 2 px |
| Scroll thumb | Black, 4 px | Dark gray, 4 px |
| Text and shape edges | Thresholded | Anti-aliased to the nearest level |

**The scroll bar** was restyled on 2026-12-01 at the owner's word: "the
stippled line is a lot. we can use just gray. but I'd like to make the
scrollbar a bit less strongly bolded anyway. let's try making the bar 1/3
or so of the width of the arrow head. the full length of the bar should be
a very light gray. the filled in area of the bar should be a medium gray."
The arrows, 12 px across, are as they were; the thumb is 4 px, a third of
them, and at least 12 px tall, in a list of many pages. Near the bar, a
drag turns the pages ([scrolling.md](scrolling.md)). Gray4 draws the track in light gray (0xAA, the lightest level the
panel has) and the thumb in dark gray (0x55). Mono has no gray: a dither
is what the dotted track was, so it draws a 1 px solid track and a solid
4 px thumb, which reads lighter and thinner without the stipple. Before,
the track was 4 px of light gray (Mono: 2 px dotted) and the thumb 14 px
black. One drawing (`chrome::scrollBarIn`) serves every scroll bar: the
launcher's, the Memos and Tasks lists', a memo's and a note's,
Preferences' index and panels, Restore's list, and App > Category…'s.

Gray values used. The panel's levels are taken as evenly spaced tones; how
they look on the glass is unknown.

| Design | Tone | Gray4 level |
|---|---|---|
| Black | 0x00 | black |
| `#666` field frame | 0x55 | dark (0x55) |
| `#bfbfbf` primary button, scroll track | 0xAA | light (0xAA) |
| `#e6e6e6` slight gray on command buttons | none of its own | checkerboard of light and white |
| Shadows | blended, then quantized | mostly light, fading to white |

The design's 0.90 "slight gray" has no device level. It is drawn as a 1-pixel
checkerboard of light gray and white, which averages about 0.83.

In Gray4, `main.cpp` uses FreeInk's absolute grayscale path: the 1-bit base
with the requested refresh, both planes, the gray waveform, then
`cleanupGrayscaleBuffers` with the base. This path compiles and runs in the
simulator only.

## Where it departs from the design

- **Set Time's boxes.** At 120 px, "10" and "00" are wider than the drawn
  120 and 160 px boxes. The hour box grows leftward from the colon to fit
  its digits, and the minute box is 172 px.
- **Set Date** is not drawn in the design. It uses Set Time's frame, spinners
  and buttons, with day, month and year fields in 48 px bold.
- **Front light** is in the design's General panel, under the dialog. It is
  left out: there is no front-light control yet.
- **Mono primary button.** With no fill in Mono, OK and Done look like the
  other buttons and are marked only by coming first, as in design option D.
- **Side button names.** The design's popup lists Up and Down, and its
  side button rows read "Page up" and "Page down". The build offers the
  same eleven actions on every row and names Up and Down "Page up" and
  "Page down" on the side buttons' rows and in their lists.
- **The Buttons panel's popup** opens with the current choice over the row,
  in 60 px rows, as every other popup does. The design draws it hanging
  below the row in 48 px rows.
- **Popups** take the dropdowns' new tight shadow in Gray4, so the two kinds
  of list look alike. The design draws only the dropdown.
- **The build id** is not in the design.
- **Preferences' Done** is 130 x 56 px at the panel's lower left, as a
  memo's Done is, where the design draws 112 x 52 at y 652; the Buttons
  and Text panels' Default moved beside it, 162 px in. The design draws
  only General opened from the index. With Done always on screen, panels
  show through a window above it, so General now takes two pages above the
  keyboard and turned, where it fitted before.
- **The panel picker's order** is the index's (Display, General, Light,
  Storage, Wi-Fi, Buttons, Keyboard, Text); it was the old picker's.
- **Full refresh** and its icon, a circular arrow, are not in the design.
- **Menus** for screens the design does not draw are this build's choice:
  launcher App and Options, Memos Record and Options, and Preferences'
  and Timer's Options; Calc is not in the design at all
  ([calc.md](calc.md)).
- **App > Category…'s title band** is the house dialogs' 56 px, where
  the design draws 48; the rows are where the design puts them.
- **The battery** fills to the level read, in quarters; the design's
  drawing is its three quarters. The charging bolt, the question mark for
  a level not known, and Preferences > General's read-only Battery row
  are not in the design.
- **The Text panel** is not in the design. It follows the Buttons panel:
  labels on the left, pickers on the right, Default at the bottom. Its
  one row, Default font, came with the font collection (2026-12-01); its
  preview of launcher cells went with Spacing, to Display Options.
- **Display Options** is not in the design. It is Palm's launcher's
  dialog of that name, drawn as every app's preferences dialog.
- **Kerning** is not applied, as Palm's fonts had none: each glyph's
  spacing is built into it ([fonts.md](fonts.md)).

## Limits

- **Auto-sleep** is acted on, with the power button: see
  [power.md](power.md). There is no power-off.
- **The clock** is the clock chip's, read at boot, at each wake and once a
  minute, and written by Set Time and Set Date
  ([power.md](power.md#the-clock)). A chip that has lost its time makes
  the boot ask for the time and date. There is no time zone and no
  daylight saving.
- **The time on screen updates only when the screen redraws** for another
  reason, except on Clock's face, which redraws each minute
  ([clock.md](clock.md)).
- **Settings in NVS share the stock firmware's NVS partition.** The first
  save adds the `organizer` namespace there. The bring-up journal's stock
  backup will no longer match that partition byte for byte.
- **A tap during a refresh is queued** in the default build, which
  refreshes in the background (see [memos.md](memos.md#refresh-and-taps)).
  Built with `-DX4_UI_ASYNC_REFRESH=0`, refreshes block and such a tap is
  lost (see [simulator.md](simulator.md#a-contact-during-a-refresh)).
  Opening an app takes two fast refreshes, about 1.2 s.
- **The bottom button's position is not measured.** The design assumes it is
  centered under the screen, under slot 3.
- **Gray4 is untested on the device**, as above.
