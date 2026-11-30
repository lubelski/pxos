# Memos and storage

Memos is the organizer's first real app: memos you can read, type, add and
delete, kept in the device's flash and still there after a restart. The
design is page "Keyboard and Memos" of the Figma file
[X4 Pro organizer](https://www.figma.com/design/52wsaxxVcZibSB6XjRVV3g):
row 1b for the docked keyboard, rows 3 and 4 for Memos. Stroke input (row
2) and the popup keyboard (row 1) are not built.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The screens | `src/ui/app.cpp` | The list, a memo to read, the editor, the Delete alert, and what each tap does. |
| Keyboard | `src/ui/keyboard.h` | The layouts (letters in QWERTY or A to Z, numbers, symbols), where each key is, which key a tap hits, shift, and drawing; and the turned strip's. |
| Text | `src/ui/text.h` | Wrapping a memo into lines, and between a tap's position and a byte offset. |
| Memos | `src/ui/memos.h` | `MemoBook`: memos as records in the record store's `memos` collection, the list's order (Sort by), the placeholder memos, and moving the old memo files in. Memos' preferences (`kMemosPrefs`). |
| App preferences | `src/ui/app_prefs.h` | Each app's own preferences, Palm-style: the stored form, the snapshot lines, and (in `app.cpp`) the dialog built from them. |
| The record store | `src/store/` | One file per app in flash, and a plain-text copy of every record on the card ([storage.md](storage.md)). |
| Old memo files | `src/ui/records.h`, `src/main.cpp` (`LegacyMemoFiles`) | The old format's folder, read once to move memos into the store. |
| Flash | `src/main.cpp`, `src/storage/data_mount.h` | Mounting the data partition under the never-format rule, the store's files, the input queue, and how a line refresh reaches the panel. |

Everything under `src/ui/` is plain C++ and runs in the host tests and the
simulator unchanged.

## What it does

- **The list.** Each memo's first line is its title, cut with an ellipsis
  to fit, numbered, 9 to a page at the Medium font (see
  [Preferences](#preferences)), in the order Sort by sets. New is under the rows. The title picker
  shows only "All": there are no categories yet. With the keyboard open
  (the Keyboard control opens it on any screen, see
  [launcher.md](launcher.md#the-keyboard-on-every-screen)), the list shows
  5 rows a page with New where a memo's Done is, and **typing starts a new
  memo** with what was typed, as Palm's Memo Pad did.
- **Reading.** A memo fills the screen on dotted rules, 11 lines at the
  Medium font, with Done and Details… at the bottom. Up and Down (the device
  bar's, the side buttons', or the scroll bar's arrows) turn a page of a
  line less (10), so the last line of a page shows again at the top of the
  next.
- **Done** in the memo's button row saves the memo and goes back to the
  list, on the memo's page, whether the keyboard is up or not, as Palm's
  Memo Pad did. Saving writes only when the text changed.
- **Typing.** Tapping the text opens the keyboard with the cursor where the
  tap was. The text shrinks to six lines in a 480 x 400 viewport with Done
  and Details… at its bottom, and the keys dock below it, above the device
  bar. The view follows the cursor. Tapping the text again moves the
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
- **Alphabetical.** Preferences > Keyboard, Layout, Alphabetical, puts the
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
  and its own key shows whether it is on. Preferences > Keyboard, "Show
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
- **Icons on the keys.** Shift, delete, space and return draw icons, not
  words (owner's direction, 2026-11-29): an outline arrow up, a key shape
  pointing left with an x in it, an open box, and an arrow down then left.
  They are this project's own drawings (`src/ui/icons.cpp`), 3 px strokes
  placed on whole pixels so they stay crisp in Mono. The layout keys keep
  their text: 123, #+= and ABC. Shift on turns its key black with a white
  arrow, in both modes.
- **Closing the keyboard without leaving the memo** is the Keyboard
  control in the device bar. It saves the memo and gives it the full height
  again, with the cursor's line in view.
- **The keyboard outside a memo.** Leaving a memo by Home, a menu item or
  New Memo leaves the keyboard open on the next screen; Done and Delete
  Memo close it. A memo opened from the list while it is open opens to be
  typed in, the cursor at the end.
- **New** opens an empty memo with the keyboard up, numbered after the last
  ("Memo 10 of 10"). It is stored on Done once it has text.
- **An empty memo is thrown away on Done,** whether new or emptied with del.
- **Record menu.** On the list, New Memo. In a memo, New Memo and Delete
  Memo…. Edit's items still open "Not implemented".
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
- **Details…** opens "Not implemented". The design puts the category and
  Delete there; categories are dropped for now and Delete is in the menu.
- **When a save fails** (the store is full or did not mount), the memo stays
  in memory, so nothing typed is lost before a restart, and an alert says
  "Not saved" (over the list after Done, over the memo after the Keyboard
  control).

## Preferences

Options > Preferences…, in the list or a memo, opens **Memos
Preferences**, a dialog as Palm OS apps had their own: a title band, a
picker row for each preference, and OK and Cancel. A choice changes the
dialog's copy only; OK applies it and Cancel drops it, and so do Home and
sleep. Until 2026-11-30 the item opened the device's Preferences app.

![](screens/memos-prefs.png)

- **Font:** the memo text's size, Small, Medium (the default, and the
  only size before this) or Large, and the list's with it. Each line is
  twice the font's size apart:

  | Font | Text | Line pitch | Lines a page: upright, with the keyboard, turned | Characters a line: upright, turned, beside the strip | List rows: pitch, a page upright, with the keyboard or turned |
  |---|---|---|---|---|---|
  | Small | Inter Regular 20 | 40 px | 14, 8, 8 | 45, 70, 41 | 48 px, 12, 7 |
  | Medium | Inter Regular 26 | 52 px | 11, 6, 6 | 33, 55, 33 | 62 px, 9, 5 |
  | Large | Inter Regular 32 | 64 px | 9, 5, 5 | 27, 41, 25 | 72 px, 8, 4 |

  Characters a line are an average over English prose wrapped at the
  text's width (436 px upright, 676 turned, 424 beside the strip); a line
  of capitals or `m`s holds fewer. The list's titles are Inter Medium and
  its numbers Inter Bold at the same size (20, 26 or 32).
  The sizes were picked so a keypress stays a line refresh: Small's and
  Large's pitches are multiples of 8, so every line's band
  (`cursorLineBand()`) starts 8 px above its line on a multiple of 8, and
  is 40 px tall at Small and 56 at Large, holding the text, the cursor and
  the dotted rule. Medium keeps its 52 px pitch and 56 px band unchanged.
  The host tests check, at each size, upright and turned, that every line
  draw equals a whole draw.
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

Left out from Palm's Memo Pad: Manual sort, and its Font dialog's three
typefaces (the remaster has one typeface, Inter, at three sizes). Memo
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
not the scroll bar, not the time in the device bar. `main.cpp` sends it
through one function, `showCursorLine()`, and one build flag picks what
that is:

- `X4_UI_LINE_REFRESH_WINDOW=0` (default): a fast refresh of the whole
  screen, known to work.
- `X4_UI_LINE_REFRESH_WINDOW=1`: FreeInk's `displayWindow()` on the line's
  band, 480 x 56 px (40 at the Small font), its top and bottom on
  multiples of 8 (portrait y is the panel's native x). The refresh probe found it saves only about 40 ms
  on this panel, so it stays off.

**Drawing a keypress.** Whatever the refresh, a keypress on the cursor's
line redraws only that line's band. The firmware keeps the last screen in
its tone buffer and in the panel's framebuffer; `App::draw()` draws the
whole screen clipped to the band, so every pixel in the band ends as a
whole draw would leave it and every other pixel keeps its tone, and
`presentMono()` converts only the band's bytes. The host tests check, after
every keypress they make, that this equals a whole draw byte for byte. A
new minute in the device bar since the last draw, or anything else that
changed, draws the whole screen.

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
file on the card, `/x4-pro-organizer/memos/<id>.txt`. The store's format,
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
types ASCII), its title is the first line, and it has no fields of its own
yet (record version 1). Its id is 8 random hex digits; memos moved in from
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

- **Fonts.** Inter Regular 26 for memo text, Medium 24 for keys, SemiBold
  18 for the word keys and Bold 38 for the alert's question mark are new
  fonts, as the design uses them.
- **The keys' look.** The design draws each key as its own framed,
  rounded key. The owner found that busy, so the keys are one grid with
  single gray dividers, dotted in Mono (2026-11-29).
- **Shift.** The design turns the key gray for one capital and black for
  caps lock. There is no caps lock now, so one capital turns the key black
  in both modes, which Mono can draw without a gray.
- **Icons for shift, delete, space and return,** where the design writes
  words (owner's direction, 2026-11-29).
- **Capitals on the keys** by default, whatever shift is doing. The design
  draws lower case. Preferences > Keyboard brings lower case back.
- **Symbols** are not drawn in the design ("symbols the same way"). The
  layout puts `[ ] { } # % ^ * + =` in the top row and `_ \ | ~ < > "`, a
  backtick and `@` in the second, and shares the numbers layout's third
  row.
- **Details…** opens "Not implemented" (no categories yet).
- **The title picker** shows "All" where the design shows "Personal" or
  "Unfiled".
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
- Categories, Details and the stroke input are not built.

## What to try on the device

- Memos > Options > Preferences…: the dialog, upright, turned and with the
  keyboard open. Font Small and Large: whether each reads well on the
  glass, whether Small is too small and Large too large, and whether a
  keypress is still one line's refresh (`ui: shown ... refresh=line
  drawn=line` in the log). Sort by each order. OK logs `ui: app prefs
  app=memos font=... sort-by=... why=ok` and `ui: app prefs saved
  app=memos key=ap-memos bytes=12 ok=1`; after a restart the boot logs
  `ui: app prefs load app=memos key=ap-memos bytes=12 result=loaded` and
  the list keeps its size and order.
- A placeholder app's Options menu holds About only.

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
- Preferences > Keyboard, Show lowercase letters: Off shows capitals on the
  keys, On shows lower case and capitals with shift. It stays after a
  restart.
- Preferences > Keyboard, Layout, Alphabetical: A to J, K to S, T to Z on
  the same grid; whether it is quicker to find letters on than QWERTY.
- The Keyboard slot on the launcher, the list and Preferences: the screen
  shrinks above the keys. On the launcher a letter jumps to the page of the
  first app with that letter; on the list, a letter starts a memo; in
  Preferences, keys do nothing, the index's six names stay where they
  were, and Down scrolls the Buttons panel.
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
- Preferences > Buttons: put an action on two controls; try to take Home
  off the bottom button (the alert), then put Home on a slot first.
