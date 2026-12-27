# Memos and storage

Memos is the organizer's first real app: memos you can read, type, add and
delete, kept in the device's flash and still there after a restart. The
design is page "Keyboard and Memos" of the Figma file
[X4 Pro organizer](https://www.figma.com/design/52wsaxxVcZibSB6XjRVV3g):
row 1b for the docked keyboard, rows 3 and 4 for Memos. Stroke input (row
2) and the popup keyboard (row 1) are not built. Categories are page
"Categories" of the same file ([below](#categories)).

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The screens | `src/ui/app.cpp` | The list, a memo to read, the editor, the Delete alert, and what each tap does. |
| Keyboard | `src/ui/keyboard.h` | The layouts (letters in QWERTY or A to Z, numbers, symbols), where each key is, which key a tap hits, shift, and drawing; and the turned strip's. The layouts' characters, the keys' kinds, what a key types and the hit test within a row are in `src/ui/keyboard_keys.h`, shared with WxOS's keyboard ([wxos.md](wxos.md#the-keyboard)). |
| Text | `src/ui/text.h` | Wrapping a memo into lines, and between a tap's position and a byte offset. |
| Memos | `src/ui/memos.h` | `MemoBook`: memos as records in the record store's `memos` collection, the list's order (Sort by), the placeholder memos, and moving the old memo files in. Memos' preferences (`kMemosPrefs`). |
| App preferences | `src/ui/app_prefs.h` | Each app's own preferences, Palm-style: the stored form, the snapshot lines, and (in `app.cpp`) the dialog built from them. |
| Categories | `src/store/categories.h`, `src/ui/app_categories.cpp` | The model (names, numbers, seeding, the card form) and the screens: the pickers, Edit Categories and its dialogs, Memo Details. |
| The record store | `src/store/` | One file per app in flash, and a plain-text copy of every record on the card ([storage.md](storage.md)). |
| Old memo files | `src/ui/records.h`, `src/main.cpp` (`LegacyMemoFiles`) | The old format's folder, read once to move memos into the store. |
| Flash | `src/main.cpp`, `src/storage/data_mount.h` | Mounting the data partition under the never-format rule, the store's files, the input queue, and how a line refresh reaches the panel. |

Everything under `src/ui/` is plain C++ and runs in the host tests and the
simulator unchanged.

## What it does

- **The list.** Each memo's first line is its title, cut with an ellipsis
  to fit, numbered, 9 to a page in every font (see
  [Preferences](#preferences)), in the order Sort by sets. New is under the rows. The title picker
  shows the category the list shows, All by default
  ([Categories](#categories)). With the keyboard open
  (the Keyboard control opens it on any screen, see
  [launcher.md](launcher.md#the-keyboard-on-every-screen)), the list shows
  5 rows a page with New where a memo's Done is, and **typing starts a new
  memo** with what was typed, as Palm's Memo Pad did.
- **Reading.** A memo fills the screen on dotted rules, 11 lines in
  every font, with Done and Details… at the bottom. Up and Down (the device
  bar's, the side buttons', or the scroll bar's arrows) turn a page of a
  line less (10), so the last line of a page shows again at the top of the
  next.
- **Done** in the memo's button row saves the memo and goes back to the
  list, on the memo's page, whether the keyboard is up or not, as Palm's
  Memo Pad did. Saving writes only when the text changed.
- **Typing.** Tapping the text opens the keyboard with the cursor where the
  tap was. The text shrinks to seven lines (twelve in Compact) with Done
  and Details… on the action bar at its bottom, and the keys dock below
  it, at the foot of the screen. The view follows the cursor. Tapping the text again moves the
  cursor. Up and Down scroll 5 lines.
- **The keyboard.** Keys are 45 x 56 px, ten across, QWERTY by default.
  Letters, numbers (123) and symbols (#+= from numbers); ABC goes back. Shift gives
  one capital: the next letter is a capital and shift turns off. Tapped
  again before that letter, it turns off. There is no caps lock (owner's
  direction, 2026-11-29). Delete removes the character before the cursor;
  return starts a new line. It types printable ASCII. Keys draw no press
  feedback.
- **Turned**, the keyboard is a strip of 62 x 48 px keys beside the text,
  always A to Z, with a Tab key that types four spaces
  ([orientation.md](orientation.md#the-keyboard-strip)).
- **Alphabetical.** Preferences > Keyboard and Buttons, Layout, Alphabetical, puts the
  letters in A to Z order as Palm OS's keyboard did (owner's direction,
  2026-11-29: "in palmOS the keyboard took on a abc sequence keyboard could
  we build that?"), on the same grid with the same key sizes: A to J on the
  first row, K to S on the second (inset half a key at each end, as A to L
  is), and Shift, T to Z and Delete on the third. The bottom row, numbers
  and symbols are the same in both. Show lowercase letters applies to both.
  It is saved with the other settings; ABC from numbers comes back to the
  letters in the chosen order.
- **Capitals or lower case on the keys.** By default the letter keys show
  capitals whether shift is on or not; shift decides only what is typed,
  and its own key shows whether it is on. Preferences > Keyboard and Buttons, "Show
  lowercase letters", On, shows lower case while shift is off and capitals
  while it is on, as phones do. It is saved with the other settings.
- **How the keys look.** One grid under the dock's 4 px black rule: a 1 px
  divider between rows, across the screen, and one between neighbours in a
  row, and no frame around each key. The wide keys (shift, delete, 123,
  space, return) are wider cells of the same grid. The second row, A to L,
  is inset half a key at each end with a divider there too, so A and L are
  as wide as the other letters (owner's direction, 2026-11-29). The half
  key beyond each end is blank; a tap there types A or L, as on phones.
  The numbers' and symbols' second rows are the same shape. The dividers
  are gray: light gray in Gray4, and in Mono, which has no gray, every
  other pixel black.
- **Hide** sits between 123 and the space bar on the bottom row of every
  layout, a letter key's width (45 px) taken from the space bar, and closes
  the keyboard, as the Keyboard control does (owner, 2026-12-24: "a thiner
  button inbetween the 123 and the space bar";
  [without-the-device-bar.md](without-the-device-bar.md)). It logs
  `ui: kb key=hide`, then `ui: keyboard close why=hide_key`. A dialog
  typed into (a category's name, Wi-Fi's network and password), whose
  keyboard opens and closes with it, has a keyboard without Hide: its
  bottom row is 123, the space bar from x 98 to 337 as before, the full
  stop and return, and a tap where Hide would be types a space (owner,
  2026-12-24: "let's have a variant/option that doesn't have the key").
  The turned strip has none.
- **Icons on the keys.** Shift, delete, space, return and Hide draw icons, not
  words (owner's direction, 2026-11-29): an outline arrow up, a key shape
  pointing left with an x in it, an open box, an arrow down then left,
  and the keyboard small over a down chevron.
  They are this project's own drawings (`src/ui/icons.cpp`), 3 px strokes
  placed on whole pixels so they stay crisp in Mono. The layout keys keep
  their text: 123, #+= and ABC. Shift on turns its key black with a white
  arrow, in both modes.
- **Closing the keyboard without leaving the memo** is its Hide key, or
  the floating bar's Keyboard. It saves the memo and gives it the full height
  again, with the cursor's line in view.
- **The keyboard outside a memo.** Leaving a memo by Home, a menu item or
  New Memo leaves the keyboard open on the next screen; Done and Delete
  Memo close it. A memo opened from the list while it is open opens to be
  typed in, the cursor at the end.
- **New** opens an empty memo with the keyboard up, numbered after the last
  ("Memo 10 of 10"). It is stored on Done once it has text.
- **An empty memo is thrown away on Done,** whether new or emptied with del.
- **Record menu.** On the list, New Memo. In a memo, New Memo and Delete
  Memo…. There is no Edit menu until the organizer has a clipboard: its
  items (Undo, Cut, Copy, Paste) opened "Not implemented" until
  2026-12-01.
- **Delete Memo…** opens an alert, not a menu: a question mark, "Delete this
  memo? It cannot be undone.", Delete as the main button and Cancel beside
  it. Delete removes the memo's record and goes back to the list.
- **Leaving a memo** another way (Home, New Memo) saves it first, and
  throws it away if empty.
- **Memos reopens where it was left:** in the memo, on its page or at the
  cursor's place, or on the list's page
  ([launcher.md](launcher.md#where-each-app-was-left)). A memo gone since
  opens the list. Options > Preferences… does not leave it: its
  dialog opens over the memo.
- **Options** holds Preferences… and About. Preferences… opens Memos' own
  dialog (below); the device's Preferences open from the launcher's
  Options menu, as on Palm OS.
- **Details…** opens Memo Details: the memo's Category, and OK, Cancel
  and Delete… ([Categories](#categories)). Delete Memo… stays in the
  Record menu too.
- **When a save fails** (the store is full or did not mount), the memo stays
  in memory, so nothing typed is lost before a restart, and an alert says
  "Not saved" (over the list after Done, over the memo after the Keyboard
  control, and over wherever it went after Home, New Memo or any other way
  out). The other apps' alerts say the same of a task, an event, a note
  and a card app's record.

## Categories

Memos files each memo under a category, as Palm's Memo Pad did (design
page "Categories", rows 1a to 3 and 5; decided by the owner on 2026-12-01).
Tasks has the same, with its own categories ([tasks.md](tasks.md#categories)).
How they are kept, in flash and on the card, is in
[storage.md](storage.md#categories).

| The picker | One category | Edit Categories | Naming one | Memo Details |
|---|---|---|---|---|
| ![](screens/categories-picker.png) | ![](screens/categories-filtered.png) | ![](screens/categories-edit.png) | ![](screens/categories-name.png) | ![](screens/categories-memo-details.png) |

- **The categories.** All and Unfiled are built in: neither is renamed or
  deleted. Besides them, up to 15 of the person's own, each a name of up
  to 15 characters. Memos starts with Personal and Work, made once as
  ordinary categories: they can be renamed or deleted like any other and
  do not come back. Memos made before categories are Unfiled.
- **The title picker,** on the list: All, the person's categories A to Z,
  Unfiled, then Edit Categories… under a rule. Choosing one shows only its
  memos, numbered from 1, from the list's first page. With no
  memos, the list says "No memos in Work" in the middle (Palm's said
  nothing, and neither did this until 2026-12-10), and "No memos" when there
  are none in any.
- **New** (or typing on the list with the keyboard open) makes the memo in
  the category showing; under All, in Unfiled.
- **Inside a memo,** the picker shows the memo's own category, and its
  list (no All) moves the memo at once. Back in the list, the picker shows
  what the list showed, so a memo moved out of it is no longer listed. A
  memo is numbered among the list's memos, or, once moved out of them,
  among its new category's.
- **Memo Details** (Details… in a memo): Category, a picker with the same
  choices, and OK, Cancel and Delete…. OK moves the memo; Cancel drops the
  change; Delete… asks, as Delete Memo… does, and Cancel there comes back
  to Details. Palm's Private box is left out: nothing on this device hides
  records.
- **Edit Categories…,** at the foot of every category picker: the
  person's categories, A to Z, one line each, the one chosen in black;
  OK, New, Rename and Delete…, each button as wide as its label needs
  across the same 408 px (80, 88, 120 and 120 px), so "Rename" and
  "Delete…" have room; in four equal 102 px buttons they nearly filled
  theirs. Each change is made as it is done; OK
  closes it, and there is no Cancel. From Details' picker it comes back to
  Details. Up and Down page its list when it holds more than it shows
  (seven lines upright, six turned).
- **New and Rename** open a small dialog, New Category or Rename Category:
  a field with the name (empty for New, which starts with a capital), OK
  and Cancel, the keyboard open below it (beside it turned) and closed
  again with the dialog. Return is OK. OK with an empty name, or only
  spaces, does nothing. A name holds at most 15 characters; keys past that
  do nothing.
- **A name that is taken:** New with a name another category has
  (ignoring case), or All or Unfiled, says so ("Work exists. Choose
  another name.") and goes back to the name. **Rename onto a name that
  exists** asks: "Personal exists. Move Travel's 2 memos into Personal?"
  Merge moves them and removes Travel; Cancel changes nothing.
- **Delete…** asks with the count: "Delete Work? Its 3 memos move to
  Unfiled." ("It holds no memos." for none). Delete moves them to Unfiled
  and removes the category.
- **New at 15** says why: "15 categories is the most. Delete one to make
  room." New is not greyed.
- **Whatever showed the category follows it:** a list showing a category
  deleted shows Unfiled, where its memos went; one merged, the category it
  merged into. A memo open, or Details' choice, follows the same way.
- **Where Memos was left** includes the category the list showed
  ([launcher.md](launcher.md#where-each-app-was-left)): reopened, after a
  sleep or a restart, it shows it again; one deleted since shows All.
- **The launcher's picker** still shows only All. Launcher categories are
  a later build.

## Preferences

Options > Preferences…, in the list or a memo, opens **Memos
Preferences**, a dialog as Palm OS apps had their own: a title, a
picker row for each preference, and OK and Cancel. A choice changes the
dialog's copy only; OK applies it and Cancel drops it, and so do Home and
sleep. Until 2026-11-30 the item opened the device's Preferences app.

![](screens/memos-prefs.png)

- **Font:** the font of everything in Memos: **System** (the default),
  which follows the default font set in Preferences > Text, or one of the
  collection, Classic, Thin, Compact or Block
  ([fonts.md](fonts.md#each-apps-font)). The popup draws System in the
  default font and each font in itself. The list's titles are in the
  font, its numbers in the font's bold, the title row in the font's bold,
  and New, Done, Details…, the menus, popups and dialogs in the font and
  laid out for its line; the floating bar and the keyboard stay in the
  default font. System was named Default until 2026-12-04, and until
  then the buttons and dialogs stayed in the default font. Until
  2026-12-01 Font was Small, Medium or Large, three sizes of Inter, and
  for part of that day Palm's four styles, Standard, Bold, Large and
  Large Bold; a choice stored as either loads as System.

  | Font | Line pitch | Lines a page: upright, with the keyboard, turned | List rows: pitch, a page upright, with the keyboard |
  |---|---|---|---|
  | Classic, Thin, Block | 52 px | 11, 6, 6 | 62 px, 9, 5 |
  | Compact | 35 px | 17, 10, 10 | 44 px, 13, 8 |

  Each font lays the list and the memo out for its line
  ([layout.md](layout.md)); until 2026-12-04 every font kept Classic's.
  The pitches keep a keypress a line refresh: every line's band
  (`cursorLineBand()`) is on a multiple of 8 and holds the text, the
  cursor and the dotted rule, 56 px tall at Classic's line and 40 at
  Compact's. The host tests check, in each font,
  upright and turned, that every line draw equals a whole draw.
- **Sort by:** the list's order. **Created**, the default, is the order
  the memos were made, as before. **Title** is by the first line, A to Z,
  ignoring case; memos with the same title keep the order they were made
  in. **Last edited** puts the memo saved last first, by the store's own
  count of changes, not by the clock, so a clock that is wrong reorders
  nothing; an Import or a Restore counts as an edit. A new memo is
  numbered where it will land: last, or first under Last edited. Palm's
  Manual order (dragging memos into place) is not built.
- **A change of font** with a memo open lays it out again: reading, its
  first line stays on screen; typing, so does the cursor's line. The list
  keeps its first memo on screen; a new order starts it at the top.
- **With the keyboard open** the dialog sits above the keys; turned, it is
  centered in the area, beside the strip when that is open. A picker's
  list stays above the keyboard too.
- **Where they are kept:** under their own key in the device's NVS,
  `ap-memos`, beside the settings, and in every snapshot's settings.txt as
  `memos-font` and `memos-sort-by`, which Restore's "Restore settings too"
  brings back ([storage.md](storage.md#snapshots)). The mechanism is in
  `src/ui/app_prefs.h`: any app can declare its own the same way.

Left out from Palm's Memo Pad: Manual sort, and its Font dialog's styles:
the font is a choice of the collection, not a style. Memo
Pad's other Options (Phone Lookup, Beam, Security) have nothing to work
with here yet.

## Refresh and taps

| Event | Refresh |
|---|---|
| Opening or closing the keyboard, opening a memo, Done to the list | One fast refresh |
| A keypress that changes only the cursor's line | A line refresh (below) |
| Shift, a layout key, return, a wrap, a scroll, the cursor to another line | One fast refresh |
| A page in a memo | One fast refresh |

**A line refresh** is `Refresh::CursorLine`. The App asks for it only when,
since the last draw, nothing changed but the cursor's row: not the keys,
not the scroll bar. (A memo shows no time since the device bar went, so a
new minute changes nothing on it.) `main.cpp` sends it
through one function, `showCursorLine()`, and one build flag picks what
that is:

- `X4_UI_LINE_REFRESH_WINDOW=0` (default): a fast refresh of the whole
  screen, known to work.
- `X4_UI_LINE_REFRESH_WINDOW=1`: FreeInk's `displayWindow()` on the line's
  band, 480 x 56 px, its top and bottom on
  multiples of 8 (portrait y is the panel's native x). The refresh probe found it saves only about 40 ms
  on this panel, so it stays off.

**Drawing a keypress.** Whatever the refresh, a keypress on the cursor's
line redraws only that line's band. The firmware keeps the last screen in
its tone buffer and in the panel's framebuffer; `App::draw()` draws the
whole screen clipped to the band, so every pixel in the band ends as a
whole draw would leave it and every other pixel keeps its tone, and
`presentMono()` converts only the band's bytes. The host tests check, after
every keypress they make, that this equals a whole draw byte for byte.
Anything else that changed since the last draw draws the whole screen.

**Taps during a refresh.** Every tap and key press goes into a queue.
Whether taps reach the queue while the panel refreshes depends on a build
flag:

- `X4_UI_ASYNC_REFRESH=1` (default since the device's first typing
  session): the firmware starts each refresh with FreeInk's
  `displayBufferAsync()` and keeps reading touch while the panel refreshes.
  Taps that arrive then are applied and drawn into the framebuffer at once
  ("drawing ahead", `ui: drawn ahead inputs=1 refresh=line`), and the next
  refresh, as soon as the panel is free, shows everything drawn since the
  last (`ui: batch inputs=3 refresh=line`). In the simulator "hello world"
  typed at one tap every 150 ms keeps all 11 characters, in 4 refreshes.
  The boot line says `ui: refresh async=1 driver_async=1`; 0 for
  `driver_async` means FreeInk falls back to blocking on this panel.
  FreeInk keeps one extra 48 KB frame buffer for it in this single-buffer
  build, allocated on first use. Gray4 always blocks.
- `X4_UI_ASYNC_REFRESH=0`: refreshes block. A tap that starts during a
  refresh is merged with another contact or lost. In the simulator the same
  typing keeps 3 of 11 characters.

**Why drawing ahead is safe.** `displayBufferAsync()` streams the
framebuffer to the panel's RAM and copies it into FreeInk's own 48 KB
shadow before it returns; when the refresh ends, the panel's
previous-frame plane is synced from that shadow, not from the framebuffer
(`FreeInkDisplay.cpp`, `displayAsyncImpl`, lines 742 to 806 at the vendored
commit, and the UC8279 X4 driver's `displayStart` and `displayFinish`).
So the framebuffer may be redrawn while the panel is busy, as FreeInk's
header says. The paths that do not keep the shadow (an inverted panel, a
driver without async, the X3 panel, a failed allocation) refresh blocking
instead, so the panel is never busy there when the firmware draws. What is
not safe, and not done: starting another refresh before the last ends.
Every refresh first waits for the last (`waitRefreshComplete()`).

`displayWindow()` has no async form, so with both flags on, a windowed
line refresh blocks touch for its duration again.

**What the log says.** Each refresh logs one line, for example
`ui: shown screen=memo:1/9 page=1/1 overlay=none kb=letters refresh=line
n=6 draw_ms=9 call_ms=30 drawn=line ahead_ms=0 sync_ms=25`:

| Field | What it is |
|---|---|
| `draw_ms` | drawing and presenting into the framebuffer while the panel was free: the part of the delay this firmware controls |
| `ahead_ms` | the same, done while the panel was still busy with the last refresh |
| `sync_ms` | finishing the last refresh: FreeInk's upload of the previous frame to the panel |
| `call_ms` | the refresh call: in the async mode it returns once the waveform starts |
| `drawn` | `line` when every draw since the last refresh was the cursor's line band, else `screen` |

Before this split, `draw_ms` held the whole draw plus `sync_ms`, and
`call_ms` held the presentation into the framebuffer.

## Storage

**Where.** The `data` partition of the organizer's layout
(`partitions.csv`): littlefs, 0x410000, 0xBD4000 bytes (11.83 MiB),
mounted at `/data` by its label. Memos are the record store's `memos`
collection, the one file `/store/memos.db`, and every memo is also a text
file on the card, `/pxos/memos/<id>.txt`. The store's format,
the card copy and its rules are in [storage.md](storage.md). Until
2026-11-29 memos were in the OEM layout's 80 KB `littlefs` partition at
0xFD0000; the move to the new layout erases that, and memos start again
from the placeholders.

**Mounting, and the one rule.** The firmware never formats a partition
that has held data (`src/storage/data_mount.h`). At boot:

1. It mounts the partition as it is. A filesystem that mounts is used.
2. If that fails, it reads the whole partition. Only if every byte is
   0xFF, erased flash as the flashing procedure leaves it, does it format
   it, mount it, and log that it did.
3. Otherwise it writes nothing to it, logs why, and shows an alert,
   "Storage can't be read. Nothing was erased." Memos then live in memory
   only: the placeholders, and anything typed, which an alert says is "Not
   saved" and which is gone at the next restart. Preferences > Storage
   shows "Internal: Can't be read". Whatever is in the partition stays
   for a person to look at with the flash tools.

   ![](screens/storage-unreadable-alert.png)

A partition that has held a filesystem is never all 0xFF again (its
superblock is at the start), so a damaged one is never formatted by the
firmware. The boot log says which case it was. A first boot after the
move:

```
ui: storage blank_check blank=1 read_ok=1 scanned=12402688 size=12402688 first_data=0x0 ms=...
ui: storage formatted reason=blank
ui: storage mount=ok formatted=1 store_dir=1 total=12402688 used=8192 reason=formatted_blank partition=data offset=0x410000 size=0xbd4000
ui: store load app=memos records=0 deleted=0 damaged=0 torn=0 pending=0 bytes=0 ms=... reason=new
ui: store save app=memos mode=rewrite why=new records=9 bytes=1536 ms=... ok=1
ui: memos loaded=0 damaged=0 seeded=1 store=ok count=9
```

Every later boot is `formatted=0 ... reason=none`, with no `blank_check`
line. A partition left alone logs `ui: storage not_formatted reason=...`:
`not_blank` (with `first_data=`, the offset of the first byte that is not
0xFF), `read_failed`, `no_partition` (the table has no `data` partition,
as on a device still on the OEM layout) or `format_failed`.

The scan reads 4 KB at a time and stops at the first byte that is not
0xFF, so only a blank partition is read through: 11.83 MiB, once, at the
first boot. Its time is the `ms=` field; it has not been measured on the
device.

**A memo is a record.** Its body is the memo's text (UTF-8; the keyboard
types ASCII), its title is the first line, and its one field of its own is
its category's number, `category-number: 3`, absent for Unfiled (record
version 1; on the card it is `category: Work`,
[storage.md](storage.md#categories)). A save keeps any other field a file
brought in by Import; until this build a save dropped them. Its id is 8 random hex digits; memos moved in from
the old files keep their old numbers ("00000001"). Memos are listed in the
order Sort by sets: by default, the order they were made. A save on Done, on leaving a memo, on a delete and
before sleep appends the memo to the file; nothing is written while typing.
The log names memos by id: `ui: memo saved id=3f9a0c12 index=10 ...`.

**The first run** is the one with no store file and no old memo files. It
writes the nine placeholder memos as ordinary memos. They can be edited or
deleted like any other, and once deleted they do not come back (design
axiom 1).

**Capacity.** The partition holds 11.83 MiB; a memo is limited to 4,000
bytes. Every memo is held in memory too, as before. Boot reads one file,
so boot time grows with the memos' total size, not with how many files
there are.

### The old format

Until this build each memo was the file `/memos/memo-<id as 8 hex
digits>`:

| Bytes | Field |
|---|---|
| 4 | `X4MO` |
| 1 | format version, 1 |
| 4 | the memo's id, little-endian, from 1 |
| 4 | the text's length in bytes |
| n | the text, UTF-8 |
| 4 | CRC-32 (IEEE) of everything before it |

and `/memos/memos` held `X4MB`, format version 1, the next id to give
(u32) and a CRC-32. The first boot of this build moves every memo that
decodes into the store, reads it back, and only then removes the old files
([storage.md](storage.md#moving-the-old-memos-in)). Nothing writes this
format any more.

## Where it departs from the design

- **Fonts.** The design drew Inter; every text is now one of the Palm-like
  pixel fonts (docs/fonts.md): Memos' Font for memo text, the default
  font for the keys, and a drawn mark for the alert's question mark
  (`chrome::alertMark`; Large Bold until 2026-12-03).
- **The keys' look.** The design draws each key as its own framed,
  rounded key. The owner found that busy, so the keys are one grid with
  single gray dividers, dotted in Mono (2026-11-29).
- **Shift.** The design turns the key gray for one capital and black for
  caps lock. There is no caps lock now, so one capital turns the key black
  in both modes, which Mono can draw without a gray.
- **Icons for shift, delete, space and return,** where the design writes
  words (owner's direction, 2026-11-29).
- **Capitals on the keys** by default, whatever shift is doing. The design
  draws lower case. Preferences > Keyboard and Buttons brings lower case back.
- **Symbols** are not drawn in the design ("symbols the same way"). The
  layout puts `[ ] { } # % ^ * + =` in the top row and `_ \ | ~ < > "`, a
  backtick and `@` in the second, and shares the numbers layout's third
  row.
- **New and Rename in Edit Categories** open a name dialog, where the
  design typed the name in the list's line itself (the owner's choice of a
  Rename button, "edit inline invites odd states like empty string"; the
  dialog is the coordinator's reading of it).
- **A merge's Cancel** goes back to Edit Categories with nothing changed,
  where the design put the old name back in the line being edited.
- **Edit Categories' list** shows seven lines upright and six turned, with
  arrows and Up and Down when it holds more; the design drew five.
- **A list showing a category deleted** shows Unfiled, where its memos
  went; the design does not say.
- **Up and Down while typing** scroll 5 lines. The design does not say.
- **The keyboard on the list or in other apps** opens the keyboard and
  lays the screen out above it (owner's direction, 2026-11-29). Before, it
  opened a box saying there was nothing to type in.
- **Alphabetical** is not in the design. It keeps the QWERTY grid's shape.
- **The dotted rules** are 2 px dashes every 6 px, as drawn. In Mono they
  are black and 1 px tall, since the design's `#999` would vanish.

## Limits

- Memos, the keyboard and storage ran on the device for the first time on
  2026-11-29, with the async flag on; the grid keyboard, the line-only
  draw and drawing ahead have not run there yet. Hardware is the authority
  on how the keyboard reads and how fast it feels.
- Text is ASCII. There is no selection, cut, copy, paste or undo.
- Nothing is saved while typing until the keyboard closes or the memo is
  left. Power lost while typing loses what was typed since.
- A memo deleted while the store refuses writes is gone from the screen but
  comes back after a restart.
- The stroke input is not built. Launcher categories are a later build.

## What to try on the device

- Categories: the boot logs `ui: categories load app=memos count=2 next=3
  seeded=1 usable=1` once, and `seeded=0` from then on. Memos' picker,
  Work, New (`ui: memo saved ...`, the memo under Work), All. Edit
  Categories…: New with the keyboard, a name, OK (`ui: category new
  app=memos ...`); Rename (`ui: category renamed ...`, and with a card in,
  `ui: card copy app=memos id=... rev=<the same> written=1` for each of its
  memos); Rename onto Personal and Merge (`ui: category moved app=memos
  from=... to=...`); Delete…. Whether the name dialog over the keys reads
  well, and whether the picker's list is quick to use. Home, then Memos:
  the category is still showing (`ui: app state written app=memos
  key=as-memos bytes=30 ok=1`).
- Memos > Options > Preferences…: the dialog, upright, turned and with the
  keyboard open. Font in each of the collection's fonts and Default: whether each reads well on
  the glass, and whether a
  keypress is still one line's refresh (`ui: shown ... refresh=line
  drawn=line` in the log). Sort by each order. OK logs `ui: app prefs
  app=memos font=... sort-by=... why=ok` and `ui: app prefs saved
  app=memos key=ap-memos bytes=12 ok=1`; after a restart the boot logs
  `ui: app prefs load app=memos key=ap-memos bytes=12 result=loaded` and
  the list keeps its size and order.
- Timer's Options menu holds About only.

- Boot: the `ui: storage`, `ui: store load`, `ui: memos migrate` and `ui:
  memos` lines. Say whether the partition was formatted, the `blank_check`
  line's `ms=` at the first boot, and whether every memo the device had is
  there after the move ([storage.md](storage.md#what-to-try-on-the-device)).
- Open a memo, tap the text, type a word: each letter is a full-screen fast
  refresh, but only its line is drawn. The `ui: shown` lines' `draw_ms`
  for `drawn=line` refreshes, and `ahead_ms` while typing fast, are the
  numbers to compare with the first session's 300 ms. Shift, numbers,
  symbols, delete, return.
- The grid keyboard: whether the dotted dividers read as gray lines in Mono,
  whether A and L look like the other keys with their end dividers, and
  whether a tap just past A or L types it.
- The icons on shift, delete, space and return: whether each reads at a
  glance, and whether the white arrow on the black shift key reads.
- Shift: one capital, then off; tapped twice, off with no capital.
- Preferences > Keyboard and Buttons, Show lowercase letters: Off shows capitals on the
  keys, On shows lower case and capitals with shift. It stays after a
  restart.
- Preferences > Keyboard and Buttons, Layout, Alphabetical: A to J, K to S, T to Z on
  the same grid; whether it is quicker to find letters on than QWERTY.
- The Keyboard slot on the launcher, the list and Preferences: the screen
  shrinks above the keys. On the launcher a letter jumps to the page of the
  first app with that letter; on the list, a letter starts a memo; in
  Preferences, keys do nothing, the index's six names stay where they
  were, and Down scrolls the Side Buttons page.
- Done with the keyboard up: the list, on the memo's page. The Keyboard
  slot instead closes the keyboard and stays in the memo.
- Done, then reset the device: the edit is still there.
- New, Done with nothing typed: no memo is added. New, type, Done: it is
  the last row.
- Record > Delete Memo…: Cancel, then Delete.
- A long memo (the third placeholder): Down and Up, the bottom and side
  buttons, the scroll arrows.
- Typing fast: how many letters arrive. Compare with the refresh probe's
  lost-tap counts.
- Preferences > Keyboard and Buttons > Side Buttons: put an action on two controls; try to take Home
  off the bottom button (the alert), then put Home on a slot first.
