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
| Keyboard | `src/ui/keyboard.h` | The three layouts, where each key is, which key a tap hits, shift, and drawing. |
| Text | `src/ui/text.h` | Wrapping a memo into lines, and between a tap's position and a byte offset. |
| Memos | `src/ui/memos.h` | The record format, the placeholder memos, and `MemoBook`, which keeps them in memory and writes them through. |
| Records | `src/ui/records.h` | `RecordStore`: named records, as files on the device and in memory for the tests. |
| Flash | `src/main.cpp`, `src/storage/data_mount.h` | Mounting the data partition under the never-format rule, the store's files, the input queue, and how a line refresh reaches the panel. |

Everything under `src/ui/` is plain C++ and runs in the host tests and the
simulator unchanged.

## What it does

- **The list.** Each memo's first line is its title, cut with an ellipsis
  to fit, numbered, 9 to a page. New is under the rows. The title picker
  shows only "All": there are no categories yet.
- **Reading.** A memo fills the screen on dotted rules, 11 lines, with Done
  and Details… at the bottom. Up and Down (the device bar's, the side
  buttons', or the scroll bar's arrows) turn a page of 10 lines, so the last
  line of a page shows again at the top of the next.
- **Done** in the memo's button row saves the memo and goes back to the
  list, on the memo's page, whether the keyboard is up or not, as Palm's
  Memo Pad did. Saving writes only when the text changed.
- **Typing.** Tapping the text opens the keyboard with the cursor where the
  tap was. The text shrinks to six lines in a 480 x 400 viewport with Done
  and Details… at its bottom, and the keys dock below it, above the device
  bar. The view follows the cursor. Tapping the text again moves the
  cursor. Up and Down scroll 5 lines.
- **The keyboard.** Keys are 45 x 56 px, ten across, QWERTY. Letters,
  numbers (123) and symbols (#+= from numbers); ABC goes back. Shift gives
  one capital: the next letter is a capital and shift turns off. Tapped
  again before that letter, it turns off. There is no caps lock (owner's
  direction, 2026-11-29). Delete removes the character before the cursor;
  return starts a new line. It types printable ASCII. Keys draw no press
  feedback.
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
- **New** opens an empty memo with the keyboard up, numbered after the last
  ("Memo 10 of 10"). It is stored on Done once it has text.
- **An empty memo is thrown away on Done,** whether new or emptied with del.
- **Record menu.** On the list, New Memo. In a memo, New Memo and Delete
  Memo…. Edit's items still open "Not implemented".
- **Delete Memo…** opens an alert, not a menu: a question mark, "Delete this
  memo? It cannot be undone.", Delete as the main button and Cancel beside
  it. Delete removes the memo's record and goes back to the list.
- **Leaving a memo** another way (Home, Options > Preferences, New Memo)
  saves it first, and throws it away if empty.
- **Details…** opens "Not implemented". The design puts the category and
  Delete there; categories are dropped for now and Delete is in the menu.
- **When a save fails** (the store is full or did not mount), the memo stays
  in memory, so nothing typed is lost before a restart, and an alert says
  "Not saved" (over the list after Done, over the memo after the Keyboard
  control).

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
  band, 480 x 56 px, its top and bottom on multiples of 8 (portrait y is
  the panel's native x). The refresh probe found it saves only about 40 ms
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
mounted at `/data` by its label. Memos live in the folder `/memos`.
Nothing else in flash is written by Memos. Until 2026-11-29 they were in
the OEM layout's 80 KB `littlefs` partition at 0xFD0000; the move to the
new layout erases that, and memos start again from the placeholders.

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
   shows "Memo space: Can't be read". Whatever is in the partition stays
   for a person to look at with the flash tools.

   ![](screens/storage-unreadable-alert.png)

A partition that has held a filesystem is never all 0xFF again (its
superblock is at the start), so a damaged one is never formatted by the
firmware. The boot log says which case it was. A first boot after the
move:

```
ui: storage blank_check blank=1 read_ok=1 scanned=12402688 size=12402688 first_data=0x0 ms=...
ui: storage formatted reason=blank
ui: storage mount=ok formatted=1 memo_dir=1 total=12402688 used=8192 reason=formatted_blank partition=data offset=0x410000 size=0xbd4000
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

**One record per memo**, the pattern later apps can follow. Each memo is
the file `/memos/memo-<id as 8 hex digits>`:

| Bytes | Field |
|---|---|
| 4 | `X4MO` |
| 1 | format version, 1 |
| 4 | the memo's id, little-endian, from 1 |
| 4 | the text's length in bytes |
| n | the text, UTF-8 (the keyboard types ASCII); the first line is the title |
| 4 | CRC-32 (IEEE) of everything before it |

One more record, `/memos/memos`, holds `X4MB`, format version 1, the next id
to give (u32) and a CRC-32. Ids are never reused after a delete. Memos are
listed in id order, the order they were made.

**Writing.** A record is written to `<name>.new` and renamed over the old
file, so a failed write leaves the old record whole. littlefs commits a file
on close, so even a direct write would not be seen half done; the rename
also covers a write that fails for lack of space. If rename will not replace
an existing file, the old one is removed first.

**Reading.** A record that is short, fails its CRC, has another version,
or whose id does not match its name is skipped and counted
(`damaged=`); the others load. Files that are not memo records are left
alone.

**The first run** is the one with no `memos` record and no memo records.
It writes the nine placeholder memos as ordinary memos and the book record.
They can be edited or deleted like any other, and once deleted they do not
come back (design axiom 1).

**Capacity.** littlefs keeps small files inside its directory blocks
(inline, up to about 512 bytes here) and gives a larger file whole 4 KB
blocks. The data partition has 3,028 blocks, so thousands of memos fit; a
memo is limited to 4,000 bytes. This is from littlefs's design and the
build's settings (`CONFIG_LITTLEFS_CACHE_SIZE=512`), not measured. The
boot reads every memo's file, so boot time grows with the number of memos.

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
- **Keyboard on the list or in other apps** opens a box saying there is
  nothing to type in, not the keyboard.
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

- Boot: the `ui: storage` and `ui: memos` lines. Say whether the partition
  was formatted, and the `blank_check` line's `ms=` at the first boot.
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
