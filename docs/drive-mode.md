# Drive mode (a probe)

The aim: plug the X4 Pro into a Mac and have its microSD card show up as a
USB drive, as a Kobo's does, so books can be copied without taking the card
out. This page is the probe: whether the firmware can do it, how, and what
it costs. It has no screen yet. A serial command starts it.

On the device (2026-12-07,
[hardware-journal.md](hardware-journal.md#2026-12-07--drive-mode-first-session)):
the card mounted on a Mac. The first session ended by itself during a
write, from a bug in the timing. See [The first session](#the-first-session).

## The answer

Yes, at run time, with no change to how the firmware is built, and a
restart is the way back.

- The ESP32-S3 has one USB PHY and two controllers that can drive it: USB
  Serial/JTAG, which PxOS runs (`ARDUINO_USB_MODE=1`,
  `ARDUINO_USB_CDC_ON_BOOT=1` in `platformio.ini`), and USB OTG, which mass
  storage needs. Flashing, the serial log and the serial commands all go
  through Serial/JTAG.
- TinyUSB and its mass storage class are already in the framework. The
  precompiled ESP-IDF 5.5.5 libraries for the ESP32-S3 set
  `CONFIG_TINYUSB_ENABLED=y` and `CONFIG_TINYUSB_MSC_ENABLED=y`
  (`framework-arduinoespressif32-libs/esp32s3/sdkconfig`, lines 661 and
  676), and Arduino-ESP32 3.3.11 compiles `USBMSC.cpp` and
  `esp32-hal-tinyusb.c` whatever `ARDUINO_USB_MODE` is: their only guards
  are `SOC_USB_OTG_SUPPORTED` and the `CONFIG_TINYUSB_*` options
  (`USBMSC.cpp` lines 17-18, `esp32-hal-tinyusb.c` lines 3-5).
  `ARDUINO_USB_MODE` decides only what `Serial` is and what starts at boot
  (`HardwareSerial.h` 441-452, `main.cpp` 6 and 99-108 in the core).
- The PHY is chosen by two bits in `RTC_CNTL_USB_CONF_REG`:
  `RTC_CNTL_SW_HW_USB_PHY_SEL` (bit 20, software chooses) and
  `RTC_CNTL_SW_USB_PHY_SEL` (bit 19, 1 = OTG), both 0 after a power-on
  (`soc/rtc_cntl_reg.h`, lines 3072-3082). `tinyusb_init()` calls
  ESP-IDF's `usb_new_phy()` for the OTG controller on the internal PHY
  (`esp32-hal-tinyusb.c` 132-152), which sets both
  (`usb_wrap_ll_phy_enable_external()`, `hal/usb_wrap_ll.h` 56-67). That is
  the switch.
- The way back: Arduino's own (`usb_switch_to_cdc_jtag()`,
  `esp32-hal-tinyusb.c` 527-594) stops the OTG controller, clears those
  bits, holds D- and D+ low so the computer sees the device leave, and
  turns Serial/JTAG's pads back on. Drive mode does the same and then
  restarts.
- The bits live in the RTC domain, and `esp_restart()` is a reset of the
  digital core only ("Core Reset: Reset the whole digital system except
  RTC sub-system", `soc/reset_reasons.h` 21 and 41). So a watchdog or a
  panic while the drive is shown would come back with the PHY still on OTG
  and no serial port. Every boot therefore clears the bits first thing in
  `setup()`, before `Serial.begin()` (`usb_drive::restoreSerialJtag()`),
  and logs `ui: drive usb_phy restored=1` when it had to.

CrossPoint does the same on this device: its `x4pro` environment keeps
Serial/JTAG as the normal USB ("USB Drive starts MSC only for that File
Transfer activity, then reboots back to this default on exit",
`platformio.ini`), through FreeInk's `UsbMassStorage` library, which PxOS
does not vendor. That is the strongest sign it works on the X4 Pro. PxOS's
code is its own; the safeguards below follow what CrossPoint does.

**What it does to flashing, the log and the scripts:** nothing while drive
mode is off. While it is on, the computer sees a USB drive, not the serial
port: no log, no serial commands, no `flash.sh`, no `device.py`. Lines
logged meanwhile are dropped (the port is not plugged, so the log does not
wait). The restart at the end brings the port back. No build flag changes.

## How it runs

`drive start [idle_min]` over the serial port
(`scripts/serial_command.py "drive start"`), in `driveCommand()` in
`src/main.cpp`. The steps are in `src/drive/usb_drive.h` and are separate
so that a Drive app can draw its screen between them:

1. **Stop PxOS's use of the card,** as Eject does: the card copy stops
   after the file in hand, its card marks are written to flash, the card
   is unmounted and powered off (`ui: card eject ...`). The card's lock is
   then held for good, so no worker touches the card again.
2. **Open the card as raw sectors** (`usb_drive::openCard()`,
   `storage::sdmmcRawOpen()`): the power cycle and init the boot check
   uses, four tries, no FatFs mount. No card: `ui: drive refused
   reason=no_card`, Use card, and PxOS goes on as before; the PHY never
   moved.
3. **Save what Restart saves:** memos, tasks, events and categories
   flushed, the data partition and NVS closed.
4. **Log** `ui: drive start card_mb=N idle_min=N no_host_s=60`, drain the
   log, then **switch** (`usb_drive::start()`): TinyUSB with one mass
   storage interface, vendor "PxOS", product "microSD card", USB product
   "PxOS Drive", serial number "0" (not the chip's MAC). The computer reads
   and writes 512-byte sectors, at most 4 KB a call, straight to the card
   through the driver's DMA buffer.
5. **Poll** every 20 ms (`usb_drive::poll()`). The decision is
   `usb_drive::Session` (`src/drive/drive_session.h`), pure C++, with host
   tests (`test_drive_session`). These end the session:

   | End | When |
   |---|---|
   | `eject` | the computer ejected the drive (SCSI START STOP UNIT with LoEj), then 0.5 s for the answer to go |
   | `unplugged` | the computer had set the drive up, then the bus was suspended or unconfigured for 3 s |
   | `idle` | no read or write for `idle_min` minutes (5 by default, 1 to 120) |
   | `no_host` | no computer set the drive up within 60 s |
   | `button` | the power button held 0.2 s |
   | `error` | TinyUSB did not start, or a card read or write failed |

   While a read or write is running, only `error` and `button` can end the
   session. The eject's grace, idle and unplugged wait for it to finish.

6. **Finish** (`usb_drive::finish()`). The steps, in order:
   - Card I/O closes. A new read or write is refused, and the computer gets
     an error for it, as for a pulled cable.
   - Taking the I/O lock waits for the read or write in progress, if any,
     to finish on the card. That is at most one 4 KB transfer, so no write
     is cut partway.
   - The medium is marked not present, and a USB soft disconnect follows.
   - The card is powered off.
   - The session's record is written to RTC memory.
   - The PHY is handed back, and the chip restarts. The organizer boots as
     after Restart.

   A file the computer was still writing when the session ended for
   `button` (or a pulled cable) is cut between transfers. Only the Mac's
   eject is a clean end.

The next boot logs the session, and `drive last` prints it again until
the next power-on:

```
ui: drive last end=eject started=1 host=1 seconds=95 card_mb=1886 read_kb=10512 write_kb=10260 card_read_ms=2210 card_write_ms=4980 card_read_kbps=4756 card_write_kbps=2060 errors=0 err=0x0 ejects=1 suspends=0
```

(Made-up numbers.) `card_*_ms` is the time spent inside card reads and
writes, so `card_*_kbps` is the card's speed, apart from USB's; the Mac's
own timing is the speed a person sees. `ejects` counts the computer's eject
commands, `suspends` the times the bus was suspended.

## The first session

The first session on the device (2026-12-07) ended as `idle` 17 s in, in
the middle of a 10 MB write, with `idle_min` at 5.

The cause was in the timing:
- `poll(millis(), ...)` took the time before the call.
- The mass storage callbacks, on TinyUSB's task, wrote `lastIoMs = millis()`
  after each transfer.
- So `lastIoMs` could be a millisecond or two later than the poll's `now`.
  The unsigned `now - lastIoMs` then wrapped to about 4.29 billion, and the
  idle rule fired.
- The unplug rule's `quietSinceMs` and the eject's time were taken on the
  polling task, so they could not wrap this way. They now go through the
  same code anyway.

The fix has three parts:
- The callbacks keep no times. They count the reads and writes they start
  and finish (`ioStarted`, `ioFinished`).
- `usb_drive::Session` turns a change in those counts, or a transfer
  running, into activity at the poll's own time.
- Every difference of times goes through `elapsedMs()`, which reads a time
  later than `now` as 0, not as a long wait.

`test_drive_session` covers:
- `elapsedMs()` itself: wrap, and a time later than now. The old plain
  subtraction fails these.
- An 11 s write polled every 20 ms, which must not end the session.
- A session across `millis()` wrapping.
- Every way a session ends, and that a running transfer holds off eject,
  idle and unplug.

## Safeguards in the probe

- No timer ends a session while a read or write is running, and the end
  waits for the one in progress (step 6). The idle rule counts from the
  last transfer the poll saw, on the poll's own clock.
- PxOS's own card use stops before the computer gets the card, and never
  resumes in the same boot: the card copy is ejected, its lock held, and
  the end is a restart, so the card's file system is mounted afresh.
- One read or write at a time, under a lock; after the eject, after the
  first failed read or write, and in `finish()`, nothing more reaches the
  card. A failed one ends the session (`error`): a card that refuses a
  write may be going, and the computer should not go on writing over it.
- A computer that pulls the cable cannot be seen as a disconnect: Arduino
  starts the OTG core with no VBUS pin, so ESP-IDF holds the session valid
  and TinyUSB never reports one (FreeInk's `UsbMassStorage.h` says so too).
  It shows as a suspend that does not end, so a suspend of 3 s ends the
  session. A computer suspending a drive it still has mounted looks the
  same; CrossPoint ends after 2 s. Whether the Mac does that is one of the
  things to check.
- The loop that polls is under the task watchdog from `start()`: if it
  stops, the panic restarts the chip and the boot gives the PHY back. The
  X4 Pro has no reset button and no power-off the firmware can reach
  ([power.md](power.md)), so a hang must end by itself.
- Nothing sleeps while the drive is shown: the main loop is in the drive
  loop, so auto-sleep never runs.

Not in the probe: a screen (the panel keeps what it showed), a battery
check, and a confirm on the power button while the computer has the drive
mounted (a press then is the same as pulling the cable).

## Recovery

- **The usual end** restarts into Serial/JTAG. The port is back within a
  few seconds of the drive going from the Mac.
- **The drive stays and the port does not come back:** eject it on the
  Mac, or hold the power button for a moment, or wait out `idle_min`.
- **A hang:** the watchdog restarts the chip within about 5 s, and the boot
  restores the PHY.
- **The port is still gone after a restart:** the ROM loader is
  untouched, since nothing here changes the strap pins or eFuses. Holding
  the Left button (GPIO0, the boot strap) while the chip resets puts it in
  download mode over Serial/JTAG ([power.md](power.md#flashing-a-sleeping-device));
  that is inferred from the strap and has not been tried. A power-on also
  clears the PHY bits, but the X4 Pro offers no way to cut power short of
  the battery running down.

## Costs

From `./scripts/build.sh`, before (main at `e6fa812`) and after:

| | Before | After |
|---|---|---|
| App image | 1,761,216 bytes (84.0% of the 2 MB slot) | 1,820,800 bytes (86.8%) |
| Internal RAM, `.bss` | 52,888 bytes | 85,360 bytes |
| Internal RAM, `.data` | 24,531 bytes | 25,267 bytes |
| RTC `.rtc_noinit` | 80 bytes | 136 bytes |
| Deepest chain from `loopTask` | 7,952 bytes | 7,200 bytes |

Almost all of the 32 KB of `.bss` is TinyUSB's own buffers for every class
the precompiled library enables (NCM 6.4 KB, MSC 4 KB, a 4 KB transfer
buffer, two 3 KB endpoint buffers, HID, CDC...), held whether drive mode
runs or not. Trimming it means building the framework's libraries with
only MSC enabled; not tried. CrossPoint's `platformio.ini` notes that its
own rebuild of those libraries leaves TinyUSB out, so its USB Drive builds
use the precompiled ones, as PxOS does. The stack chain's drop is not a saving: the
earlier deepest chain ran through `drawFonts()` "calling"
`Backups::ReadJob::run`, which the README already notes is data read as a
call, and it moved. `setup()`'s frame is unchanged (400 bytes) and the
drive functions' frames are 32 to 64 bytes.

## Trying it

With the device and the Mac claimed, and a card you can write to (a test
card first, not the owner's):

1. Flash this build as usual: `./scripts/flash.sh --backup-dir DIR`.
2. `.pio-core/penv/bin/python scripts/serial_command.py --wait 4 "drive start"`.
   Expect `ui: command drive start idle_min=5`, `ui: card eject ...` and
   `ui: drive start card_mb=...`. The port then goes (the script may
   report it lost).
3. On the Mac, within a few seconds: the card's volume mounts in Finder,
   `diskutil list` shows a new external disk, and System Information > USB
   shows "PxOS Drive" (vendor 0x303A). `ls /dev/cu.usbmodem*` shows no
   port.
4. Write speed, a 10 MB file at the card's top level (not in `pxos/`,
   whose files PxOS reads as its own):

   ```
   time (dd if=/dev/urandom of=/Volumes/NAME/drive-speed.bin bs=1m count=10 && sync)
   ```

5. Eject in Finder or with `diskutil eject /Volumes/NAME`. The device
   restarts and the port comes back. Read the session:
   `.pio-core/penv/bin/python scripts/serial_command.py "drive last"`.
   Expect `end=eject errors=0 ejects=1` and `write_kb` about 10240.
6. Read speed, from the card and not the Mac's cache: `drive start` again,
   then

   ```
   time cp /Volumes/NAME/drive-speed.bin /dev/null
   rm /Volumes/NAME/drive-speed.bin
   ```

   and eject again; `drive last` gives the card's side.
7. Pull the cable without ejecting (with nothing being copied): expect
   `end=unplugged` in `drive last` after reconnecting, and the Mac's
   warning that the disk was not ejected.
8. Leave the drive mounted and idle for a minute: if the session ends with
   `unplugged` while Finder still shows the drive, the Mac suspends idle
   drives and the 3 s rule is wrong for it.
9. After each session, check the boot: `ui: sd present=1 mount=ok`, the
   card copy catching up, and the Reader's books.

## Not known yet

- Whether the Mac sends the eject as START STOP UNIT (the `ejects` count
  says), and whether it suspends a mounted, idle drive (step 8).
- The speeds the Mac sees. USB here is full speed, 12 Mbit/s, so about
  1 MB/s at best. On the device, inside the card's own writes, the first
  session wrote 3.9 MB at 539 KB/s and read 337 KB at 1678 KB/s, so the
  card's writes, not USB, may set the pace. Test card wrote at 780 KB/s.
- Whether `sdmmc_write_sectors()` returns only once the card has finished
  programming (believed; ESP-IDF's source was not read), which is what makes
  a write's acknowledgement safe.
- An exFAT card: the Mac can read it, though PxOS cannot. Drive mode does
  not look at the file system at all.
- What the Mac leaves on the card. A Mac that mounts a FAT volume is
  believed to write its own hidden files to it (`.fseventsd`,
  `.Spotlight-V100`, `._` files beside copied ones); PxOS ignores files
  outside `/pxos/` but has not been checked against them.
