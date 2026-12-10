# Drive

Drive puts the device's microSD card on a computer as a USB drive, so
books and files can be copied to it without taking the card out, as a
Kobo's storage shows up on a Mac. It is a launcher app, filed under
System, and it never starts by itself: a person opens Drive and presses
Share.

Drive is not part of PxOS's own image. It is a small firmware image of its
own, flashed in the second app slot (`app1`), and PxOS restarts into it for
the share and it restarts back. The reason is RAM: USB mass storage needs
TinyUSB, and linking TinyUSB into PxOS held about 32 KB of internal RAM at
every boot, used or not (the probe, below). As its own image, Drive costs
PxOS nothing when it is not running.

## How a share goes

1. **Drive in PxOS** (`src/ui/app_drive.cpp`): one large button, Share,
   with the card's size and the battery under it, a sentence, and how a
   share goes. Share asks `src/main.cpp` (`driveShare()`).
2. **The checks**, each one refusing with an alert that says why
   (`ui::driveRefusal()`, `src/ui/drive_app.h`), cheapest first:
   - `app1` holds a Drive image (its id, below), of this record format;
   - the battery is above 10%, or charging;
   - Preferences > Wi-Fi is not scanning or joining;
   - no snapshot, Import or Restore is at work;
   - then the button reads Starting…, the card copy stops as Eject stops
     it (after the file in hand, its marks written to flash), and the card
     is checked afresh: a card must answer.
3. **Everything saved**, as Restart saves it: memos, tasks, events and
   categories flushed, Preferences written. Drive is on screen, so no book
   is open in the Reader; its place was saved when it was left.
4. **The handoff**: a record in NVS (namespace `drive`, key `handoff`,
   `src/drive/drive_records.h`) with a session number, how the screen is
   held and the default font; any old result is removed. Then
   `esp_ota_set_boot_partition(app1)`, which checks the whole image in
   `app1` first, and a restart. If the boot partition cannot be set, the
   handoff is removed, the card goes back in use, and Drive says so.
5. **The Drive image** (`src/drive_image/drive_main.cpp`), first thing:
   sets the boot partition back to `app0`. From then on any reset, crash,
   watchdog or power loss starts PxOS. It gives the USB PHY back to USB
   Serial/JTAG if a session left it on OTG, logs its build, reads the
   handoff, and draws its screens in PxOS's font, held as PxOS was held
   (`src/drive/drive_screens.cpp`): Opening, Waiting, On your computer,
   Copying… with the bytes written and read, and Returning to PxOS….
6. **The session**: the card opened as raw sectors, its FAT volume's clean
   mark read, the PHY moved to USB OTG and the card shown as a USB drive
   (`src/drive/usb_drive.cpp`), polled every 20 ms under the task watchdog
   until it ends (below).
