# X4 Pro hardware journal

This is the project's durable record of hardware observations and owner feedback. Record measured facts separately from assumptions. Keep device identifiers, raw flash backups and private logs outside the source repository.

## 2026-11-28 — First display bring-up

Goal: prove build → flash → boot → display before starting the organizer applications.

- Connected device identified as ESP32-S3 rev0.2, 16MB flash, 8MB PSRAM. Secure boot and flash encryption disabled.
- Two complete 16MB stock flash reads matched byte for byte. The esptool stub failed on flash reads; `--no-stub` ROM reads succeeded. ROM writes also succeeded.
- Actual partition layout differs from SDK examples: stock boots app0 at `0x10000`; app1 at `0x7f0000` was entirely erased. Filesystem is littlefs, not spiffs.
- Installed hello-world commit `05d2508` in app1. A generated, tested OTA entry in the second sector at `0xf000` selects it. Stock bootloader and application retained.
- Full post-boot flash readback confirmed no changed bytes outside app1 and the second OTA sector. Bootloader, partition table, NVS, stock OTA entry, stock application, littlefs and coredump unchanged.
- USB console confirmed `board=xteink_x4_pro controller=6 promoted=1 800x480`; display probe identified UC8279 and reported completed refresh; repeated heartbeats confirmed the loop running.
- Owner: “it works great”; the origin marker appears upper-right when the device is held upright.

Conclusion: working hardware build/flash/display loop with verified recovery backup. The marker anchors orientation but alone does not establish handedness or touch mapping.

## 2026-11-29 — Portrait and touch probe

Firmware commit `16aae18`, SHA-256 `c15aafb7d50c89f6fd89e50ae8afe57b2b84d9df890ae1f3b4ca4bae6bf7ff76`. Flashed app1 only; esptool verified write hash. No bootloader/partition/OTA rewrite.

### Hardware evidence

- Display native geometry 800×480; logical portrait geometry 480×800.
- GT911 responded at I²C address `0x5d`.
- Saved FreeInk mapping: swap axes, no panel-X flip, panel-Y flip (`S-Y`), panel ranges X 0..799 and Y 0..479. With the portrait transform, logical portrait coordinates equal raw touch coordinates for this device.
- First recorded pass had 3/5 hits: the input sequence registered top-right, center, bottom-right, bottom-left, center, while the expected sequence began top-left, top-right. It does not establish a mapping fault; retain this observation rather than silently discarding it.
- Second and third passes each recorded **5/5 hits**, `sdk_fits=1`, uniquely fitting `S-Y`.
- Second pass raw coordinates in target order: `(100,96)`, `(389,98)`, `(392,689)`, `(104,693)`, `(240,391)`.
- Third pass: `(104,96)`, `(393,98)`, `(384,687)`, `(93,691)`, `(239,391)`.
- Owner: “layout looks great. crosshairs all land in the middle (with finger tap human accuracy)”. This confirms usable visual layout and coordinate alignment, not laboratory accuracy.
- Logged fast-refresh calls took **596 ms** for each of these taps. Boot full-refresh call took **1612 ms**. These are blocking driver-call durations, **not finger-to-visible-feedback latency**.

### Offline evidence

- Coordinator independently ran host tests: 432191 checks, zero failures. The subagent reported a slightly different count; use the independently observed count for this invocation.
- Current host harness tests shared geometry/rendering with sanitizers and produces screen images from the firmware's rendering code. It is not yet an interactive device simulator.

### What remains unverified

- Exact raw coordinate extrema (center-target taps do not measure the edges).
- Finger-to-visible latency, ghosting over longer sessions and typing ergonomics.
- Home-pad restart behavior by owner confirmation.
- Power/sleep/wakeup, RTC alarms, storage durability and frontlight behavior.

## Development direction

Use desktop simulation and deterministic screenshots for most UI/application development, then compare representative states and interactions on the actual X4 Pro. Simulation must reuse production application/rendering logic where practical, not a separately maintained visual mock. Hardware remains authoritative for display waveform behavior, input latency, power and peripheral correctness.

The headless simulator ([simulator.md](simulator.md)) runs the firmware's own `main.cpp` and rendering on the Mac. Its results are offline evidence and are recorded in [dev-journal.md](dev-journal.md), not here.

## 2026-11-29 — microSD card

Recorded by the coordinator with the organizer's boot check and Test card
(details in [sd-card.md](sd-card.md#on-the-device)):

- A 2 GB card formatted FAT16 mounted in 588 ms on the first attempt.
- Test card wrote 64 KB at 780 KB/s and read it at 1488 KB/s.
- The "16 GB" card bundled with the device first timed out, then returned
  an unknown CSD version. It was replaced with the 2 GB card.

## 2026-12-07 — Drive mode, the probe's sessions

The coordinator's notes from the drive mode probe (a serial `drive start`
command in PxOS, since replaced by the Drive app and its own image,
[drive.md](drive.md)) on one X4 Pro, with the 2 GB FAT16 card, on a Mac:

- `drive start` moved the USB PHY to OTG at run time. The serial port went
  away, and the card mounted on the Mac as a 2 GB FAT16 volume.
- The first build's session ended by itself 17 s into a 10 MB `dd`, as
  `idle`: the poll compared its own `millis()` with a later one taken by
  the USB task, and an unsigned difference wrapped. Inside the card, 3.9 MB
  went at 539 KB/s. Fixed offline; the later sessions ran on the fix.
- With the Mac's screen locked (2026-12-08), three sessions each ended as
  `eject` 2 s in, before a volume appeared: the Mac's log showed
  loginwindow's mount approval answering no and ejecting the disk. macOS
  refuses external mounts while its screen is locked.
- With the Mac unlocked (2026-12-08): the volume mounted within seconds; a
  10 MB copy wrote in 24.0 s (0.42 MB/s, with `sync`) and read back after
  a remount in 15.3 s (0.65 MB/s), checksums matching; the session lived
  through the write and ended `end=eject seconds=78 errors=0 ejects=1`.
  Inside the card: reads 1843 KB/s, writes 706 KB/s.
- Left mounted and untouched with a 1 minute idle limit, the session ended
  `idle` at 62 s, after the Mac had written 128 KB of its own; the volume
  vanished while mounted, which the Mac takes as an unsafe removal. The
  Mac did not suspend the bus in that minute. `diskutil verifyVolume`
  found the card clean after each session, and the partial file from the
  first was 0 bytes.
- Not done: a cable pull without an eject.
