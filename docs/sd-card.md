# The microSD card

A first, careful look at the X4 Pro's microSD card: does the card power up,
mount, read and write? Records stay in the flash's littlefs partition; the
record store keeps a plain-text copy of every one on the card, in
`/pxos/<app>/` ([storage.md](storage.md)).

The card in the device holds the owner's own files. Two rules follow, and
the code is built so that it cannot break them by accident:

- **The card is never formatted.** The driver interface
  (`storage::CardDriver` in `src/storage/card.h`) has no call that could
  format, and the project calls no FatFs `f_mkfs`. A card that does not
  mount is reported and left as it is.
- **Nothing is written outside `/pxos/`.** The boot check only
  reads, except that it renames the folder older builds used,
  `/x4-pro-organizer/`, to `/pxos/` (see
  [below](#the-cards-folder-and-the-rename-to-pxos)). Test card writes one file inside that folder and deletes it. The
  card copy writes and removes only its own record files there, files that
  begin with its header ([storage.md](storage.md#on-the-card-one-text-file-per-record)).
  The store writes `store.txt` there once, and snapshots in `backups/`,
  and pruning removes only files of its own, by their first line
  ([storage.md](storage.md#snapshots)). Import writes our header into a
  file a person put there and renames it, and deletes nothing. The Reader
  never writes its books' folder, `books/`; it writes only its cache,
  `cache/` (the covers it makes from books, in `cache/covers/`), and
  removes only files there whose names it gave them
  ([reader.md](reader.md#covers)).
  Every path the code writes is built from one constant (`storage::kCardFolder`),
  and the device driver refuses any other path (`cardPath()` in
  `sdmmc_card.cpp`). The host tests and the simulator count any request
  outside the folder; the simulator exits 4 if there was one.
  Files ([files.md](files.md)) lists the rest of the card's folders by a way
  of its own that can do nothing else (`storage::CardFolders`), and
  `test/host/test_sdmmc_card.cpp` holds the device driver to both.

Writing a file updates the card's own FAT bookkeeping (the allocation
table, the free-cluster count in FSINFO, and the folder's entry in the root
folder), as any FAT driver does. That is inherent in writing a file, not a
change to the owner's files.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The checks | `src/storage/card.h`, `card.cpp` | Pure C++. The steps of a check and of Test card, telling file systems apart from their boot sectors, the log lines, the screen's number formats. |
| Device driver | `src/storage/sdmmc_card.cpp` | The SDMMC slot through ESP-IDF's sdmmc host and FatFs. Firmware only, but for `test_sdmmc_card`. |
| Any folder, listed | `src/storage/card_folders.h` | What Files has of the card, and what the Reader lists its books with. |
| Preferences > Storage | `src/ui/app.cpp` (`drawStorage`), `src/ui/storage.h` | The panel, and what it asks of the firmware. |
| Glue | `src/main.cpp` | Checks the card at boot, and gives the panel the card and the memo partition's use. |
| Model card | `test/host/fake_card.h`, `sim/sdmmc_card.cpp` | For the host tests and the simulator (`x4sim --sd-card`). |
| Tests | `test/host/test_storage.cpp`, `test_sdmmc_card.cpp`, `test_ui.cpp` (`test_prefs_storage`), `sim/scenarios/ui-storage.txt` | |

## Which SD stack, and why

The FreeInk SDK's `SDCardManager` is not vendored here. The firmware uses
the SD stack Arduino-ESP32 3.3 already ships, ESP-IDF's sdmmc host and
FatFs, one layer below Arduino's `SD_MMC` library, which wraps the same
two.

- **Why not `SD_MMC.begin()`:** it powers the slot once and does not
  retry, where the X4 Pro needs the stock firmware's power cycle before
  each attempt (below). It returns `false` alike for no card, a failed
  block read, an exFAT card and a card with no FAT, so the boot line could
  not say which. And it takes a `format_if_mount_failed` flag, which is one
  wrong argument away from formatting the owner's card.
- **Why not vendor `SDCardManager`:** it needs SdFat (`greiman/SdFat`), a
  library this project does not have, fetched from the PlatformIO
  registry, plus the SDK's 742-line manager and its build script, for a
  first look that needs a mount, a free-space query and one file. Its
  power sequence is the part that matters, and `sdmmc_card.cpp` follows it.
- **What this gives up:** exFAT. Arduino-ESP32's FatFs is built with
  `FF_FS_EXFAT 0` (`ffconf.h` in the framework's libs), so an exFAT card is
  found and reported (`reason=exfat_unsupported`) but not mounted. SdFat
  reads exFAT. Most cards larger than 32 GB come formatted exFAT, so if the
  owner's card is one, the next step is SdFat (vendoring `SDCardManager`),
  or the owner choosing to reformat it as FAT32 on a computer. Cards
  partitioned with GPT are not mounted either (`FF_LBA64 0`).

## The wiring, from the FreeInk SDK

From `third_party/freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h`
at the vendored commit `de19f15`:

- Lines 425-431: `FREEINK_SD_SDMMC` is on for the X4 Pro. "Silkscreen
  (4-bit) and X4 Pro (1-bit) are wired for SDMMC."
- Lines 560-590: the `SdPins` and `SdmmcPins` fields, including
  `powerActiveHigh` and `powerCycleOnMount` ("power-cycles powerEnable
  (off 80 ms, on 120 ms) before each attempt, as the X4 Pro's stock
  mountSD does").
- Lines 1934 and 1952-1960 (the `XTEINK_X4_PRO` profile, its `sd` field):
  `{41, 40, 42, 45, 5, true, 0, false}`. Only the enable, GPIO5,
  active-low, is used; the SPI pins are "the SPI view of the same slot and
  are unused".
- Lines 2022-2027 (its `sdmmc` field): "CONFIRMED on hardware: 1-bit,
  slot 1, CLK=41 CMD=42 DAT0=40, internal pull-ups, 40 MHz."
- Lines 2040-2048 (its `power` field): GPIO1, the master peripheral rail,
  held high by `holdPowerRails()`, "without it the panel rail and the SD
  slot both stay unpowered". The SDK's support notes say instead that
  GPIO1 "does not visibly affect display or SD on the bench". Either way
  the firmware holds it high from the first line of `setup()`.

The SDK's `docs/xteink-x4pro-support.md` ("Storage — SD card", not
vendored) adds the mount sequence the SDK's `SdmmcBlockDevice::begin`
follows: before each attempt drive GPIO5 high for 80 ms and low for
120 ms, then initialize the card and read sector 0, retrying the whole
sequence; and leave GPIO5 low, because "holding it HIGH breaks every block
read (0x107)". `sdmmc_card.cpp` does the same, four attempts, and drives
GPIO5 high again only when it lets the card go (no card, a failed check).

These are the SDK's claims. The coordinator has since mounted a card with
this sequence on the first attempt (see "On the device" below).

## Card detect, hot-plugging, shared buses and rails

- **Card detect:** the X4 Pro profile names no card-detect pin, and the
  SDK's notes mention none. The firmware cannot tell when a card goes in
  or out.
- **Hot-plugging:** the card is checked at boot, and again by Test card
  when it is not mounted, so a card put in after boot is found by Test
  card. A card taken out while mounted makes the next Test card fail at its
  first step; Test card then checks again and the panel shows No card.
  Nothing watches the slot in between, but for Files while it shows that
  there is no card ([files.md](files.md#with-nothing-to-show)). Pulling the card during a write
  could leave its FAT inconsistent, as with any FAT device, which is one
  reason the test writes only its own file.
- **Shared bus:** none, by the profile. The card has its own SDMMC
  peripheral and pins (41, 42, 40). The panel is on SPI (12, 11, 13, 18, 14,
  6), touch, the RTC and the fuel gauge on I2C (39, 38). GPIO 39 to 42 are
  also the chip's JTAG pins, unused while JTAG goes over USB, as here.
- **Shared power:** the card has its own enable (GPIO5) behind the master
  peripheral rail (GPIO1), which the panel shares, by the SDK's notes.
  Turning the card off with GPIO5 does not touch the panel. Turning GPIO1
  off would turn off both; the firmware never does.

## At boot

`setup()` checks the card after mounting the memo partition and before the
App starts, so the launcher's clock does not count the check. The check
reads sector 0, the first partition's boot sector, the free space (from the
FAT32 FSINFO sector when it is valid, or else by reading the whole FAT),
and counts the root folder's entries. It logs one line:

```
ui: sd present=1 mount=ok reason=none fs=FAT32 size_mb=30425 free_mb=29196 root_entries=3 mount_ms=273 card_mb=30436 attempts=1 err=0x0 gave_up=none
```

| Field | Meaning |
|---|---|
| `present` | A card answered. |
| `mount` | `ok` when its FAT volume mounted. |
| `reason` | `none`, or why not: `no_card`, `read_failed` (answered, but sector reads failed after 4 attempts), `host_failed` (the SDMMC host did not start), `no_filesystem`, `exfat_unsupported`, `ntfs_unsupported`, `gpt_unsupported`, `unknown_filesystem`, `mount_failed` (looks like FAT, FatFs disagreed), `folder_move_failed` (the card has `/x4-pro-organizer/` and it could not be renamed; see below). |
| `fs` | What the boot sector says: `FAT12`, `FAT16`, `FAT32`, `exFAT`, `NTFS`, `GPT`, `unknown`, `none`. |
| `size_mb`, `free_mb` | The mounted volume's size and free space, in MiB. 0 when not mounted, or when the time limit came before they were counted. |
| `root_entries` | How many entries the root folder has, -1 when not read. Names are never logged, since the log may be shared. |
| `mount_ms` | The whole check, power cycles included. |
| `card_mb` | The card's capacity from its CSD, in MiB. |
| `attempts` | Power cycles used, 1 to 4. |
| `err` | The last error: an `esp_err_t` from the SDMMC host (0x107 is a timeout), or 0xF000 plus a FatFs `FRESULT`. |
| `gave_up` | `none`; `attempts` when 4 power cycles did not get sector 0 read (no card, or reads that fail); `time` when the check reached its time limit and gave up the rest. |

The example is the simulator's FAT32 model card. Its times are made up.

**The time limit.** The check returns within about 2 s
(`storage::kCheckLimitMs`), whatever the card does, so a bad card cannot
hold up boot for more. Two things bound it:

- No new attempt starts with less than 300 ms of the limit left (the power
  cycle alone is 200 ms).
- The driver gives every SD command the time left and no more, and fails
  any command at once after the limit (`limitedTransaction` in
  `sdmmc_card.cpp`). Every command goes through that one function: those of
  the card's initialization, sector reads, and FatFs's mount, free-space
  count and folder listing. Without it, one command may wait 1 s, the
  card's power-up poll up to 3 s, and a wait for the card to be ready up
  to 5 s (ESP-IDF v5.5.5's `sdmmc_cmd.c`, `sdmmc_sd.c`), each per attempt.

What is given up stays undone: a card whose free-space count ran past the
limit is mounted, with `size_mb=0 free_mb=0`, and the Storage panel shows
Size and Free as "Not read" until Test card counts them. Test card's own
reads and writes run without the limit, as before; when it checks a card
again (none mounted, or after a failed write or read), that check has the
same limit.

## The card's folder and the rename to PxOS

Builds before 2026-12-01, when the project was called x4-pro-organizer,
kept everything in `/x4-pro-organizer/` on the card. This one keeps it in
`/pxos/` (`storage::kCardFolder`), and the check moves the old folder over
once, right after it mounts the card and before anything else uses it
(`Card::moveOldFolder` in `card.cpp`). Records, `store.txt`,
`categories.txt` and every snapshot in `backups/` move with it.

The move is one FatFs `f_rename` of the folder in the card's root
(`renameOldFolder` in `sdmmc_card.cpp`). FatFs writes the folder's new
entry in the root folder, pointing at the clusters the folder already
has, then marks the old entry deleted; no file is copied or rewritten,
so it takes one or two sector writes. What the check does depends on what
it finds:

| On the card | What happens | Log |
|---|---|---|
| No `/x4-pro-organizer/` | Nothing. | no line |
| `/x4-pro-organizer/` only | Renamed `/pxos/`. | `ui: sd folder old=moved` |
| Both | `/pxos/` is used. `/x4-pro-organizer/` is left exactly as it is: never written, renamed or removed. | `ui: sd folder old=kept` |
| A look or the rename fails | The card counts as not mounted (`reason=folder_move_failed`, "Its old folder did not move." on Preferences > Storage), so nothing makes a new `/pxos/` beside the old one. The next check, at the next boot or Test card, tries again. | `ui: sd folder old=failed` |

A power cut during the move:

- **Before FatFs writes anything:** the card has the old folder only, and
  the next boot moves it.
- **After the old entry is marked deleted:** the move is done.
- **Between the two writes,** possible only when the two entries are in
  different sectors of the root folder: both names point at the same
  clusters, the same folder twice. The next boot finds both and uses
  `/pxos/`, which holds everything. That is why both folders are never
  merged or cleaned up: removing a file through the old name would remove
  it from `/pxos/` too. A computer's disk check reports such a pair as
  cross-linked. So when both are there and hold the same files, do not
  delete `/x4-pro-organizer/` on a computer: it may be the same folder.

Both folders can also be there without a cut: an older build run after
the move (from the other app slot) makes `/x4-pro-organizer/` again and
writes to it. Those files stay where they are; a person can compare the
two folders on a computer and move what they want.

Files written by older builds begin with `x4-pro-organizer ` where this
build writes `pxos `: `store.txt`, every file in a snapshot, and
`categories.txt` ([storage.md](storage.md#snapshots)). Both are read as
ours, so the store id, Restore, Import and pruning work on them as before.
The store id in internal flash (`/store/store.txt`) keeps its old first
line too, and reads the same. `categories.txt` on the card is written
again with the new first line the next time the card copy checks it.

## Preferences > Storage

The last panel, after Keyboard. Rows of a label and a value, like the
other panels; rows that do not apply are left out. It has two pages: the
card's, described here, and the store's: each app's records, the card
copy, the internal flash, the newest snapshot, Import…, Restore… and
Restart… ([storage.md](storage.md#preferences--storage)).

- **Card:** Ready, No card, Not usable, or Slot failed. Then **Format**,
  **Size** and **Free** for a mounted card. For a card that is not usable,
  its format and capacity when known, and one line saying why ("exFAT
  cards cannot be read yet.").
- **Memos**, **Card copy** and **Internal:** each app's records, whether
  their card copy is up to date or how many wait, and the data partition's
  used and total bytes, for example "10 KB of 11 MB"; "Can't be read" when
  it did not mount and was left as it was ([storage.md](storage.md#preferences--storage),
  [memos.md](memos.md#storage)).
- **Test card:** creates `/pxos/` if needed, writes 64 KB to
  `/pxos/card-test.bin` (create, write in 4 KB pieces, flush,
  close), reads it back, compares, and deletes it. The folder stays, for
  the project's later use. A card it finds gets the card copy's full
  catch-up. **Last test** shows Passed with the write and read speed, or
  what failed. It logs:

  ```
  ui: storage test_card
  ui: sd test pass=1 reason=none bytes=65536 write_ms=165 read_ms=55 write_kbps=387 read_kbps=1163
  ```

  `reason` is `none`, `no_card` or `not_mounted` when it could not start,
  or the step that failed: `folder`, `write`, `read`, `compare`,
  `delete`. The write time covers create, write, flush and close; the read
  time open, read and close. Each test file's bytes differ, so a stale copy
  cannot pass. Test card blocks the screen until it is done.
- **Eject**, beside Test card while a card is in use, or **Use card** when
  none is: Eject stops the card copy after the file in hand, writes its
  marks, unmounts the card and turns its power off; the panel says it is
  safe to remove. Use card checks it again
  ([storage.md](storage.md#eject-and-use-card)).
- **Restart…** (on the store's page): restarts the device, after an alert: "Restart the device?
  The clock goes back to the time last set." Restart or Cancel. Nothing
  else is lost: settings are saved when they change, and memos when they
  are left. The firmware lets the panel finish showing the alert closed,
  unmounts the data partition, closes NVS and calls `esp_restart()`,
  logging `ui: restart requested` and `ui: restart`. It is on this panel,
  beside the storage it is most often wanted for: after "Storage can't be
  read" or a card put in, a restart is the first thing to try. It is not
  on Preferences' index, which lists only panels. The clock goes back
  because the organizer does not read the clock chip yet: it keeps the
  time last set in Preferences.

Sizes on screen are in binary units (1 GB = 2^30 bytes), so a card sold as
32 GB shows about 29.7 GB.

| FAT32 card, after Test card | exFAT card | No card | Restart… |
|---|---|---|---|
| ![](screens/storage-fat32-tested.png) | ![](screens/storage-exfat.png) | ![](screens/storage-none.png) | ![](screens/storage-restart-alert.png) |

The store's page is in [storage.md](storage.md#preferences--storage).

These are the host tests' renders over the model card (`ui-mono-storage-*.png`
from `scripts/host_test.sh`), so the speeds are made up.

## On the device

The coordinator ran the organizer's card check and Test card on one X4
Pro on 2026-11-29 and recorded:

- A 2 GB card formatted FAT16 mounted in 588 ms on the first try
  (`attempts=1`).
- Test card on it wrote 64 KB at 780 KB/s and read it at 1488 KB/s.
- The "16 GB" card bundled with the device first timed out, then returned
  an unknown CSD version, and was replaced with the 2 GB card.

These are the coordinator's notes, not a log this project holds. The
storage probe ([storage-probe.md](storage-probe.md)) goes further: file
timing on the card, and what a reset during a write leaves on it.

## What to try on the device

1. Boot with the card in. Read the `ui: sd` line. Expected if the SDK's
   claims hold and the card is FAT32: `present=1 mount=ok`, `attempts=1`.
   Note `fs`, `mount_ms`, `attempts` and `err`.
2. Open Preferences > Storage. Check that Size and Free roughly match what
   a computer says about the card (binary units).
3. Tap Test card two or three times. Note `write_kbps` and `read_kbps`.
   Afterwards, on a computer, the card should have one new, empty folder,
   `pxos`, and nothing else changed.
4. If the card is exFAT: the line reads `reason=exfat_unsupported`, and
   nothing was written. Decide between SdFat and reformatting.
5. Boot without a card: `present=0 reason=no_card attempts=4
   gave_up=attempts`. Note `mount_ms`, the delay a missing card adds to
   boot. It should be under 2000; `gave_up=time` would mean the limit cut
   it.
6. Put the card in after boot and tap Test card: it should be found and
   pass. Take it out and tap Test card: Failed, then No card.
7. If a card ever logs `gave_up=time`: note `mount_ms`, `attempts` and
   `err`, and whether the card works on a computer.

## Limits

- Run on one device with two cards (above): only a 2 GB FAT16 card has
  mounted. Everything else here is from the SDK's notes, the framework's
  source and the simulator.
- No exFAT, no GPT, no card detect.
- The check runs in `setup()` and blocks: with no card, four power cycles
  and four init attempts, at least 800 ms before the first screen, and
  never more than about 2 s. A card whose FSINFO free count is not valid
  makes the check read the whole FAT, which on a large FAT32 card is
  megabytes; past the limit its size shows as "Not read". The limit is
  checked in the host tests and the simulator with model cards that stall;
  no such card has been tried on the device.
- The card stays mounted and powered while the device is awake. Before it
  sleeps the card is unmounted and its slot powered off; after a wake the
  card copy checks it again in the background, once the screen is up, and
  until then the panel says "Not checked" ([power.md](power.md),
  [storage.md](storage.md)).
