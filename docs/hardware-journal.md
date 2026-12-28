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

## 2026-12-26 — Web fetch, the Browser and covers

Recorded by the coordinator on one X4 Pro over USB, with developer mode's
taps and screenshots ([developer-mode.md](developer-mode.md)), on builds
b274 and b275. A network was already saved on the device.

Wi-Fi and the fetch ([web.md](web.md)):

- `wifi probe` joined in 2.1 s at -38 dBm. Internal RAM free went from
  188 KB to 138 KB with the radio joined.
- `web fetch https://hckrnews.com`: status 200, the TLS handshake 1.1 s,
  16.7 KB on the wire, 78 KB written to the card. Other handshakes took
  0.3 to 2.4 s, the longer ones on ECDSA chains.
- From Home, a fetch began with 156 to 175 KB of internal RAM free and
  bottomed at 62 to 75 KB. Inside the Browser with the radio already on it
  began at 93 KB and bottomed at 23 KB on a 1.4 MB page, and at 28 to 40 KB
  on smaller ones. Nothing failed. The fetch task's 16 KB stack kept at
  least 11.2 KB free.
- Loaded: hckrnews.com, news.ycombinator.com, en.wikipedia.org, lobste.rs,
  www.theguardian.com (1.4 MB), blog.rust-lang.org. text.npr.org answered
  403 to this device's User-Agent.

The certificate check:

- On b274, example.com, www.cloudflare.com and simonwillison.net were
  refused with `tls_error=-12288 tls_flags=ffffffff`. Each server ends its
  chain with a root in its cross-signed form, signed by an older root that
  has left Mozilla's list, and ESP-IDF's bundle callback looks up only
  that older signer.
- With that fixed, expired.badssl.com loaded: the framework's mbedTLS is
  built without date checking, so nothing looked at a certificate's dates.
- On b275, with the project's own callback and its date check
  ([web.md](web.md#certificates)): those three sites load; expired.badssl.com
  is refused with flags 1, untrusted-root.badssl.com and
  self-signed.badssl.com with 8, wrong.host.badssl.com with 4.

The Browser ([browser.md](browser.md)):

- A tap on a story in hckrnews.com's list had the article on screen 2.3 s
  later: 1.6 s to join, 0.3 s for the handshake, 72 ms to read the page.
- Go to… with the keyboard, flicks up, down and left (a page drew in about
  56 ms), the Save ribbon, Add Bookmark and a bookmark's fresh fetch all
  worked. A refused site showed its alert and left the list as it was.
- Developer mode's taps need a pause between them: a second `dev tap` sent
  within the first one's 80 ms is refused with `reason=touch_down`.

Books' covers ([reader.md](reader.md)):

- The library's first page made 9 covers in 0.34 to 1.25 s each, about
  5.2 s in all, on the main loop, the first time only. They read well in
  1-bit.

Not done: the sleep screen's Pictures and Book cover choices, the gray
pass at sleep and in a book's picture view, Cancel during a fetch, the
radio's 3 minute hold, and how link taps feel under a finger.

## 2026-12-27 — Flashing through a service on the Mac

A program on the Mac that wraps esptool 5.3.0 (`--no-stub`) and opens the
port as [serial-log.md](serial-log.md) says wrote app0 and otadata, the
same two regions `scripts/flash.sh` writes, minus the Drive image. The
device ran b289 `52bab63`.

- Before any write, `chip-id` and `flash-id` reached the ROM loader
  through the USB Serial/JTAG reset (ESP32-S3 rev v0.2, 16 MB, quad in
  eFuse), and two full 16 MB reads matched. Each read took about 4 min.
- Four writes of the b289 image already in app0 (2436416 bytes), with
  `otadata-ota0.bin`, after a read of the partition table matched
  `dist/partitions.bin`. Erasing took about 3 s, writing 27.3 to 28.7 s
  (680 to 713 kbit/s), and esptool's hash check passed each time. From
  the start to the first boot line it was 37 to 39 s.
- After each write, the port reopened in time to catch the boot line,
  `ui: boot ... build="b289 52bab63"`. A read opened about 10 s after a
  reset found `ui: log dropped ... lines=84` and the boot lines gone.
- Opening and closing the port with DTR set, then RTS cleared, never
  reset the device: `ui: alive t=` ran on across reads.
- Afterwards, a read of 0x0 to 0x410000 (the bootloader, partition table,
  NVS, otadata, app0 and app1) matched the earlier full read byte for byte.

Not done: a different image, a write that fails partway, and the strap
button.