7. **The end**: new reads and writes refused, the one in progress (4 KB at
   most) finished on the card, the drive marked gone and the computer told
   (a USB soft disconnect), the clean mark read again, a result record
   written to NVS (`result`, with the handoff's session number), the PHY
   handed back, and a restart into PxOS.
8. **Back in PxOS**: the boot finds the handoff, pairs the result with it,
   removes both, logs `ui: drive result ...`, and opens Drive on its
   result: "Card returned. 10.0 MB written.", or what went otherwise, with
   Written, Read, Time and how it ended. The rest is any boot's: the
   card's check, the card copy's full catch-up and its `store.txt` check
   (`store/card_copy.h`), and the Reader lists the card afresh when it is
   opened, since nothing of it is kept across a restart.

The handoff carries no state PxOS needs back: the share's own facts come
back in the result, and PxOS's records never left flash.

## When a session ends

`drive::Session` (`src/drive/drive_session.h`), pure C++, host tested
(`test_drive`):

| End | When | Result screen |
|---|---|---|
| `eject` | the computer ejected the drive (SCSI START STOP UNIT with LoEj), then 0.5 s | Card returned |
| `eject`, within 10 s of the computer taking the drive, nothing written | as above | "The computer ejected the card at once. If its screen was locked…" |
| `unplugged` | the computer had the drive, then the bus was suspended or unconfigured for 3 s | the cable came out before it was ejected |
| `no_host` | no computer set the drive up within 3 minutes | no computer took the card |
| `button` | the power button: at once before a computer has the drive or after it let go; held 5 s while it holds the drive | Cancelled, or Stopped |
| `idle` | after an eject or a suspend, nothing moved for 5 minutes (a transfer that never finishes) | after a while with nothing moving |
| `error` | a card read or write failed: all card I/O stops | the card stopped answering |
| `usb`, `no_card` | USB did not start; the card did not open | as said |

Two rules come from the probe's device runs (2026-12-08):

- **No timer ends a session while the computer holds the drive** (set up,
  not ejected, bus awake). The probe ended an idle, mounted drive after
  its idle limit, and to the Mac a drive that goes while mounted was
  pulled out unsafely. The idle limit now counts only after the computer
  ejected the drive or the bus was suspended, as a backstop.
- **A Mac with its screen locked refuses to mount** an external volume and
  ejects it at once (loginwindow's mount approval answers no). An eject
  within 10 s of the computer taking the drive, with nothing written,
  says so: unlock the computer and share again. A Mac that mounts a FAT
  volume writes to it (its clean mark, `.fseventsd`), which is how a real
  mount is told apart.

While the computer holds the drive, a press of the power button only
says "Eject it on your computer first. To stop anyway, hold the power
button for 5 seconds. Files being copied may be lost." The X4 Pro has no
reset a person can reach, so this is the way out when a computer never
ejects.

## Safeguards

The drive mode probe proposed these, in order of importance; as built:

1. **A launcher app with consent.** Built: Drive opens on Share, never on
   plug-in.
2. **Refuse before the PHY moves.** Built: no Drive image, another record
   format, battery at 10% or less and not charging, Wi-Fi busy,
   snapshot/Import/Restore at work, no card. A card that answers with a
   file system PxOS cannot read (exFAT) is shared: the computer can read
   it. A card that does not answer is "No card".
3. **Everything saved and released first.** Built, as above. The card copy
   is stopped as Eject stops it; LittleFS and NVS are closed by the
   restart. Snapshots and Import are refused rather than stopped.
4. **The screen drawn before the switch.** Built: Drive's Opening screen,
   a full refresh, before the PHY moves; then fast refreshes for each
   state, counts at most every 2 s. Nothing on it is tappable (the Drive
   image does not run touch).
5. **No sleep, no auto-sleep, no Wi-Fi.** Built by construction: the Drive
   image has none of them. The frontlight goes off with the restart and
   PxOS turns it back on as it was (`applyLight("boot")`). Not built:
   keeping the light on during the share.
6. **Ending the session.** Built, as the table: the eject; before a
   computer has the drive, the power button cancels; while it holds the
   drive, a press says eject first, and a 5 s hold stops anyway.
7. **Unplug without eject.** Built: treated as a pull after 3 s of bus
   suspend. The FAT volume's clean mark (FAT[1]'s clean bit, and Windows'
   dirty bit in the boot sector, `src/drive/fat_volume.h`) is read before
   and after; the result screen says "It was not closed cleanly: check it
   on a computer." PxOS never repairs it.
8. **I/O error.** Built: latched, all I/O off, the session ends, the
   result says so. The clean mark is not read after an error.
9. **Timeouts.** Built: no computer in 3 minutes; no idle end while the
   computer holds the drive.
10. **Watchdog and PHY restore at boot.** Built, in both images.
11. **The result screen, then the card check, catch-up, `store.txt` check
    and the Reader's books.** Built, as above. Not built: reopening the
    last book where it was (Drive is on screen; the Reader reopens its
    book when it is next opened, as always).
12. **Ignore the Mac's droppings.** Already so: the Reader lists no name
    starting with a dot (`._` files), and the card copy touches only files
    with its own header and known ids in its folders. Not checked against
    a real Mac's files.
13. **Read-only sharing.** Not built (optional).
14. **The RAM cost.** Settled by the separate image: none in PxOS.

## The two images

| | PxOS (`app0`) | Drive (`app1`) |
|---|---|---|
| env | `x4pro` | `x4pro-drive` |
| sources | everything but `src/drive_image/` and `src/drive/usb_drive.cpp` | `src/drive_image/`, `src/drive/`, `storage/sdmmc_card.cpp`, `storage/card.cpp`, and the UI's `gfx`, `fonts`, `settings` and font data |
| image | 1,786,592 bytes (56.8% of 3 MB) | 605,536 bytes (57.7% of 1 MB) |
| internal RAM, `.bss` | 53,008 bytes | 50,928 bytes |
| internal RAM, `.data` | 24,643 bytes | 16,981 bytes |

Main before Drive (3f8bc68): 1,774,528 bytes, `.bss` 52,888,
`.data` 24,531. PxOS's image grew 12,064 bytes (the Drive app, its
screens and checks), `.bss` 120 bytes and `.data` 112 (the Drive app's
state and the result kept for its screen), and nothing of TinyUSB is
linked (`nm` finds no `tud_` or `tinyusb` symbol). The probe, with
TinyUSB in PxOS, had `.bss` 85,360. The Drive image's screen is a
384,000-byte tone buffer in PSRAM, as PxOS's.

