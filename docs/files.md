# Files

Files shows what is on the microSD card: its folders and files, their sizes
and dates, and the card's free space. It only looks. It opens no file,
changes nothing, and has no way to.

The host tests write its screens as `ui-mono-files-*.png` and
`ui-gray4-files-*.png` (`./scripts/host_test.sh dist/screens`).

## The screen

- **The path,** under the title: `/` at the card's root, `/pxos/books` in a
  folder. One too long for the line loses its beginning, whole folders at a
  time: `…/Holidays/Summer at the lake`.
- **The list:** folders, then files, each A to Z ignoring case, with a file's
  size at the right. A name too long for its row loses its middle, so that
  its ending shows. In a folder, `..` is first.
- **The foot:** `1.5 GB free of 29.7 GB`, in the middle. Where the card's check did not get
  to count the space it is left out, and its room stays.

The path, the two rules and the foot are in the same place in every folder,
so opening one moves only the list.

| What | What it does |
|---|---|
| A tap on a folder | Opens it. `..` goes up one, to the page that has the folder you were in. |
| A tap on a file | **Details:** its name, whole, on as many lines as it takes, its folder, its size, and when it last changed, if the card says. Done closes it. |
| Up and Down, the side buttons, a flick, the scroll bar, a drag near it ([scrolling.md](scrolling.md)) | Turn the list's pages. |
| The 5-way navigator | Moves a focus over the rows, as in Memos. Go does what a tap does. |
| Esc | Lets go of the focus, as everywhere. It is not the way up. |
| Options > Show Hidden Files | Shows names that begin with a dot, and files and folders the card marks hidden or system's. It then reads Hide Hidden Files. They are hidden again after a restart. |

Files opens in the folder it was left in. After a restart or a deep sleep it
opens at the root: where it was is the owner's, and is kept in memory only
([below](#what-is-kept-to-the-screen)).

### With nothing to show

A message in the middle of the list's room: what is missing in Bold and then,
where there is something to do, what. `chrome::emptyState()` draws it, for
any app.

| | |
|---|---|
| **Empty folder** | |
| **Folder not found** | It was there when its name was read. |
| **Can't read this folder** | The card reads and this folder on it does not. |
| **No card** | Put a microSD card in. |
| **Card ejected** | To use it again, tap Use card in Preferences > Storage. |
| **Can't read this card** | It is exFAT. PxOS reads FAT32. (Or NTFS; or GPT, where PxOS reads MBR; or, with no file system it knows, PxOS reads FAT32 cards; or it did not read: Take it out and put it back in.) |
| **Can't use this card** | Its old folder did not move ([sd-card.md](sd-card.md#the-cards-folder-and-the-rename-to-pxos)). Take it out and put it back in. |
| **Can't read the card slot** | Restart in Preferences > Storage. |
| **Checking the card…** | Just after a wake. |

The slot cannot tell that a card went in, so while Files shows one of these
it has the card checked every five seconds, in the background. A card that
is ejected is let alone. A card that has gone is found out by the next folder
opened. When it is back, Files is at its root.

## It cannot change the card

Everything else in PxOS reaches the card by `storage::CardDriver`
(`src/storage/card.h`), which refuses every path outside `/pxos`
([sd-card.md](sd-card.md)). That refusal is as it was. Files has another way
in, `storage::CardFolders` (`src/storage/card_folders.h`), with one call:
list a folder (which the Reader lists its books with, having their sizes at
once). There is no call on it that opens a file, reads one, or
writes, so code that has only that cannot. On the device it is three calls of
FatFs's, `f_opendir`, `f_readdir` and `f_closedir`.

`test/host/test_sdmmc_card.cpp` runs the device's own driver over a FatFs
that writes down what it is asked. Every call of `CardDriver`'s is tried on
paths outside the project's folder, and FatFs hears nothing; and listing any
folder makes those three calls and no other.

## What is kept to the screen

The names on a card are the owner's. They are drawn, and go nowhere else: not
to the serial log, nor developer mode's lines, nor an alert that is logged,
nor flash, NVS or the sleep record. The log has numbers:

```
ui: files list entries=9 folders=4 hidden=4 depth=2 more=0 ms=38 ok=1 why=open
ui: files card=no_card
ui: shown screen=files:depth2 page=1/1 overlay=none ...
```

`hidden` is how many were left out, `depth` how many folders down, and `more`
whether the folder holds more than was read. A picture of the screen
(`dev screenshot`) has what is on the screen, as of any app.

One thing is out of PxOS's hands. A crash saves every task's stack in flash,
in the chip's own core dump, which nothing reads but a computer on the cable.
A crash while a folder is being read or drawn could save a name that is on
the stack: FatFs keeps the one it is reading there. The driver keeps its own
off it.

`test_files_names_stay()` does all that Files does in folders of names found
nowhere else, and the simulator's `ui-files` cases look for such names in
the logs, the flash, NVS and everything PxOS wrote on the card.

## Folders that are too much

- **Two thousand** files and folders are held, and 256 KB of their names. The
  foot then says `First 2000 items shown`: they are the first on the card,
  which is the order they came in, put A to Z. That is 300 KB of PSRAM at
  most, 450 KB as it grows, of about 7 MB free. With no memory for that,
  it is as many as there was memory for.
- **One second** of reading, and then the same.
- **Two seconds** and a card that does not answer is given up on
  (`kFolderLimitMs`), and checked.
- **A path** of 1,024 bytes. A folder deeper than that is "not found".

A folder is read on the UI's task, under the lock the card copy's worker
holds for a file at a time ([storage.md](storage.md)), as the Reader reads a
book. The card copy's queue would keep it off that task, but it would wait
there behind a catch-up of every record, and the screen would need a state
to wait in. With the limits above there is nothing to wait for. A folder of a
hundred files is about 13 KB of the card, and one of two thousand 250 KB, at
the 1.5 MB/s the card reads: an estimate, not measured.

What that takes of the task's stack is FatFs's: a name in UTF-16, 512 bytes.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The app | `src/ui/app_files.cpp` | The screen, Details, and following the card. |
| A folder, and its words | `src/ui/files.h`, `files.cpp` | The list, sorted; the card under its lock; names and paths cut to fit; sizes and dates. |
| The way in | `src/storage/card_folders.h`, `sdmmc_card.cpp` | `CardFolders`, and the device's. |
| Its icon | `src/ui/icons.cpp` | A folder, gray inside. |
| Tests | `test/host/test_ui_files.h`, `test_sdmmc_card.cpp`; `sim/scenarios/ui-files.txt`, `ui-files-wake.txt` | `PXOS_UI_FILES=1 .pio/host/test_ui` runs the first alone. |

FAT keeps a file's time as the local time, so it is shown as it is. A file
dated 1 January 1980, FAT's first day, has none: it is what a device with no
clock writes.