**The Drive image's id.** 48 bytes at offset `0x120` of its image file:
`PXOSDRV`, the record format, its build id (`drive::ImageIdBytes`). The
linker puts it there: section `.rodata_custom_desc`, right after
ESP-IDF's 256-byte app description at `0x20`. PxOS reads it from `app1`
before sharing and at every boot (`ui: drive image found=1 format=1
build="..." match=1`), and `package.sh` checks the built image has it.

**The record format** (`drive::kRecordFormat`) is the contract between
the two images. A change to a record's bytes bumps it, and PxOS then
refuses to share with an older Drive image ("Drive needs updating") until
both are flashed.

## Building and flashing

- `./scripts/build.sh` builds both envs and `package.sh` packages both:
  `dist/firmware.bin` (PxOS) and `dist/drive/firmware.bin` (Drive), with
  the size and id checks, in `MANIFEST.txt` and `SHA256SUMS`.
- `./scripts/flash.sh --backup-dir DIR` keeps its partition table check
  and data backup, then writes PxOS at `0x10000`, Drive at `0x310000` and
  `otadata-ota0.bin` at `0xe000` in one esptool call, so the device starts
  PxOS whatever a share or a probe left in otadata. Its boot summary has a
  `drive:` line: the Drive image's build, and whether it matches PxOS's.
- A probe build flashed to `app1` (`build_*_probe.sh`) replaces Drive
  until the next `flash.sh`; Drive then says "Drive is not installed".
- The Drive image logs `drive: boot build="..." ...` and
  `drive: handoff found=1 ...` on USB Serial/JTAG at its boot, before the
  PHY moves, and `drive: end ...` after, which the computer only sees if
  it reads the port in that moment. PxOS's `ui: drive result ...` line
  at the next boot carries the same facts and `image_build`, and the
  serial command `drive last` prints it again until the next restart.

## Trying it on a device

With the device and the Mac claimed, the Mac **unlocked**, and a card you
can write to (a test card first):

1. `./scripts/flash.sh --backup-dir DIR`. The summary's `drive:` line says
   `matches`.
2. On the device: Home, Drive (System, or All's fourth icon), Share.
   Expect `ui: drive checks image=1 format=1 ...` and
   `ui: drive restart session=...` in the log, then the port goes, Drive's
   Opening and Waiting screens, and the Mac mounts the card within a few
   seconds (`diskutil list`; System Information > USB shows "PxOS Drive",
   vendor 0x303A).
3. Copy something: `time (dd if=/dev/urandom of=/Volumes/NAME/drive-speed.bin
   bs=1m count=10 && sync)`, at the card's top level, not in `pxos/`. The
   screen reads Copying… and the counts move.
4. Eject in Finder. The device shows Returning to PxOS…, restarts, and
   opens Drive on "Card returned. 10.0 MB written." Once the port is back,
   `.pio-core/penv/bin/python scripts/serial_command.py "drive last"`
   prints the boot's result line again. Expect `outcome=ejected end=eject
   found=1 ... write_kb=10240 ... ejects=1 ... fat_after=clean unclean=0
   build_match=1`.
5. Share again, and press the power button while the Mac has the drive:
   the screen says to eject first; nothing ends. Then hold it 5 s: the
   session ends, and the result says it stopped before the computer
   ejected the card, and (with Finder's warning on the Mac) that it was
   not closed cleanly. Check the card with `diskutil verifyVolume`.
6. Share again and pull the cable without ejecting, while idle: after
   about 3 s, Returning to PxOS…; reconnect and read the result
   (`unplugged`, and `fat_after=dirty` if the Mac had it mounted).
7. Share with no cable: Waiting; press the power button: Cancelled.
   Share with no cable and wait 3 minutes: no computer took the card.
8. Lock the Mac's screen and share: expect the "ejected at once" result.
9. After any of them: `ui: sd present=1 mount=ok`, the card copy catching
   up (`ui: card catchup ...`), the Reader's books there.

## Recovery

- **The usual end** restarts into PxOS, with the port back.
- **The drive stays and the port does not come back:** eject on the Mac,
  or hold the power button 5 s.
- **A hang:** the task watchdog restarts the chip within about 5 s; the
  boot partition is already PxOS's, and its boot restores the PHY.
- **The Drive image cannot set PxOS back as the boot partition** (`app0`
  damaged): it says so and stays, without restarting, with the serial
  port still there; flash with `flash.sh`.
- **The port is still gone:** hold Left (GPIO0, the boot strap) while the
  chip resets for the ROM's download mode over Serial/JTAG (inferred from
  the strap, not tried; [power.md](power.md#flashing-a-sleeping-device)).

## How it was found: the probe

The probe (2026-12-07, a serial `drive start` command in PxOS) answered
whether this firmware can show the card as a USB drive at all. Yes, at
run time, with no build flag changed, and a restart is the way back:

- TinyUSB and its MSC class are in the precompiled framework
  (`CONFIG_TINYUSB_ENABLED`, `CONFIG_TINYUSB_MSC_ENABLED` in
  `framework-arduinoespressif32-libs/esp32s3/sdkconfig`), and Arduino-ESP32
  3.3.11 compiles `USBMSC.cpp` and `esp32-hal-tinyusb.c` whatever
  `ARDUINO_USB_MODE` is.
- Two bits in `RTC_CNTL_USB_CONF_REG` pick the PHY's controller
  (`SW_HW_USB_PHY_SEL`, bit 20; `SW_USB_PHY_SEL`, bit 19, 1 = OTG).
  `tinyusb_init()` sets both; Arduino's `usb_switch_to_cdc_jtag()` and
  CrossPoint's hand-back clear them. The RTC domain keeps them through
  `esp_restart()`, a watchdog or a panic, so every boot clears them
  (`src/drive/usb_phy.cpp`).
- Arduino starts the OTG core with no VBUS pin, so a pulled cable shows
  only as a bus suspend (FreeInk's `UsbMassStorage.h` says the same).
- The cost, built into PxOS: `.bss` 52,888 to 85,360 bytes (TinyUSB's
  buffers for every class the framework enables) and the app 84.0% to
  86.8% of its slot. Hence the separate image.

On the device ([hardware-journal.md](hardware-journal.md#2026-12-07--drive-mode-the-probes-sessions)):
the card mounted on a Mac as 2 GB FAT16; a 10 MB copy took 24.0 s to
write (0.42 MB/s, with `sync`) and 15.3 s to read (0.65 MB/s), checksums
matching; inside the card, reads ran at about 1.8 MB/s and writes at
about 0.7 MB/s, so the card's 1-bit SDMMC writes are most of the cost.
The first build's idle timer wrapped and ended a session mid-write (the
times now come from one clock, `drive::elapsedMs()`).

CrossPoint (MIT) does the same on the X4 Pro with FreeInk's
`UsbMassStorage`, not vendored here: MSC only in its USB Drive activity,
then a restart. The I/O gate, the error latch, ending on a long suspend
and the hand-back before the restart follow what it does; the code is
this project's own.

## Not known yet

- Any of the Drive image on the device: the handoff, the boot partition
  set back, its screens, the result records. The probe's USB session code
  ran on the device; this image's assembly of it has not.
- Whether the stock bootloader on this unit keeps rollback on. With it on,
  a Drive image that crashed before it started would send the next boot
  to PxOS on its own; with it off, the Drive image's first act does.
  Either way PxOS comes back; the log's `boot_back=0x0` says the second
  happened.
- Whether the Mac sends START STOP UNIT with LoEj on every eject (the
  probe's sessions say yes for Finder and `diskutil eject`), and whether a
  Mac ever suspends a drive it holds (the probe saw none in 62 s).
- The clean mark as a Mac leaves it: believed to be FAT[1]'s bit, set
  clear on mount and back on unmount (Apple's msdosfs); a Mac's unplug
  should show `fat_after=dirty`.
- Whether `sdmmc_write_sectors()` returns only once the card has finished
  programming (believed; not read in ESP-IDF's source).
- An exFAT card: shared, but no clean mark is read (`not_fat`), so an
  unplug is reported as possibly unclean.
