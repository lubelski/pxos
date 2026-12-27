# Development journal

Decisions and offline findings, newest last. Hardware observations go in
the [hardware journal](hardware-journal.md), not here. Nothing in this file
is hardware evidence.

## 2026-11-29: Headless simulator (branch `opus/headless-simulator`)

Goal: run the portrait touch probe on the Mac with scripted taps, saved
screens, and checked results, from the firmware's own code. Setup, commands,
and limits are in [simulator.md](simulator.md).

**Decision: host stand-ins for the SDK headers, not crosspoint-simulator.**
The reference simulator implements CrossPoint's `HalGPIO`/`HalDisplay`, and
its `.cpp` files need CrossPoint's `GfxRenderer`, logging, and network headers
to compile. Its `EInkDisplay` and `InputManager` are empty stubs. This
firmware calls FreeInk's `EInkDisplay` and `InputManager` directly, and SDL2
is not installed. The project took its script grammar and coordinate
convention and wrote stand-ins for the headers the firmware calls. Evidence
with file names is in [simulator.md](simulator.md#why-not-crosspoint-simulator).

**Decision: compile `src/main.cpp` itself, unchanged.** The alternative was
to move the loop logic into a pure module first. Compiling the real file
keeps one copy of the arming, refresh, and log logic, at the cost of
stand-ins that match each SDK call's signature. No firmware source changed
for the simulator.

**Decision: FreeInk's real `BoardConfig.h` on the host.** It compiles with
three small stub headers, so the touch profile the simulated firmware reads
is the SDK's own `XTEINK_X4_PRO`, not a copy.

**Decision: virtual time.** The clock moves only on `delay()` and on a
simulated refresh, which blocks for the durations measured on the unit
(1612 ms full, 596 ms fast). Runs are deterministic, so log lines can be
matched exactly, including timing fields.

**Finding: a second finger during a fast refresh is merged, not
rejected.** Reproduced in the `tap-during-refresh` case. If tap 1 lifts and
a second finger lands within the 596 ms refresh, the first poll afterwards
still sees a contact, so FreeInk's driver reports no release and no press.
The second tap produces no `tap` or `ignored` line, only an `up` whose
`last_raw` is the second finger. Believed from reading `pollGt911` at
`de19f15` and reproduced in simulation. Not observed on the device.

**Finding: the host-test check count depends on the PNG folder.**
`test_probe` reports 432,191 checks without a folder argument and 432,204
with one (13 checks on the screen writes). This explains the "slightly
different count" noted in the hardware journal for 2026-11-29. Checked by
running the test from `db0e66e` both ways.

**Change to the host tests.** The PNG writer moved from
`test/host/test_probe.cpp` into `test/host/portrait_png.h` so the simulator
writes the same bytes. The 4 reference screens are byte-identical before and
after.

Verified offline on this branch:

- `scripts/sim_test.sh`: 6 cases and 12 further checks pass. 5 simulator
  screens equal the host test's renders byte for byte.
- `scripts/host_test.sh`: 432,204 checks, 0 failures.
- `scripts/build.sh` from a clean `.pio/build`: firmware builds with 0
  warnings, 412,936 bytes flash and 26,456 bytes static RAM, the same as
  before. `esptool image-info` reports a valid checksum and hash.
- No device access was performed; the attached reader was left on its verified touch-probe firmware.

## 2026-11-29: Simulator input validation (review of `25f8f00`)

Coordinator review of `25f8f00` found that `parseUint` in `sim/sim.cpp`
used `std::stoul` and cast the result to `uint32_t`. A value past 32 bits
either threw (uncaught, exit 134) or wrapped, and a TAP coordinate of
4,294,967,295 narrowed to `int` -1, which passed the upper-bound-only
screen check.

**Fix.** `parseUint` now accumulates digits in 64 bits and rejects anything
past 2^32 - 1. TAP coordinates are checked against the portrait size before
the cast to `int`. The due time (segment start + `<ms>`) and release time
(due + hold) are summed in 64 bits and exit 2 if they pass 2^32 - 1 ms.
`--max-ms` is capped at 2^31 - 1 so the clock cannot wrap before the max-ms
check fires. Limits are documented in `sim/sim.cpp` and `simulator.md`.

**Tests.** `scripts/sim_test.sh` gained 16 CLI cases that check the exit
code and the stderr message: malformed, negative, and oversized numbers in
TAP, HOME, `<ms>`, `--max-ms`, and `--wait-timeout-ms`, taps off each edge,
due and release overflow, an invalid WAIT regex (exit 2), a WAIT timeout
(exit 1), and a run with no QUIT (exit 3).

Verified offline:

- `scripts/sim_test.sh`: the 6 cases, 12 further checks, and 16 CLI cases
  pass.
- The same script against the `25f8f00` `sim.cpp` fails 7 of the 16 CLI
  cases (exits 0, 3, or 134 where 2 is expected), so the tests catch the
  reported bug.
- `scripts/build.sh`: firmware builds with no warnings or errors. The
  firmware does not compile `sim/`, so this only confirms nothing else moved.
- No device access was performed. No window was opened.

## 2026-11-29: Coordinator verification

- Independently rebuilt the embedded firmware after the simulator integration, then reran the simulator suite. Both succeeded.
- Inspected the generated successful-pass PNG: upright portrait layout, five filled targets with crosshairs, HITS 5/5, MAP OK, FIT S-Y.
- Reviewed the host runner and test script, requested the input-validation fix above, and independently reran the complete suite at `e50d324`: all 6 scenarios, 12 comparison/count checks and 16 negative CLI tests passed.
- Five simulator screenshots match the existing host-rendered reference images byte for byte. This checks shared software rendering, not physical panel appearance.
- The simulator is headless only today. It supports the agent development/test/screenshot loop; it is not an interactive desktop app or CPU/peripheral emulator.
- The rapid-tap/refresh finding remains an inference from the driver and simulator, not a device result. Preserve that distinction when summarizing it.
- At completion of this verification, source was committed locally and publication/license choices were pending.

## 2026-11-29: Public source publication

The owner authorized publication as `lubelski/x4-pro-organizer` on GitHub.
The initial public change is a snapshot of the verified source and journals,
not a push of the exploratory local history. Earlier abbreviated commit IDs
in these journals identify local development milestones and may not resolve
in public history.

Reviewed the tracked-file inventory and prior history for private device
state. No raw flash backups, device identifiers, credentials, or session
logs are included. Replaced a local checkout path with its upstream URL and
updated the README to reflect the verified hardware touch test. The source
license remains unselected; public visibility is not an implicit license grant.

Source code, tests and pinned SDK are unchanged from the verified simulator
branch. Publication goes through a task branch and pull request; no direct
push to the default branch.

## 2026-11-29: Vendored FreeInk SDK and one shared toolchain

Two problems with working in git worktrees. A worktree with the FreeInk
submodule checked out could not be removed with `git worktree remove`, even
after `git submodule deinit`, so finished worktrees piled up. And each
worktree that ran `build.sh` downloaded its own 5.4 GB PlatformIO toolchain.

The owner chose to vendor the SDK code, documented. `third_party/freeink-sdk/`
now holds the four libraries the firmware links (`BoardConfig`,
`XteinkDetect`, `InputManager`, `FreeInkDisplay`, without their `test/`
folders) and the SDK's `LICENSE` and `NOTICE`, unchanged, at the same commit
the submodule pinned (`de19f15`). About 1.3 MB instead of the 42 MB SDK.
`VENDORED.md` there records the upstream, commit, paths, and local patches
(none). `scripts/update-vendored-freeink-sdk.sh COMMIT` produced the tree and
is how it changes from now on. `package.sh` reads the SDK commit for
`MANIFEST.txt` from `VENDORED.md`.

`InputManager.cpp` includes `<Logging.h>`, which the SDK has only under test
stubs. It does so only under `FREEINK_TOUCH_TMA525C`, `FREEINK_DEVICE_EEGO_A4`,
and GT911 with `FREEINK_GT911_INT_WAKE`. None is on for the X4 Pro, and the
build succeeds without one.

In a worktree, `build.sh` now links the main checkout's `.pio-core/` (found
through `git rev-parse --git-common-dir`) and points `PLATFORMIO_CORE_DIR` at
it. See "Worktrees share one toolchain" in `build.md`.

Verified offline:

- `sim_test.sh` and `host_test.sh` pass.
- `build.sh` succeeds from a worktree, installing the toolchain only into the
  main checkout's `.pio-core/` (5.4 GB).
- Against a build of the parent commit with the submodule, using the same
  toolchain: `bootloader.bin` and `partitions.bin` are identical,
  `firmware.bin` differs in 67 bytes (the build time string, the ELF SHA-256
  in the app descriptor, and the trailing checksum and hash, as described in
  "Reproducibility"), and the disassembly of `firmware.elf` is identical.
- A fresh worktree of the branch ran the simulator and the build with the
  shared toolchain, and `git worktree remove` then removed it without force.
- No device access was performed.

## 2026-11-29: Launcher and Preferences, v0.1 (branch `opus/launcher-and-preferences`)

Goal: the organizer's shell, built from the Figma design "Remaster v2": a
launcher, the bottom bar and menus every screen shares, and Preferences with
the General and Buttons panels, running in the simulator with scripted tests
and screenshots, and building as firmware. What it does, the refresh policy,
the gray values and the departures from the design are in
[launcher.md](launcher.md).

**Decision: one tone byte per pixel, presented in one of two modes.** Screens
draw anti-aliased shapes and text into a 480x800 portrait buffer of tones
(384 KB, in PSRAM on the device). Presenting thresholds it to the 1-bit panel
frame (Mono) or quantizes it to FreeInk's 4-level absolute planes (Gray4).
The mode is chosen in `src/ui/config.h`. The few places where the design
depends on gray (button fills, soft shadows, the scroll track) ask the
surface which mode it is in and draw the 1-bit form instead: no fill and a
hard 1-pixel shadow, as design option C. The alternative, drawing straight
into the 1-bit frame, would have needed a second set of drawing code for gray.

**Decision: Inter rasterized ahead of time, not at run time.** A host tool
(`tools/fontgen.cpp`, with the vendored `stb_truetype.h`) writes 15 face and
size pairs as 4-bit coverage bitmaps into `src/ui/fonts.cpp` (1.1 MB of
source, 206 KB of flash in the firmware). The TTFs are downloaded at a pinned SHA-256
by `scripts/generate_fonts.sh` and not committed. Text boxes are laid out as
Figma does: the box top plus the font's ascent is the baseline, and the line
heights match Figma's "normal" (36 px at 30 px, for example).

**Decision: icons drawn from the design's geometry.** Each of the 23 icons is
the Figma shapes' coordinates, relative to its cell, as rounded rectangles,
ellipses, round-capped lines and triangles. The Calendar icon shows today's
day.

**Decision: the probe stays, as its own env.** The probe's `main.cpp` moved
to `src/probe/probe_main.cpp` and builds as `x4pro-probe`. The simulator
builds it as `x4sim-probe`, and its six cases and byte-for-byte checks still
pass unchanged. `src/main.cpp` is now the organizer.

**Decision: the organizer uses the SDK's touch profile.** The probe read raw
coordinates and applied the profile itself. The organizer lets
`InputManager` apply the S-Y profile and turns the panel point upright with
`probe::panelToPortrait`, the pairing the probe confirmed on hardware.

**Decision: settings in NVS, one versioned record.** 22 bytes: a magic, a
format version, the clock, auto-off and the four button choices, then a
CRC-32. A record that is short, damaged, of another version, or out of
range is ignored and the defaults are used. It goes in the device's existing
`nvs` partition, which the stock firmware also uses (see Limits in
launcher.md).

**Finding: a tap while an app opens is lost.** Opening from an icon blocks
for two fast refreshes, about 1.2 s. In the simulator, a Home tap 500 ms
after the icon merges with the first contact and Memos stays open
(`ui-tap-during-refresh`). Same mechanism as the probe's finding, over a
longer window. Inferred from the driver and reproduced in simulation. Not
observed on the device.

**Finding: at 120 px, "10" and "00" do not fit Set Time's drawn boxes.**
Inter Bold's advance widths are 133 px for "10" and 162 px for "00", against
120 and 160 px boxes drawn around "9" and "41". The boxes are widened in
code (launcher.md, departures).

**Change to the simulator.** Three runners from one `sim/sim.cpp`. A new
`KEY:LEFT|RIGHT[,hold]` step drives the side keys. The display stand-in
models FreeInk's absolute grayscale calls, and SHOT writes 8-bit gray PNGs
after a gray pass. A `Preferences` stand-in keeps NVS in memory. The gray
pass's time is not known and is modeled as 1612 ms, the measured full
refresh. The quit line gains `gray_passes=` only when there were any, so the
probe's checks are unchanged.

**Change to the host tests.** `test/host/portrait_png.h` gained an 8-bit
gray writer for the planes. The probe's four reference screens are byte for
byte the same as the committed ones in `docs/screens/`.

Verified offline on this branch:

- `scripts/host_test.sh`: test_probe 432,204 checks and test_ui 73,719
  checks, 0 failures, both with ASan and UBSan.
- `scripts/sim_test.sh`: the probe's 6 cases, 12 checks and 18 CLI cases,
  and the organizer's 4 cases in each mode plus `ui-tap-during-refresh`,
  with 20 screens equal to the host renders byte for byte and 14 count
  checks. All pass.
- `scripts/build.sh`: the organizer builds with no warnings, 642,428 bytes
  flash and 26,544 bytes static RAM. The Gray4 build and the `x4pro-probe`
  env also build with no warnings.
- No device access was performed. Nothing has run on the X4 Pro.

## 2026-11-29: Launcher label options in Preferences (branch `opus/text-options-in-prefs`)

Goal: smaller text under the launcher's icons without losing legibility.
The owner tries choices on the device and judges by eye, so Preferences
gains a few of them rather than every setting. What the panel offers and
why is in [launcher.md](launcher.md#launcher-label-text).

**Decision: a Text panel with four rows.** Size (16, 18, 20 px), weight
(Medium, SemiBold, Bold), spacing (Normal, Wide: 1 px more between
letters), rendering (Standard, Hinted, Dark). It is drawn like the Buttons
panel, with a Default button, and a preview of four launcher cells.

**Decision: the defaults are v0.1's labels.** Nothing has been seen on the
glass yet, so flashing this build changes nothing until a choice is made.
The launcher at the defaults equals v0.1's byte for byte, in the host
renders and in the simulator (`ui-text`'s last screen against
`ui-*-launcher-page1.png`). Once the owner picks a style, that becomes the
default.

**Decision: launcher labels only.** The rest of the UI's text is 22 to 30
px, where stem widths matter less, and changing it would need a set of
sizes per role. The preview in the panel uses the same drawing code as the
launcher.

**Finding: Inter's own hinting does not even out stems in 1-bit mode;
FreeType's auto-hinter does.** Inter 4.1's TTFs carry TrueType
instructions (`fpgm`, `prep`, `cvt`). With FreeType's interpreter in mono
mode, "Security" at 16 px Medium still had a 2 px and a 1 px stem in "u",
as the unhinted Standard cut has. With `FT_LOAD_FORCE_AUTOHINT` both are
2 px, and so are the stems of "r", "i" and "t". Seen in ASCII dumps of
the Mono output, not on the device. Hinted therefore uses the auto-hinter.

**Decision: Dark doubles the coverage.** Mono cuts at half coverage, so
Dark's cut falls at a quarter. Same outlines and advances as Standard, so
the two compare directly. It is heavier, and at 16 px it can make a 3 px
stem beside a 2 px one.

**Decision: FreeType only at build time, under the FTL.**
`scripts/generate_fonts.sh` downloads FreeType 2.13.3, checks its SHA-256,
and compiles only TrueType, sfnt, the auto-hinter, psnames, the two
rasterizers, and the two base files they call (`ftmm.c`, `ftgzip.c`), with
the module list in `tools/fontgen-ftmodule.h`. No FreeType code is in the
firmware or the simulator. The tarball's hash matched between GNU Savannah
and SourceForge. Its GPG signature was not checked (no `gpg` here).

**Decision: settings format 2, and format 1 still loads.** The record grows
by the four label choices to 26 bytes. A 22-byte format 1 record, as v0.1
saves it, decodes with the default labels, so flashing this build keeps a
device's clock and buttons. `main.cpp` now reads the record at its stored
length.

**Cost in flash.** 27 label fonts (3 sizes, 3 weights, 3 renderings) of 35
characters: 75.3 KB. The full-ASCII Medium 20 font is gone, since the
launcher was its only user: 8.8 KB. Fonts grow from 205 KB to 272 KB. The
app grows from 642,428 to 710,800 bytes of flash (both built here from
their commits), with 26,552 bytes of static RAM (8 more).

Verified offline on this branch:

- `scripts/generate_fonts.sh` runs from a clean `.pio/fonts/` download and
  gives the same `fonts.h` and `fonts.cpp` twice in a row.
- `scripts/host_test.sh`: test_probe 432,204 checks and test_ui 79,608
  checks, 0 failures, with ASan and UBSan. The new checks: the format 2
  round trip, each label choice out of range rejected, a format 1 record
  loading with default labels, every app name's letters present in all 27
  label fonts, Hinted glyphs fully 1-bit, Dark covering at least what
  Standard does, tracking widths, and the Text panel's taps, saves and
  Default.
- `scripts/sim_test.sh`: all cases pass, now with `ui-text` in both modes.
  Sixteen screens in each mode equal the host renders byte for byte.
- `scripts/build.sh`: the organizer builds with no warnings. The Gray4
  build also builds.
- The host renders of every v0.1 screen but the panel picker's popup (which
  now lists Text) are byte for byte those from `main`.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: v0.2, menus and the device bar (branch `opus/v0.2-menus-and-device-bar`)

Goal: answer the owner's first look at v0.1 on the device. Closing a menu
with a full refresh was too strong, a dropdown's top border doubled the
menu bar's rule, dropdowns had no visible shadow, and the bar along the
bottom should be configurable. The design is page "v0.2" of the Figma file,
which the owner approved; every "Needs decision" card was built as
proposed. What it does is in [launcher.md](launcher.md).

**Decision: a fast refresh on close, full on every 5th.** One constant,
`kFullRefreshEveryNthClose` in `src/ui/app.h`. The count is of closes since
the last full refresh, and every full refresh (boot, leaving an app, the
5th close) starts it again, since the full one is what clears the ghosts.
"Leaving an app" is the screen changing away from an app: Home from an app,
or Options > Preferences from another app. The launcher is not an app, so
opening Preferences from the launcher's menu is a close.

**Decision: one action list, side buttons outside the swap.** The design's
caption says every picker offers the same actions, and its side button
rows read "Page up" and "Page down" while slot 4 reads "Up". With one list
and every control in the swap, the default arrangement would put Up in two
places. So the swap rule covers the five slots and the bottom button, the
side buttons may repeat any action, and their rows name Up and Down as
v0.1 did.

**Decision: v0.1's buttons map onto the new controls.** Format 3 stores
eight controls (30 bytes). A format 1 or 2 record's Applications, Menu bar,
Page up and Page down become Home, Menu, Up and Down. The side buttons keep
theirs, the bottom button takes the Home pad's through the swap rule on the
default bar, and the Menu button's is dropped. v0.1's shipped buttons load
as v0.2's defaults exactly (a host test checks this). The alternative,
falling back to the default buttons, would lose a remapped side button for
no gain.

**Finding: choosing Nothing can drop Home.** The design's card says Home
"cannot be lost" because choosing an action swaps it. Nothing has nothing
to swap with, so choosing Nothing on the control that holds Home drops it.
Built as designed, not guarded: the title tab, Options > Preferences and
the Buttons panel's Default still reach it. Raised with the coordinator.

**Decision: the dropdown's box starts under the rule, its rows stay put.**
The box is drawn from y 56 with left, right and bottom borders only. Its
items keep v0.1's places, so the design's 2x detail and the hit areas are
unchanged. In Mono the shadow was already the buttons' hard 1 px one; with
the top border gone, it now reads as the design's corner detail. In Gray4
dropdowns and popups take the buttons' tight shadow (0 2 4, 30%) instead of
v0.1's 0 8 24 at 35%.

**Drawing time.** On the device, v0.1 drew a screen in 130 to 200 ms and
the alert box in 630 ms. Most of a dialog's cost is computing coverage for
every pixel of its large rounded rectangles. `fillRoundRect` now sets the
pixels well inside the shape directly, and `strokeRoundRect` skips those
well inside its inner edge; both are where the coverage is exactly 1 or 0,
so every host render is byte for byte the same. Measured on the Mac, not in
the simulator (whose clock does not count drawing), with `App::draw` built
`-O2` and averaged over 200 draws:

| Screen | Before | After |
|---|---|---|
| Launcher, Mono | 0.334 ms | 0.253 ms |
| Memos, Mono | 0.162 ms | 0.119 ms |
| Memos with the alert box, Mono | 1.151 ms | 0.285 ms |
| Memos with the menu, Mono | 0.378 ms | 0.183 ms |
| Preferences with Set Time, Mono | 1.488 ms | 0.375 ms |
| Memos with the menu, Gray4 | 0.612 ms | 0.424 ms |

How that carries to the ESP32-S3 is unknown: the device's ratio between an
alert and a plain screen (about 3 to 4) is smaller than the Mac's (about
7), so something else, perhaps writing the 384 KB tone buffer in PSRAM,
costs more there. The boot line's `draw_ms` on the device will tell.

**Addition: the build id.** At the owner's request, the launcher shows
which build is running beside the battery, `b<commit count> <short hash>`
with `+` for uncommitted changes. The firmware's comes from git at each
build through a generated header that only `main.cpp` includes, so a new
commit recompiles one file. The simulator's is a fixed `sim`, which keeps
its screenshots stable. The boot line and `dist/MANIFEST.txt` carry it too.
The manifest's first line, which still named the touch probe, now names
the organizer.

**Cost in flash.** The app grows from 710,800 bytes (as the Text panel's entry records it, not rebuilt here) to 713,004 bytes of flash;
static RAM is unchanged at 26,552 bytes. No new fonts: the build id uses
Inter Regular 20 px, which the alert body already uses.

Verified offline on this branch:

- `./scripts/host_test.sh`, `./scripts/sim_test.sh` and `./scripts/build.sh`
  pass.
- New simulator cases `ui-refresh`, `ui-swap` and `ui-up-centered`, in Mono
  and Gray4.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: Refresh and tap probe (branch `opus/refresh-and-tap-probe`)

Goal: measure on the device the two facts that decide how the Memos
keyboard redraws, which nothing has measured yet: how fast a windowed
refresh of the cursor line is, and whether taps are lost during a refresh.
How to run it and read the log is in [refresh-probe.md](refresh-probe.md).

**Decision: its own env, not a mode of the organizer.** `x4pro-refresh-probe`
builds `src/refresh_probe/` and the probe font only. The organizer's source
filter now excludes `src/refresh_probe/`, and its build is unchanged
(713,004 bytes of flash). The screens, tests and log lines are pure C++
behind a small `Device` interface, so the host tests run the same code
against a fake panel.

**Finding, from reading the driver: a window saves only waveform time, and
maybe little of it for a portrait line.** `Uc8279X4Driver::displayWindow`
uploads the whole framebuffer before the waveform and again after it,
about 48 ms each at the X4 Pro's 10 MHz SPI clock, whatever the window. The
window narrows only the waveform's scan (PTL). The panel's gates run along
portrait x, so a full-width portrait line spans every gate. If the waveform
time follows the gates, the cursor line saves little against a fast
refresh, and a narrow column saves a lot. The timing test includes a half
line, a one-character cell and a 24 px column to tell. Believed from the
code, not measured.

**Finding, from reading the driver: nothing outside the window may change
before a window refresh.** The driver drives only the window, then records
the whole framebuffer as the panel's old plane. A pixel changed outside the
window is never drawn and is not seen as a change later either, until a
full refresh. The probe draws only inside the window between window
refreshes, and a host test checks it before every one. The keyboard has to
keep the same rule.

**Finding, from reading the SDK: there is no async window refresh.**
`displayWindow` always blocks. `displayBufferAsync` refreshes the whole
screen. So the probe tests touch during a window refresh another way: in
the polled mode, FreeInk's busy-wait slice hook (called on every 1 ms step
of a BUSY wait past 20 ms) reads the GT911 every 5 ms. Touches read there
are queued and drawn after the call returns, because the driver uploads
the framebuffer again after the wait.

**Decision: a second count from the GT911's INT line.** An interrupt
handler on GPIO 10 counts edges and groups them into bursts, so taps made
while the firmware is stuck in a refresh leave a count that does not depend
on polling. FreeInk leaves the pin a plain input in this build. Whether one
burst is one tap is unknown; the owner's own count is the reference.

**Change to the probe font.** `src/probe/render.cpp` gains `. , : = ( )`.
The touch probe draws none of them; its four reference screens are byte for
byte the same as those in `docs/screens/`.

Verified offline on this branch:

- `./scripts/host_test.sh`: `test_refresh_probe` 772 checks, 0 failures,
  with ASan and UBSan. Two deliberate breakages (a pixel drawn outside the
  window, the framebuffer changed during a blocking refresh) each failed it.
- `./scripts/sim_test.sh` and `./scripts/build.sh` pass. The
  `x4pro-refresh-probe` env builds with no warnings, 423,144 bytes of flash
  and 27,744 bytes of static RAM, and `esptool image-info` reports a valid
  image. The `x4pro-probe` env still builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: Memos, the docked keyboard and flash storage (branch `opus/memos-and-keyboard`)

Goal: make Memos the first real app, typed on the docked keyboard of the
design's row 1b and kept in flash, and take the owner's change to the
Buttons panel. What it does is in [memos.md](memos.md); the buttons are in
[launcher.md](launcher.md#the-device-bar).

**Decision: one function and one flag for the per-keypress refresh.** The
App returns `Refresh::CursorLine` only when nothing but the cursor's row
changed since the last draw: not the keys, the scroll bar, another row, or
the minute in the device bar. The refresh probe's reading of the driver
says a windowed refresh never draws a change outside its window, so the
App is strict about it. `main.cpp` sends it to `showCursorLine()`, which is
a fast refresh of the whole screen unless the firmware is built with
`X4_UI_LINE_REFRESH_WINDOW=1`.

**Decision: queue every input; read touch during a refresh only with the
async flag.** Taps and key presses go into a queue in `main.cpp`, and
everything queued is applied before one refresh shows it. With blocking
refreshes (the default) the queue changes nothing a user would see: the
touch driver is not polled while a refresh blocks, so a tap that starts
then is still merged or lost. With `X4_UI_ASYNC_REFRESH=1` the firmware uses
`displayBufferAsync()` and polls every 5 ms while the panel refreshes. In
the simulator, "hello world" at a tap every 150 ms keeps 3 of 11 characters
blocking and all 11 async. The device default stays blocking until the
refresh probe has tried the async path.

**Finding, from the SDK and the probe's reading: the two flags pull apart.**
`displayWindow()` has no async form, so a windowed line refresh blocks
touch again for its length. The windowed runner shows it works when typing
is slower than the refresh; the async runner shows the queue working with
whole-screen fast refreshes.

**Decision: files in littlefs, one record per memo, through a small
`RecordStore`.** The pure `MemoBook` writes records through an interface;
the device's store is files under `/memos` (write `<name>.new`, rename over
the record), the host tests' is a map, and the simulator's `LittleFS`
stand-in keeps files in memory or in `--flash-dir`, so a second run is a
restart. Format version and CRC per record, so a damaged one is skipped,
not fatal. A book record holds the next id, and its absence is what makes a
first run, so deleted placeholders stay deleted.

**Decision: mount first, format only on failure.** If the stock firmware
left a littlefs filesystem the firmware can mount, its files stay. If not,
formatting erases the 80 KB partition and nothing else. The owner said the
stock backup is not needed. The boot log reports which.

**Decision: Home kept by refusing, with an alert.** The owner's direction:
duplicates are fine and a Home control is required. The swap rule is gone;
`setControlAction` refuses a change that would take Home off the last
control and the panel shows "Home is needed. Give Home to another control
first." The other form offered, leaving the other actions out of that
control's list, would not say why. A saved record from v0.2 with no Home
now loads with Home on the bottom button. v0.1 records load as before,
through the old swap kept just for that.

**Finding: a font's glyphs must be listed in code order.** The keyboard's
18 px subset was first given as " #+=0123…", and `findGlyph`'s binary
search then missed letters. The subset is sorted now, and a host test
checks the order of every new font.

**Cost.** Four fonts: Inter Regular 26 (memo text), Medium 24 (keys),
SemiBold 18 (the word keys' 23 characters) and Bold 38 (one "?"). The app
grows from 713,004 to 801,492 bytes of flash and static RAM from 26,552 to
30,168 bytes; LittleFS is linked for the first time.

Verified offline on this branch:

- `./scripts/host_test.sh`: test_ui 82,623 checks (82,732 with a PNG folder), 0 failures, with ASan
  and UBSan, including the record format, seeding, restarts, damaged
  records, a refusing store, the keyboard's geometry, wrapping, and which
  refresh each edit asks for.
- `./scripts/sim_test.sh`: every case passes in Mono and Gray4, plus the
  async and windowed runners and the two-run restart. 24 screens per mode
  and 2 more in Mono equal the host renders byte for byte.
- `./scripts/build.sh` builds with no warnings.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: Faster typing, a grid keyboard, async by default, one Done (branch `opus/typing-latency-and-done`)

Goal: after the owner's first typing session on the device ("the typing is
pretty rough"), cut the time from a keypress to its refresh, make the
background refresh the default, and make Done behave the same with the
keyboard open or not. The coordinator's reading of that session's log,
given in the brief (the log itself is not in this repository): each
keypress spent about 300 ms in `draw_ms` before its refresh started, then
the panel was busy about 570 ms; the keyboard screens drew in 300 ms, the
same memo without the keyboard in 135 ms, the list in 113 ms; 53 of 70
taps arrived during a refresh and keys batched 2 to 4 a refresh. The
panel's time cannot be cut (the refresh probe found a windowed refresh
saves about 40 ms); the drawing can.

**Decision: redraw only the cursor's line.** `App::draw()` takes
`keepUnchanged`: when the surface still holds the last draw and nothing
but the cursor's line has changed (what `Refresh::CursorLine` already
meant), it draws the whole screen clipped to the line's 56 px band. Every
drawing call in `gfx` honours a clip rectangle, so the band ends exactly as
a whole draw would leave it, without per-screen redraw code to keep in
step. `presentMono()` takes a rectangle too and converts only those bytes.
The App tracks whether anything else changed since the last draw (any
input asking for more than a line, a new minute in the device bar), and
draws the whole screen then. The host tests draw this way before every
keypress they make and check the result against a whole draw, tones and
panel bytes, byte for byte, in both render modes; a test types tall and deep
glyphs, symbols, a wrap and a return through it.

**Decision: draw ahead while the panel is busy.** With the async refresh,
inputs that arrive during a refresh are applied and drawn into the tone
buffer and the framebuffer at once, and the next refresh starts as soon as
the panel is free, with only what arrived since left to draw. FreeInk
allows it: in this single-buffer build `displayBufferAsync()` streams the
framebuffer to the panel and copies it into its own 48 KB shadow before it
returns, and the end of the refresh syncs the panel's previous-frame plane
from the shadow, not the framebuffer (`FreeInkDisplay.cpp` lines 742 to
806, and `Uc8279X4Driver.cpp`'s `displayStart` and `displayFinish`). Every
path without the shadow refreshes blocking, so the panel is never busy
there when the firmware draws. A line refresh whose draws were not all of
one band (two rows changed across the drawing ahead) is shown as a whole
fast refresh, so a windowed refresh never misses one. A launcher icon's
second step still waits for its own refresh.

**Decision: async refresh is the default.** `X4_UI_ASYNC_REFRESH` is 1
unless built with 0. The device ran it in the typing session above. The
simulator's `x4sim` is now that build, `x4sim-blocking` replaces
`x4sim-async`, and the scenarios written for one input per refresh wait
past the refresh their last input started (700 ms, 1700 after a full
refresh) before the next tap, since with drawing ahead two inputs inside
one refresh are shown together.

**Decision: one Done.** Done in the memo's button row saves and goes back
to the list on the memo's page, with the keyboard up or not, as Palm's
Memo Pad did. The Keyboard slot is how to close the keyboard and stay in
the memo; it still saves. When the store refuses the write, the "Not
saved" alert opens over the list.

**Decision: the keyboard is a grid.** The owner, through the coordinator:
"when keys each have their own border, it's quite busy. can we use single
stroke 'dividing lines' between keys? and let's make those lines gray not
full black", and no key-press feedback for now. Keys have no frames; 1 px
dividers run between rows, across the screen, in the middle of the 6 px
between them, and between neighbours in a row, on the left key's right
edge, from line to line. Gray4 draws them light gray. Mono has no gray, so
they are every other pixel black. The dock's 4 px black rule stays: it is
the keyboard's edge, with Done and Details just above it. Caps lock is
still a black key with a white label; one capital is gray in Gray4 and a
3 px frame around the shift key in Mono, the one framed key on the
keyboard.

**Speedups that change no pixel.** A rounded rectangle's skipped interior
is now a cross (a tall box clear of the corners left and right and a wide
one above and below) instead of the box clear of the corners on every
side; every skipped pixel is at least 1 px inside the shape, where the
coverage is exactly 1 or 0. Text blends through a 16 x 256 table built
from the same never-inlined function `blend()` uses, so the two agree to
the bit. `presentMono()` builds each panel byte whole from eight rows read
side by side instead of clearing bits one pixel at a time. A memo's
wrapped lines are kept until its text changes. Every render outside the
keyboard and the Done screens is byte for byte what it was on `main`.

Measured on the Mac with `./scripts/draw_bench.sh` (new: `-Os` as the
firmware builds, no sanitizers, averaged over 300 ms), `main` against this
branch:

| What | Before | After |
|---|---|---|
| Launcher, whole draw | 369 us | 334 us |
| Memos list, whole draw | 157 us | 96 us |
| Memo reading, whole draw | 218 us | 114 us |
| Memo with the keyboard, whole draw | 706 us | 123 us |
| The keyboard alone | 487 us | 9 us |
| Presenting the whole screen to the panel's bytes | 204 us | 100 us |
| A keypress on the cursor's line: tap, draw, present | 915 us | 18 us |

On the device, the brief's three screens (113, 135 and 300 ms against 157,
218 and 706 us here) fit about 59 ms plus 0.36 ms per Mac microsecond. The
59 ms is believed to be mostly FreeInk's upload of the previous frame at
the end of the last refresh (about 60 KB at 20 MHz), which `draw_ms`
included and which is now logged on its own as `sync_ms`. If the slope
carries over, a line keypress now draws in under 10 ms, and a whole-screen
keypress (a wrap, shift) in about 80 ms, down from 300 ms. That is a
belief until the device's log says so.

**Cost.** Static RAM grows from 30,168 to 34,336 bytes, 4 KB of it the
glyph table. Flash grows from 801,492 to 802,588 bytes.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan,
  including a band draw checked against a whole draw at every keypress the
  tests make, in Mono and Gray4.
- `./scripts/sim_test.sh`: every case passes in `x4sim` (async, the new
  default), `x4sim-gray`, `x4sim-blocking` and `x4sim-window`. Screens that
  changed: the keyboard screens (the grid), and the screens after Done in
  a memo with the keyboard up (now the list). All others are byte for
  byte as on `main`.
- `./scripts/build.sh` builds with no warnings.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: A first look at the microSD card, and Preferences > Storage (branch `opus/sd-card-probe`)

Goal: find out whether the X4 Pro's microSD card works (mount, read,
write) before designing storage around it, without risking the owner's
files on it. The full description is in [sd-card.md](sd-card.md).

**Decision: ESP-IDF's sdmmc host and FatFs, as Arduino-ESP32 ships them,
one layer below `SD_MMC`; not the SDK's `SDCardManager`.** `SD_MMC.begin()`
powers the slot once with no retry, cannot tell no card from a failed read
from an exFAT card, and takes a `format_if_mount_failed` flag. Vendoring
`SDCardManager` would add SdFat from the PlatformIO registry and the SDK's
742-line manager for a probe that needs one mount and one file. What this
gives up is exFAT: Arduino-ESP32's FatFs is built with `FF_FS_EXFAT 0`
(read in the framework's `ffconf.h`), so an exFAT card is reported, not
mounted. If the owner's card is exFAT, SdFat is the next step.

**Decision: the safety rules are in the shape of the code.** The pure
module (`src/storage/card.cpp`) decides what to read and write and talks to
the card through `storage::CardDriver`, which has no format call. Every
path written comes from `kCardFolder`, the device driver refuses others,
and the model card used by the host tests and the simulator counts any
request outside the folder. The simulator exits 4 if there is one.

**Decision: the mount sequence is FreeInk's.** `SdmmcBlockDevice::begin`
upstream (not vendored) power-cycles GPIO5 (active-low: high 80 ms, low
120 ms), initializes, and reads sector 0, retrying the whole sequence up
to four times, and its notes say holding GPIO5 high breaks every read.
`sdmmc_card.cpp` does the same with the profile's pins (1-bit, CLK 41,
CMD 42, DAT0 40, pull-ups, 40 MHz).

**Decision: check before the App starts.** The boot check runs in
`setup()` after the memo partition mounts and before the App takes its
clock base, so the device bar's time and every scenario's timing are as
before. It costs boot time instead: about 200 ms per attempt, so at least
800 ms with no card. Measured on the device it is `mount_ms`.

**Decision: the model card keeps its own clock.** Its times (made up:
writes at 400 KB/s, reads at 1200 KB/s; the 200 ms power cycle is the
firmware's own delay) do not move the simulator's clock, so the existing
scenarios and their screens are unchanged and the `ui: sd` lines are exact.

**Finding: FatFs's directory type is `FF_DIR` in ESP-IDF**, renamed from
`DIR` to avoid the clash with POSIX `dirent.h`. Found by the first
firmware build.

**Cost.** Static RAM 43,472 bytes, flash 874,048 bytes, from `build.sh`.
Against the 34,336 and 802,588 the previous entry reports, about 9 KB of
RAM, mostly FatFs's volume and file objects (a 4 KB sector buffer each),
and about 70 KB of flash for FatFs and the sdmmc driver. Not measured
against a fresh build of `main`.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan,
  including the new `test_storage` (boot-sector types at the FAT12/16/32
  cluster-count edges, a check of each model card, Test card passing and
  failing at each step, a card put in or taken out after boot, and no
  request outside the folder in any of them).
- `./scripts/sim_test.sh`: every case passes, including `ui-storage` with
  each model card in Mono and the FAT32 card in Gray4. Its screens equal
  the host renders byte for byte.
- The host renders, against `main`'s (from `git archive origin/main`):
  118 compared, and only the panel picker's popup differs, in both modes,
  because it now lists Storage.
- `./scripts/build.sh` builds with no warnings from this project's code.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: Storage and clock probe (branch `opus/storage-and-clock-probe`)

Goal: before the storage design (littlefs in internal flash as the one
store, a plain-text copy of each record on the card) is built, measure on
the device how long hundreds of small record files take to create and
scan on each volume, what a reset in the middle of a save leaves on each,
and whether the board's clock chip works. A separate env,
`x4pro-storage-probe`. How to run it and read it is in
[storage-probe.md](storage-probe.md).

**Decision: the littlefs scratch area is the last 6 MiB of `app0`,
0x1F0000 to 0x7EFFFF.** The memo partition (80 KB) cannot hold 1,000
files, and repartitioning is a separate step. The owner allowed using the
stock slot on this test device. Taking its end, not its start, leaves the
first 1.9 MB of the stock image as it is, and the area ends where `app1`
begins. 6 MiB holds 1,000 files of up to 2 KB (about 4 MB, a 4 KB block for
each file over the inline limit) with room left. The probe refuses the area
unless it runs from `app1` and the table's `app0` is the OEM one; the
range is fixed by `static_assert`s.

**Decision: mount it through esp_littlefs's VFS with a copied partition
record.** The probe copies `app0`'s `esp_partition_t`, changes its
address, size, type and label, and passes it as `conf.partition`. The
framework's littlefs library calls only `esp_partition_read`, `_write`,
`_erase_range` and `_find_first` (read from its symbols with `nm`), so it
never looks the record up in the table. Not chosen: calling littlefs
directly, because the framework ships no `lfs.h` and its config struct's
layout would have to be guessed; and `esp_partition_register_external`,
which is believed to refuse a range that overlaps a partition in the table
(not checked here). Through the VFS the probe pays what the organizer's
`LittleFS` would.

**Decision: the card through the organizer's own driver.** `Card::check()`
powers and mounts it; the probe's file calls go through a new
`storage::sdmmcFatPath()`, which applies the driver's rule (inside
`/x4-pro-organizer`, no `..`) before the probe's own (inside
`/x4-pro-organizer/probe`). The helper is compiled only with
`X4_STORAGE_PROBE`, which only the probe's env sets: with it in the
organizer's build, the compiler stopped specializing `cardPath` and the
image grew 12 bytes. Without it the organizer's symbol table is identical
to `main`'s build.

**Decision: on FAT a save removes the old record before renaming.**
FatFs's `f_rename` returns `FR_EXIST` rather than replace. Write and sync
the temp, remove the record, rename the temp. The gap between the last two
leaves the record missing with a complete temp, which the check reports as
`recoverable`. littlefs's rename replaces in one commit, so there it is a
plain rename.

**Decision: the committed counter lives in NVS, written after both
volumes have the save.** The check needs to know which save was in flight
at the reset. RTC memory was the other place, but a USB reset of the chip
is believed to clear it; NVS is designed to survive power loss. It costs
one NVS write per save.

**Decision: a `crash report` command.** After a USB reset the device
re-enumerates, so a host can miss the boot's check lines. The probe keeps
the last check and logs it again on request; the host script asks for it
after every reset.

**Decision: a read-only FAT check of the whole card.** Lost clusters belong
to no folder, so the check reads the whole FAT and walks every folder from
the root. It writes nothing and logs no names. It needs the FAT in memory
(PSRAM): 128 KB for the 2 GB FAT16 card, and it refuses a FAT over 4 MB.

**Decision: never format at boot.** A volume that will not mount after a
reset is the finding. The scratch area is formatted only when a test needs
it and finds no littlefs there (the first run finds stock image bytes), or
on `lfs format`.

**Finding: the SDK's clock chip.** `BoardConfig.h` at `de19f15` gives the
X4 Pro a BM8563 (PCF8563-compatible) at 0x51 on the touch bus SDA 39 /
SCL 38, 400 kHz, with the CW2017 gauge at 0x63 and the GT911 at 0x5D or
0x14 (lines 1977 and 2034-2038), and turns its Rtc library on for the X4
Pro (lines 372-376). No two addresses clash. The brief's "around line
1535" is the M5Paper S3's profile, whose comment compares its bus to the
X4 Pro's. Line numbers and quotes are in storage-probe.md.

**Finding: the framework's littlefs settings** (its `sdkconfig`): 512-byte
cache, 128-byte lookahead, block cycles 512, mtime on (an attribute
written at each close). littlefs's inline limit is believed to be the
smaller of the cache and an eighth of the block, so files up to 512 bytes
live in their folder's metadata and larger ones take a 4 KB block each.

**Cost.** The probe: static RAM 45,440 bytes, flash 549,792 bytes. The
organizer: 43,472 and 874,048, as before.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan,
  including the new `test_storage_probe` (16,896 checks): the record
  format against every cut of a record; the timing steps and their failure
  paths; the crash check against model volumes in a littlefs style and a
  FAT style that lose power at each call of a save, then the repair;
  stale, torn, missing, impossible and foreign records; the FAT check on
  FAT12, FAT16 and FAT32 images built in the test, with and without an
  MBR, clean and damaged; the clock's registers and dates; the probe's
  boot, buttons, commands and screens; 60 random resets in a row. Three
  deliberate breakages were each caught.
- `./scripts/sim_test.sh`: every case passes.
- `./scripts/build.sh` and `./scripts/build_storage_probe.sh` build with
  no warnings from this project's code.
- `scripts/storage_probe_crash.py --self-test` passes.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-11-29: The organizer's flash layout, the never-format rule, Restart, and a time limit on the card check (branch `opus/organizer-flash-layout`)

Goal: give the organizer's records the internal flash, several MB of it, as
the one store, now that the owner has approved discarding the stock
firmware on this test device; make sure the firmware can never format a
partition that has held data; add Restart to Preferences; and make sure a
bad microSD card cannot hold up boot. The move itself is for whoever has
the device: "Moving to the organizer's layout" in
[x4-pro-bringup.md](x4-pro-bringup.md).

**Decision: the layout.** `nvs` (0x9000), `otadata` (0xE000) and
`coredump` (0xFE4000) stay where the OEM table had them. Two 2 MB app
slots at 0x10000 and 0x210000, so OTA A/B stays possible; the organizer
is about 0.9 MB. Everything between them and coredump is `data`, littlefs,
0x410000, 0xBD4000 bytes (11.83 MiB, 3,028 blocks). App slots are on
64 KB boundaries and data on 4 KB, which `gen_esp32part.py` enforces.

**Decision: keep the stock bootloader.** It reads the table at 0x8000
and otadata at 0xE000, where they stay, and it has booted this firmware
from the OEM `app1`. Writing ours would trade a working bootloader for an
untried one and make the rollback to stock longer. Nothing in the move
writes 0x0.

**Decision: the move is two writes, table and app first, the erase
second.** The first leaves a device that boots the organizer from `app0`
with its data partition still holding the OEM layout's bytes, so the
firmware shows its "can't be read" alert and formats nothing: the rule
checked on the device before anything is erased. The second writes 0xFF
over `app1` and the data partition. esptool's `erase-region` needs the
flasher stub, which fails on this unit, so the erase is a write of a file
of 0xFF bytes, which compresses to almost nothing. If the second write
stops part way, the device still boots and the half-erased partition is
left alone.

**Decision: otadata for the move is both sectors at once.** Seq 1, state
valid, in the first (boots `app0`) and the second erased: the state the
stock device was found in, so nothing from the OEM layout's otadata
survives. `make_otadata.py` gained `--assume-erased` and `--full` for it.
`verify_otadata_idf.sh` reports, with IDF v5.5.1's and v5.5.5's own code,
that it boots `ota_0`, and boots `ota_1` with the existing 0xF000 sector
added, which is how a probe build now runs from `app1`.

**Decision: the mount policy in its own pure module**
(`src/storage/data_mount.h`). Mount as it is; if that fails, read the
whole partition, and format only if every byte is 0xFF; otherwise write
nothing, log why, and tell the person: "Storage can't be read. Nothing was
erased." It replaces `mountStorage()`'s format-on-any-failure. A
partition that has held littlefs is never all 0xFF again (its superblock
is at the start), so this is the design's "never auto-format a partition
that has held user data" without having to remember which partitions
have. The scan stops at the first byte that is not 0xFF, so only a blank
partition is read through, once.

**Finding: Arduino's `LittleFS.format()` does not erase the partition.**
It calls `esp_littlefs_format`, whose `format_from_efs` calls only
`lfs_format` (relocations of the framework's `libjoltwallet__littlefs.a`,
esp_littlefs 2.0.0: `lfs_unmount`, `lfs_format`, `lfs_mount`, no
`esp_partition_erase_range`). So the first boot's format writes a few
blocks, not 11.83 MiB.

**Decision: Restart in Preferences > Storage,** as a button beside Test
card that opens an alert, not in the panel picker, which holds only
panels. The firmware restarts once the alert's close has reached the
panel, after unmounting the data partition and closing NVS. The alert
says the clock goes back to the time last set, since the organizer keeps
its time in Preferences and does not read the clock chip yet. In the
simulator `esp_restart()` ends the run with exit 0.

**Decision: the card check's 2 s limit is enforced in the driver.** The
check stops starting attempts with under 300 ms left, but one attempt
alone could exceed the limit: ESP-IDF v5.5.5 waits up to 1 s per command,
polls a card's power-up for up to 3 s and its readiness for up to 5 s
(`sdmmc_cmd.c`, `sdmmc_sd.c`). Every SD command goes through the host's
`do_transaction`, which `sdmmc_card_init` copies into the card, so the
driver wraps it: during the check each command gets only the time left
and fails at once after the deadline, and IDF's loops stop on those
failures. Test card's own I/O runs without a deadline. The boot line
gained `gave_up=` (`none`, `attempts`, `time`).

**Decision: the storage probe refuses its scratch area on the new
layout.** Its range was the OEM `app0`'s last 6 MiB, now `app1` and the
data partition. It now checks the table first (`app0` must be the OEM
7.875 MB one), so it says `scratch=refused reason=app0_not_as_expected`
and its card and clock tests still run. It had already run; moving its
littlefs tests onto the data partition is not done. The refresh and
storage probes' manifests and docs now flash them to `app1` (0x210000)
with the 0xF000 sector, beside the organizer, and back with
`otadata-ota0.bin`.

**Cost.** The organizer: static RAM 43,536 bytes, flash 876,776 bytes
(from 43,472 and 874,048). The scan's 4 KB buffer is allocated only while
it runs; as a static it had cost 4 KB of RAM.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_storage`: the mount policy against a model partition (mounts as
  is; blank, then formatted; one non-0xFF byte at the first, last and
  chunk-edge offsets, never formatted; a read error; no partition; a
  failed format; a damaged filesystem left alone), and the time limit with
  a card that never finishes initializing and one whose free-space count
  takes 5 s. New in `test_ui`: Restart's alert, Cancel and Restart; the
  boot alert and "Can't be read" for an unreadable partition; Size and
  Free "Not read". Only the Storage panel's renders changed (the Restart…
  button, and "of 11 MB").
- `./scripts/sim_test.sh`: every case passes, including `ui-restart`
  (also between the two memo persistence runs), `ui-storage-unreadable`
  (`--flash-unreadable`, where a format would exit 5), and `ui-storage`
  with the `stall` and `slow-fat` cards.
- `./scripts/build.sh`, `./scripts/build_storage_probe.sh`,
  `./scripts/build_refresh_probe.sh` and `pio run -e x4pro-probe` build
  with no warnings from this project's code. `package.sh` checks the
  built table's offsets against the manifest's.
- `scripts/test_make_otadata.py` (15 tests) and `verify_otadata_idf.sh`
  on the new otadata images.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the stock bootloader accepts the new
table and boots `app0`; that the ROM loader's erase of 14.5 MB finishes
inside esptool's timeout; how long the first boot's blank scan takes; that
the deadline wrapper bounds a real card that stalls.

## 2026-11-29: The power button, sleep and wake (branch `opus/power-button-and-sleep`)

Goal: the device behaves like a handheld organizer. Press power and it
sleeps, press again and it is back where it was, and it sleeps by itself
when left alone, so the battery lasts more than a day on a desk. Full
description, the log lines, and how to flash a sleeping device are in
[power.md](power.md).

**Finding: the SDK has no power-off for the X4 Pro.** Its `power` field
holds only GPIO1, which `BoardConfig.h` (2040-2048) calls the "master
peripheral-rail enable", not a battery latch, unlike the C3 X4's GPIO13
("Driving it LOW is the battery power-off", 1065-1071) or the PaperS3's
GPIO44 pulse (1507-1510). So a long press (3 s) sleeps as a short one
does, and GPIO1 stays high through sleep. The power button is GPIO3,
active-low with a pull-up (1961-1967); the touch rail GPIO2 and the card
rail GPIO5 are both active-low (1977-1981, 1952-1960); STAT is GPIO21,
high while charging (1969-1974, 2055). `InputManager::prepareForDeepSleep()`
does nothing for the GT911 (`InputManager.cpp` 281-331). The rest, with
lines, is in power.md.

**Decision: two stages, light then deep after 60 minutes, both woken by
GPIO3 only.** Light sleep uses a GPIO level wake, which leaves the pin in
the GPIO matrix; deep sleep uses ext1 on GPIO3 low with the pull-up kept
in the RTC domain, and `releaseSleepPins()` gives the pin back at the next
boot. Light sleep can be built out with `-DX4_POWER_LIGHT_SLEEP=0`, in
case waking the touch controller turns out to be unreliable. The touch
rail goes off in both stages, as the brief asked, and comes back with
`InputManager::begin()`, the SDK's own power-and-reset sequence.

**Decision: a press counts when the button comes up.** The wake is the
button's level, so a sleep armed while it is held would wake at once. The
button is read raw and debounced here (30 ms), not through
`InputManager`'s debounced state: after a light sleep that state is stale
for a poll or two, and the wake press would have read as a new press. The
press that turned the device on or woke it is ignored until the button is
up.

**Decision: the sleep record in RTC memory, the memo in flash.** Typing in
progress is saved through the same commit Done uses, before sleep, so the
record only names the memo: 47 bytes with a CRC (`power::SleepRecord`),
in `RTC_DATA_ATTR`. A deep-sleep wake restores the screen from it; any
other boot, or a record that does not decode, starts at the launcher.

**Decision: the clock across a sleep from the clock chip's difference.**
The organizer's clock was set by hand and ran on `millis()`, which a deep
sleep resets. The chip's RTC timer survives it but runs from the internal
RC oscillator (`CONFIG_RTC_CLK_SRC_INT_RC=y`), which drifts. The BM8563 is
a crystal, but nobody has set it. Its difference across the sleep needs no
setting: the firmware reads it at sleep and at wake, uses the difference
when both reads are good and it is within twice the timer's plus two
minutes, and the timer otherwise. It never writes the chip. The clock is
carried to the millisecond, so whole-second truncation does not drift it
slow by half a second a sleep.

**Decision: no card check on a wake.** The card is unmounted and its slot
powered off before sleep. After a wake its status is "Not checked" and
Test card checks it first, so a wake never waits up to 2 s for a card.

**Decision: Auto-sleep replaces Auto-off.** The row and its stored byte
were there, unused. The choices become 1, 2, 5, 10 minutes and Never, as
the brief asked; a stored 3 loads as 5, so no record is rejected and no
one gets a shorter wait than they chose. The settings format is unchanged.
Charging counts as activity, so unplugging starts the whole wait.

**Decision: the sleep screen.** "Asleep since", the time in Set Time's
120 px digits with am or pm beside it, the full date, the battery when the
gauge answers, and "Press the power button to wake." under a rule. No
title tab and no device bar, since nothing on it answers a tap. A time on
e-paper that does not change reads as the time now, so it says it is the
time it went to sleep.

**Simulator.** `POWER[:hold]` steps; `sim/power_board.cpp` models the
board's calls. The script runner became `runDueSteps()`, which the
light-sleep model calls while the firmware sleeps. Deep sleep writes RTC
memory next to `--flash-dir` and ends the run, and the next run boots as
the wake. New options: `--battery`, `--charging`, `--clock-chip none`,
`--slept-ms`.

**Cost.** The organizer: static RAM 43,936 bytes, flash 894,788 bytes, from
43,536 and 876,776 in the last entry.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New
  `test_power`: the button (short, long, debounce, the wake press ignored
  while held and when already up), auto-sleep for every choice, Never, held
  off, and across the 32-bit wrap of `millis()`, the clock chip's
  registers (STOP, VL, bad BCD, dates that do not exist), the time asleep
  from the chip or the timer, and the sleep record (round trip, every
  flipped bit, every value out of range). New in `test_ui`: the sleep
  screen (with and without the battery, pm), sleep from a menu, from
  typing (saved, keyboard closed), from an empty new memo (thrown away),
  the wake, and the restore on a new App (a memo, its second page, a
  deleted memo, a Preferences panel, a placeholder, a page past the
  last), the clock to the millisecond, and the settings byte (10 loads,
  3 loads as 5, 4 is refused). New in `test_storage`: `Card::powerDown()`
  and Test card after it.
- `./scripts/sim_test.sh`: every case passes, the new ones listed in
  [simulator.md](simulator.md#test-cases). The sleep screen, the launcher
  after a wake, the Auto-sleep picker, the memo after a wake and the sleep
  screen without a battery equal the host renders byte for byte.
- `./scripts/build.sh`, `./scripts/build_storage_probe.sh`,
  `./scripts/build_refresh_probe.sh` and `pio run -e x4pro-probe` build
  with no warnings from this project's code.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that GPIO3 wakes both stages and nothing else
does; that the GT911 comes back every time after its rail was off; that
the I2C bus is usable while the GT911 is unpowered on it; what the CW2017
reads at 0x04 without its profile uploaded by this firmware; that the
BM8563 answers and keeps time; that RTC memory keeps the record through
deep sleep; the USB port's behavior in light sleep; the current in each
stage, and whether GPIO1 should stay high in deep sleep.

## 2026-11-29: Keyboard polish from the first trial (branch `opus/keyboard-polish`)

Goal: four changes the owner asked for after typing on the device:
standard-width A and L, icons on shift, space, return and delete, no shift
lock, and a Preferences setting to show lowercase letters, off by default.
How the keyboard behaves now is in [memos.md](memos.md).

**Decision: a tap in the blank half key goes to the end key.** A and L were
45 px boxes already; with no divider outside them they read as 76 px keys.
They now have a divider where a neighbour's would be. The half key beyond
is drawn blank, and `keyHit()` still sends a tap there to the nearest key,
A or L, as phones do. Ignoring those taps was the other choice; it would
turn a near miss at the screen's edge into nothing typed.

**Decision: shift on is the inverted key, in both modes.** One capital was
a gray key in Gray4 and a 3 px frame in Mono; caps lock was black. With
caps lock gone, shift on takes the black key and a white arrow, the
strongest of the three looks, and the same in both modes.

**Decision: the icons are this project's own drawings,** a few 3 px strokes
each in `icons.cpp`, centered on a pixel's center so their straight strokes
cover whole pixels. No font glyphs are used. The SemiBold 18 font now holds
only the layout keys' characters (`123`, `#+=`, `ABC`). The letters key
reads `ABC` rather than `abc`, since the keys show capitals by default.

**Decision: Keyboard is the last panel, after Storage,** not between Text
and Storage. Storage's place in the picker is in its tests, its
simulator cases and the sleep record's panel number, and another branch is
changing Storage at the same time. Putting Keyboard last leaves all of
that alone. Moving it up is a one-line change to the panel list and the
coordinates of those tests.

**Decision: settings format 4,** one byte more (31) for the setting. A
format 3 record loads with it off.

**Cost.** The organizer: static RAM 43,936 bytes, unchanged, and flash
894,948 bytes, from 894,788.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_ui`: the second row's geometry and the taps at its ends in all
  three layouts; the end dividers drawn and the half keys blank; each icon
  inked inside its key with a 4 px margin in Mono and Gray4, and the
  inverted shift key with a white arrow; the letter keys under both
  settings (Off draws the same keys with shift on or off, On with shift on
  equals Off with shift on); shift once, then off, and tapped again to
  cancel; Preferences > Keyboard, its popup, and a memo's keyboard after
  it; settings format 4, a bad value rejected, format 3 loading with the
  setting off.
- `./scripts/sim_test.sh`: every case passes. New `ui-keyboard-options`
  in Mono and Gray4, whose five screens equal the host renders byte for
  byte.
- `./scripts/build.sh` builds with no warnings from this project's code.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the icons read at arm's length on the
glass in Mono, that the end dividers make A and L look like the other keys,
and that a tap just past A or L lands on them as intended.

## 2026-11-29: The sleep and wake lines reach the host (branch `opus/sleep-log-reaches-host`)

Reported from the device: with a host logging throughout, none of
`ui: input power`, `ui: sleep` or `ui: wake` arrived. The log had `alive`
lines, then the port went away, then came back after the wake, by which
time the wake's line had been printed with no one reading.

**Decision: keep the two lines and print them again, with the alive
line.** The fields of the last `ui: sleep` and `ui: wake` lines are kept in
RTC memory (`power::LastLines`, 640 bytes of `RTC_DATA_ATTR`) and printed
as `ui: last_sleep` and `ui: last_wake` after each `ui: alive` line for
five minutes after a boot or a wake. Storing the text, not rebuilding it
from the sleep record, keeps the fields exactly the originals', including
those the record does not hold (`press`, `held_ms`, `idle_ms`, `from`,
`charging`, `t`). The other choice in the brief, printing once when a host
opens the port, was not taken: the core's `HWCDC` has no event for it
(its events are bus reset, received and sent), and `if (Serial)` turns
true only once the driver sees the host read a packet, which needs a line
printed first. A line every 10 s for five minutes costs about 30 pairs of
lines per wake.

**Found by reading, and fixed: the last packet before sleep.**
`HWCDC::flush()` (Arduino core 3.3.x, `cores/esp32/HWCDC.cpp`) returns when
its ring buffer is empty. The ISR moves the ring into the 64-byte USB FIFO
one packet at a time, so the last packet is then still in the FIFO, not
yet read by the host. The ESP32-S3's register description says
`serial_in_ep_data_free` is 0 from `WR_DONE` until the host has read the
FIFO, so `power::board::flushLog()` waits for it, up to 100 ms. The light
sleep in the framework's `libesp_hw_support.a` references
`sleep_console_usj_pad_backup_and_disable` (the sdkconfig has
`CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG=y`), which is believed to
turn the USB pad off for the sleep, so that packet was lost.

**Found by reading, and avoided: `flush()` on a port not counted as
connected discards.** `HWCDC::flush()` calls `flushTXBuffer(NULL, 0)`,
which empties the ring buffer, whenever `isCDC_Connected()` is false. The
core's own comments say its plug check (`usb_serial_jtag_is_connected()`,
a tick hook watching start-of-frame packets) can flap false on a healthy
link. `flushLog()` gives that up to 100 ms to come back and otherwise
leaves the ring buffer alone. Text left there is kept through light sleep
in RAM.

**Not found: why `ui: input power` and `ui: sleep` were lost.** They are
printed before the sleep screen's full, blocking refresh, so the port is
up for a second or more after them, and the FIFO fix above does not
explain them. Beliefs, none checked: the host's logger lost text it had
received but not yet written when the port vanished (a buffered write, or
a read loop that polls), or the driver's ring buffer (256 bytes) dropped
them in a moment counted as not connected, when its write path discards
the oldest bytes to make room. `ui: last_sleep` covers the sleep line
either way. The next device run should note which of `ui: sleep`,
`ui: shown screen=sleep` and `ui: sd off` arrive.

Checked: `scripts/host_test.sh` (`test_last_lines`), `scripts/sim_test.sh`
(the launcher and deep-sleep scenarios wait for both lines, and the test
compares each with the line it repeats, including the sleep line across a
deep sleep), and `scripts/build.sh` without warnings. Not run on the
device.
## 2026-11-29: The record store, with Memos on it and a copy on the card (branch `opus/record-store`)

Goal: one store every app plugs into, whose records reach the card as files
a computer can read, as the first part of a first-party backup. Internal
flash is the one authoritative store; the card holds a copy and, in the next
PR, history. The design and its format are in [storage.md](storage.md).

**Decision: one file per app, saved by appending.** The storage probe found
that opening many small littlefs files is what is slow (500 files took 15 s
to scan), so each app's records are one file, read once at boot. A save
appends one entry for the record; when the entries no longer current
outweigh the current ones and pass 16 KB, a save rewrites the file whole
through a temp file and a rename. Rewriting on every save was the other
choice: simpler, but its cost grows with the whole store on every Done,
where an append costs one record. Both are safe on littlefs, which the
probe saw keep every file whole through 40 resets mid-save. The bench
(`bench 100`, `bench 500` over serial) times both ways on the device, so
the call can be checked against numbers.

**Decision: the index is built in memory at load, not kept at the front of
the file.** An index at the front would have to be rewritten on every
append, which undoes the reason for appending. Each entry carries the
record's id, rev, hash, title and lengths in a fixed header, so the one
sequential read at boot builds the index. A departure from the model's
wording ("the index at the front"), not from its aim (one read per app).

**Decision: ids are 8 random hex digits** (32 bits, from the chip's random
number generator), checked against every id held or deleted and not yet
forgotten. Short enough for 8.3 names on the card. Memo ids were already
32-bit numbers, so the sleep record's memo id and the App's code kept their
types. Memos moved in from the old files keep their old numbers.

**Decision: card marks are written with the next save.** A copy that reads
back right clears its record's "waiting" in memory; the mark reaches flash
with the next save, or before sleep or a restart. Writing each mark at once
would put a flash write on the main loop at arbitrary times, during typing
included. A restart before the mark is written costs nothing but a read:
the boot's catch-up finds the file right and marks it again.

**Decision: the card I/O runs in its own task, the store stays on the main
loop.** The main loop plans, and hands the worker each record's file bytes;
the worker never reads a collection or touches littlefs, and never uses the
I2C bus the clock chip shares with the touch controller. One lock covers
the card; the Storage panel reads a copy of the card's status, so drawing
never waits for it. In the simulator the worker runs between frames on the
model card's clock, so scenarios stay deterministic.

**Decision: a file edited on a computer is left alone.** A card file of the
store's revision whose content no longer matches its hash is counted as
`edited` and kept, since Import (next PR) is where such an edit is meant to
come in. A file of another revision is rewritten. A file without our header
is never written over or removed, at any name.

**Decision: the card is checked in the background after every wake.** The
power PR stopped wakes from checking the card, so copies would have waited
for Test card. Now the card copy checks it once the screen is up; if it is
the card that was in before the sleep, the waiting copies are written,
otherwise a full catch-up runs.

**Decision: a catch-up goes 24 records at a time.** Each record's file is
made from the collection when its batch is sent, so memory holds one batch
of files, not every record twice.

**Decision: a card that fails twice in one job stops it.** The first failed
write checks the card; a second in the same job is a card refusing writes,
and the rest waits for the next save, check or Test card. Without this, a
write-protected card would be checked once per record.

**Change to the simulator.** `--card-dir` keeps the model card's files in a
folder; `CARD:out` and `CARD:in` take it out and put it back; `SERIAL:text`
types at the console. The model card's files now follow FatFs's rules for
folders, renames and removals. `esp_random()` counts 1, 2, 3, so ids in the
simulator and the host tests are the old memo numbers. The littlefs
stand-in appends.

**Change to the sim checks.** The deep-sleep wake now logs one `ui: sd`
line (the background check) instead of none, and the write-fail card logs
four checks instead of two (the card copy's, after its first failed write
in each job). Memo ids in the log are 8 hex digits.

**Lost clusters, estimated.** The probe saw 1 to 3 lost cluster chains
after 40 resets during card writes. A reset leaks at most the clusters of
the file being written, one cluster for a record (32 KB on a typical 32 GB
FAT32 card). The cleanup is not built: it would write the FAT itself.

**Cost.** The organizer, built on main at `ed9e863`: static RAM 44,832
bytes, flash 952,892 bytes. The last entry with sizes (keyboard polish)
had 43,936 and 894,948; the sleep-log entry between them gave none.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New
  `test_store`: the record and card formats, saves and loads, unknown
  fields kept, id collisions, a damaged entry skipped, a torn tail, a file
  not ours left alone, a write failing at each step of an append and of a
  rewrite (old or new after a restart, never a mix), compaction,
  tombstones, the card copy after a save, the card taken out and put back
  and taken out partway through a job, writes failing partway and a card
  refusing them, every catch-up case against a model card, batches, sleep
  and wake, and the bench (the memos untouched). In `test_ui`: memos on the
  store, and the move from the old files (ids and order kept, a damaged
  file left, a cut-off run repeated, a refused write removing nothing, a
  book record alone seeding nothing).
- `./scripts/sim_test.sh`: every case passes, the new ones listed in
  [simulator.md](simulator.md#test-cases), with the card's folder checked
  file by file after them.
- `./scripts/build.sh` and `./scripts/build_storage_probe.sh` build.
- No device access was performed. Nothing here has run on the X4 Pro.

Believed, needs the device: that appending a few hundred bytes to a
littlefs file takes about as long as the probe's small-file create (tens of
ms) and a rewrite of 500 memos well over a second; that `std::mutex` and a
second task on core 0 behave with the SDMMC host as they do on the host;
that the boot's store load of a few hundred memos takes well under a
second; and that internal RAM holds every record's text at the counts
intended.

## 2026-11-30: The keyboard on every screen, Alphabetical, 4 to 6 bar slots, Scroll (branch `opus/keyboard-anywhere-and-bar-options`)

Goal: four things the owner asked for after the first trial on the device:
"the keyboard should always be open-able. opening it should shift the
viewport size"; "in palmOS the keyboard took on a abc sequence keyboard
could we build that?"; "add options for device bar for it to have 4, 5, or
6 slots"; and to "investigate a up-and-down (both triangles) where you
flick up over it to scroll up and flick down over it to scroll down". How
each behaves now is in [launcher.md](launcher.md) and [memos.md](memos.md).
A landscape rotation was asked for too; it is designed separately and is
not here.

**Decision: Preferences scrolls by drawing the panel shifted.** With the
keyboard open, each screen gets the 400 px a memo's editor has. The
launcher and the Memos list lay out fewer rows. Preferences instead draws
its panel unchanged into a window between the title row and the keyboard,
scrolled to its top or its bottom by Up and Down. The drawing layer gained
`Surface::setShiftY()`, which moves everything drawn by whole pixels, so
the shifted pixels equal an unshifted draw moved. Laying each panel out
again was the other choice; it would have meant changing the Storage
panel, which the record store's branch is rewriting, and it gives every
panel the same rule. Taps are moved back by the same shift, and popups
open over their row where it is drawn.

**Decision: what keys do off a memo.** The launcher takes letters only and
jumps to the page that holds the first app with that letter: the launcher
has pages, not a scrolled list, so "jump to the app" is its page. The list
takes any typing key and starts a memo with it, in the shift and layout it
was typed in, so Shift and the layout keys work there too. Elsewhere keys
log `ui: kb ignored` and change nothing.

**Decision: Done and Delete Memo close the keyboard; Home does not.** The
brief says the keyboard stays open across screen changes until closed, and
names Done as a way to close it. Delete Memo also ends the memo, so it
does as Done does. Sleep closes it on every screen, as it did in a memo.

**Decision: the Buttons panel's rows are 56 px apart, Bar slots first.**
Nine controls and the Bar slots row do not fit at v0.2's 68 px above the
Default button. At 56 px each row's 56 px hit area meets the next without
overlap.

**Decision: hidden slots keep their actions, and the Home rule counts only
what the device shows.** `hasHome()`, `setControlAction()` and the new
`setBarSlots()` take the slot count. A record whose only Home is on a
hidden slot loads with Home on the bottom button, as one with none did.

**Decision: settings format 5,** 34 bytes: nine controls (slot 6 before
the bottom button), Scroll allowed, then the slot count and the keyboard
layout. Formats 1 to 4 load with 5 slots, slot 6 Nothing and QWERTY.

**Decision: Layout's label sits where the other panels' labels end.**
"Alphabetical" does not fit after the long "Show lowercase letters:"
label, so the two rows of the Keyboard panel have different label edges.

**Decision: the Keyboard panel moves after Text, by its place in the list
only.** Once the record store's change had merged, the panel picker and
the Panel menu list General, Buttons, Text, Keyboard, Storage. Each panel
keeps its number (`App::PrefsPanel`), which the sleep record stores, so a
record written before the move still restores the panel it named; only
the list maps places to panels. Taps on Storage in the tests and
scenarios moved from the fourth item to the fifth.

**Decision: Scroll is decided on release, from the press point and the
last reported point.** The firmware already logged each release
(`ui: up ... held_ms ... last=x,y`); `main.cpp` now queues the release as
an input after the tap it ends, and `App::release()` classifies it
(`src/ui/flick.h`): at least 24 px up or down, more up or down than
across, at most 600 ms down. The press on a Scroll slot does nothing. A
release that ends a contact not started on a Scroll slot does nothing and
logs nothing, and releases are not counted as inputs in the batch lines,
so the logs of every other case are unchanged. The thresholds are guesses
sized for the bar: a flick down has at most 80 px before the glass ends.

**What the GT911 reports there, from the code, not the device.** FreeInk's
`pollGt911()` reads every contact's coordinates over the whole panel, the
bar included, and keeps the last sample after release (`touchUpPoint`,
and `getTouchPoint()` keeping x and y when `valid` clears). So a contact
that starts on the bar and moves up is followed onto the screen above,
and its last point is where the finger lifted. Moving down off the glass
should read as a release at the last point before the edge. The bottom
button is a key bit in the same controller's status byte, not a touch
coordinate; whether a flick down past the edge can press it is not known.
The FreeInk constants (`TOUCH_SWIPE_MIN_PX` 60, `TOUCH_SWIPE_MAX_MS` 700)
are for its own swipe detection, which the organizer does not use.

**Cost.** The organizer, on the record store: static RAM 46,256 bytes and
flash 956,100 bytes.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_ui`: the keyboard opened and closed on the launcher, the Memos
  list, a memo and Preferences; the launcher's letter jump (to page 2, a
  letter on the page already, a letter with no app); typing in the list
  starting a memo with a capital; a memo opened from the list ready to
  type in; Preferences' Buttons panel scrolled and a popup opened from its
  scrolled row; the launcher after opening and closing the keyboard equal
  to one never opened, byte for byte, in both modes; the Alphabetical key
  map against QWERTY's boxes, its layout names, Preferences > Keyboard >
  Layout, typing on it, numbers and back; Bar slots 4 and 6, hidden
  actions kept and restored, the Home refusal (by the count, and by a
  control while Home is on a hidden slot), Default; every action's icon
  clear of the slot edges at 80 px in both modes; `classifyFlick()` at
  each threshold's edge, and flicks, a tap, a slow drag, a release with no
  Scroll start, a flick with the menu open, and a side button set to
  Scroll; settings format 5, its bad values rejected, formats 3 and 4
  loading with 5 slots and QWERTY, and Scroll refused in format 4.
- `./scripts/sim_test.sh`: every case passes. `ui-keyboard` is new in
  place of the old alert case, and `ui-bar-slots` is new, with `FLICK`
  steps whose finger moves; both in Mono and Gray4. Nine more screens equal
  the host renders byte for byte. The flick lines are the same in the
  background-refresh Mono build and the blocking Gray4 build.
- `./scripts/build.sh` builds.
- Rebased on the record store (#18) and the sleep log change (#17): a memo
  started by typing in the list is saved through the record store's
  collection like any other (the host test reads it back from the store's
  files), and the release queued in `main.cpp` sits beside the card worker
  and the sleep log lines unchanged.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the shorter launcher and list read well
above the keyboard; that a flick on the bar is reported as the code above
says, with the release where the finger lifted; whether 24 px and 600 ms
suit real flicks (read the `ui: flick` lines); and whether a flick down
reaches the bottom button below the glass.

## 2026-11-30: The store off internal RAM, and compaction off Done (branch `opus/store-memory-and-compaction`)

The bench on the device (main at `d372e53`) showed two problems. At 500
records, free internal RAM fell to 2,432 bytes with about 7 MB of PSRAM
free. And a rewrite of 500 records took 1,386 ms, inside whichever save
crossed the compaction threshold. Details in
[storage.md](storage.md#memory).

**Finding (host): what held internal RAM.** malloc on the device puts
blocks of 4 KB or less in internal RAM. Every per-record block the store
made was smaller: each body, each node of the entry-size table and of the
table a load builds, each card file's bytes in a copy job. A new host
program, `test_store_memory`, counts every allocation by that rule. The
bench at 500 held 176 KB after its saves and 578 KB when its store part
ended, when three copies of the records are alive at once (saved, loaded
back, queued for the card). A boot's load of 500 memos held 172 KB for
good. Host sizes, 64-bit, so somewhat above the device's.

**Decision: an allocator seam, not a global setting.** The store's text
and containers (`store::Text`, `List`, `Map` in `src/store/memory.h`)
take their blocks from a function the device sets to PSRAM at boot.
Lowering `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` (or calling
`heap_caps_malloc_extmem_enable`) would have moved every small block in
the firmware, the UI's included, to slower memory, for a problem that is
the store's. The cost of the seam: a record's title and body are no longer
`std::string`, so a few call sites convert (`memos.cpp`, the tests); the
store's API takes `std::string_view`.

**Decision: compaction before sleep, or after a minute untouched.** No save
rewrites the file at the old threshold any more; `Collection::compactDue()`
says it is due, and `store::QuietCompaction` runs it. Before sleep it runs
after the sleep screen is drawn. After a minute without a touch or button
it runs for a device that does not sleep on its own (Auto-sleep Never, or
charging). A background rewrite was the other choice: it would put a
second writer on littlefs and locks around collections only the main loop
touches today, for the same result. The ceiling (dead entries above 4
times the live ones and 256 KB) keeps a save-time rewrite as a backstop
for a device that is never quiet.

**The bench's heap lines.** `bench_start`, `bench_saves`, `bench_done`,
`bench_card` and `bench_end`, and `ui: bench heap` with the bench's own
lowest free internal RAM, from ESP-IDF's local minimum monitor. A second
`bench` while one runs is refused.

**Cost.** The organizer, rebased on main at `511a352`: static RAM 46,320
bytes, flash 959,684 bytes (46,256 and 956,100 in the keyboard entry
above).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes. New in `test_store`: saves
  never compact at the threshold, `compactDue` before and after a restart,
  `compactIfDue`, the ceiling, `QuietCompaction`'s minute, busy, once per
  quiet spell and sleep, and the bench's heap steps in order with a card,
  without one and with no card in. New `test_store_memory`: the bench at
  500 peaks at 4 KB of internal RAM with the seam and 578 KB without; a
  boot's load of 500 memos holds none.
- `./scripts/sim_test.sh`: every case passes; `ui-bench` also checks a
  second bench is refused while one runs.
- `./scripts/build.sh` builds.
- No device access was performed.

Believed, needs the device: that `low_free` at 500 now stays near the
bench's starting free internal RAM (well above 100 KB); that PSRAM's
slower access does not show in save, load or draw times at this size;
that the sleep-time compaction delays the sleep by about the rewrite's
time and nothing else; that a touch during an idle compaction is the only
cost of the idle moment.

## 2026-11-30: A Full refresh action (branch `opus/rotation-full-refresh-action`)

The owner asked whether the device bar's slots could take a full refresh
("did we ever add 'full refresh' as an option for those slots as well?").
They could not. Full refresh is now the ninth action in every picker of
Preferences > Buttons. It comes before the turned orientation, whose
Rotation action will join the same list. How it behaves is in
[launcher.md](launcher.md#full-refresh).

**Decision: it refreshes whatever is open and changes nothing.** Home and
Menu act whatever is open; the other actions close an open menu or popup
from the bar and do nothing over a dialog. Full refresh joins Home and
Menu: an open menu, popup, dialog or keyboard stays open and is refreshed
with the screen under it. Its job is to clear ghosts from what is shown,
and closing the menu first would refresh a different screen from the one
the person asked to clean.

**Decision: format 5 stays.** Full refresh is stored as 8 in the same
control bytes, so the record's layout does not change and every record
saved before it loads unchanged. Firmware from before it refuses a record
that uses it (an action out of range) and starts from the defaults, the
same as a format number it does not know would give.

**Decision: its icon is a circular arrow turning clockwise,** the common
sign for reloading what is shown. The design has no icon for it. The
coming Rotation action will need a different drawing, such as the device's
outline with a turn arrow, so the two do not read alike.

**Change: the Buttons panel's lists are 552 px tall,** nine 60 px rows,
up from 492. A list stops 8 px above the device bar, so the bottom
button's list now starts at y 160, not 220, and bar slot 1's list
(Menu, its own action, over the row would start at 167) starts at 160
too, 7 px above where it would sit. The tap positions in the
`ui-buttons` and `ui-up-centered` scenarios and the host test moved with
it.

**Cost.** Static RAM 46,320 bytes and flash 963,780 bytes for the
organizer, on the PSRAM store (#20).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_ui`: the action's name, no control having it by default, settings
  format 5 round-tripping it on two controls, a tenth action value
  refused, format 4 refusing it; a tap on a slot set to it and a press of
  a side button set to it each asking for a full refresh with the screen
  drawn byte for byte as before; the count of closes starting again after
  it; a menu staying open through it; and, while typing, a whole-screen
  draw with the keyboard still open. Every action's icon, this one
  included, stays clear of an 80 px slot's edges in both modes.
- `./scripts/sim_test.sh`: every case passes. `ui-full-refresh` is new, in
  Mono and Gray4: slot 3 and the left button set to Full refresh through
  the panel, then in the long memo each gives a full refresh
  (`full_refreshes=4` in all: boot, leaving Preferences, the slot, the
  button). The memo's screen before and after equals the host render.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that one full refresh of the same screen
clears the ghosts fast refreshes leave, as the boot and app-leaving full
refreshes appear to; and that the icon reads as a refresh at the bar's
size on the glass.

## 2026-11-30: Turned orientation: the transform, the setting, Rotation, every screen but the keyboard (branch `opus/rotation-transform-and-launcher`)

The owner reviewed the design for holding the organizer turned (Figma page
"Rotation") and accepted its proposals, with the keyboard as row 4e, and
asked for Rotation as an action for the bar's slots. This is the first of
two parts: everything but the turned keyboard strip. How it behaves is in
[orientation.md](orientation.md).

**Decision: the surface is the screen as held.** A `Surface` takes an
orientation and is 800 x 480 turned, in the same tone bytes. Screens draw
in the reader's coordinates and the present step places each pixel on the
panel with `screenToPanel()`. Touch comes in portrait coordinates and goes
through the inverse, `portraitToScreen()`, inside `App::tap()`, so
`main.cpp` and the simulator feed touch as before. The alternative, keeping
a portrait surface and rotating every primitive (including glyph blits),
would have touched all of the drawing layer for no gain. Right edge up is
the panel's own frame, so its present is a straight row copy.

**Decision: screens draw in an app area, moved by the surface's shift.**
`Surface` gained `setShiftX()` beside `setShiftY()`. Right edge down puts
the bar at the reader's left, and the area is drawn 80 px across: the
screens have one turned layout, not two, and the host tests check that the
right edge down screen is the right edge up one, moved.

**Decision: size-aware where the design is the upright layout in a
different area, translated where it keeps the upright layout.** The
launcher's grid, the Memos list's rows, a memo's lines and buttons, the
title row, scroll bar, menus and popups follow the area's size. Dialogs,
alerts and the sleep screen keep their upright drawing and are centered
(the design's alert is exactly that). Preferences keeps each panel's
upright 480 px layout, centered, and pages in two when taller than the
area, reusing the window it already had above the keyboard; this keeps
the Storage panel's code unchanged for the work going on there. Upright,
every screen draws byte for byte as on `main`, except where the Orientation
row and the tenth action appear: the host renders were compared one by one.

**Decision: parts 1 and 2 of the brief in one pull request.** Part 1 alone
would have shipped an Orientation row that turned Memos, Preferences and
the dialogs into screens laid out for 480 x 800 and cut off at 480 px.
Since those screens turned out to need only their sizes taken from the area,
they are here, and the next part is the keyboard strip.

**Decision: the keyboard, turned, is the upright one at the area's bottom
until the strip is built.** It works, with one memo line above it. It is
drawn with the same shift mechanism, so the strip replaces it in one place.

**Decision: the side buttons' trade is one function,
`ui::controlForKey()`.** The design assumed a side button on each long
edge; where they sit is not recorded.

**Decision: settings format 6** (36 bytes): the orientation and the last
turned one at the end, and Rotation (9) allowed. Format 5 loads upright,
turning to Right edge up.

**Decision: popups too tall for the area are two columns.** The Buttons
panel's list of ten actions is 612 px; turned there are 480. The design does
not draw it. Upright, the list stays one column and now starts at y 100.

**Finding: the windowed line refresh needs nothing new turned.** Its x and
width must be whole bytes of the panel's native x axis. Turned, that axis
runs across the screen and the band is the screen's full width, 0 to 800.
`ui::panelRect()` turns the band into the panel's frame for
`displayWindow()`; `ui-turned-typing` runs it in the windowed simulator.

**Finding: the order the upright present reads pixels in matters on the
host.** Reading each byte column's rows in descending x cost about 15% on a
keypress's draw and present (18.8 to 21.6 us); the original ascending order
is kept.

**Change: `scripts/draw_bench.sh` builds again.** It had lost the store and
card sources when the record store came in. It now times turned screens
too.

Draw times on the host (`scripts/draw_bench.sh`, mono; not device times):

| | `main` | this branch, upright | right edge up |
|---|---|---|---|
| Launcher, full draw | 327 us | 327 us | 283 us |
| Memo read, full draw | 114 us | 118 us | 118 us |
| Present, whole screen | 106 to 118 us | 98 to 102 us | 99 us |
| Keypress: tap, draw and present | 18.8 us | 18.7 us | 21.6 us |

**Cost.** Static RAM 46,328 bytes and flash 968,040 bytes for the
organizer (46,320 and 963,780 on `main`).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New:
  the transform at every corner held each way, every pixel there and back
  and onto its own panel pixel, a corner pixel reaching the panel and the
  gray planes, a band presented alone matching a whole present; the turned
  bar (slot order, 6 slots of 80 px, every icon clear of an 80 x 80 slot),
  the launcher 6 x 3, right edge down equal to right edge up moved 80 px;
  Rotation (from the bottom button and a bar slot), the side buttons'
  trade, Upper and Lower button, a memo's first line kept through turns
  both ways, a menu closed and a dialog centered, the keyboard kept open
  and typing turned with line draws equal to whole draws; Preferences >
  General > Orientation, its list, Set Time centered, the Buttons panel's
  two pages and two-column list; the sleep screen turned; settings format
  6 and format 5 loading upright.
- `./scripts/sim_test.sh`: every case passes. `ui-turned` and
  `ui-turned-typing` are new; four turned screens equal the host renders
  byte for byte in Mono and Gray4. The tap positions in four scenarios
  moved with the ten-item list, and every settings record is 36 bytes.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the panel shows the turned screens the
right way up held each way, and taps land where the finger is (the
transform follows the profile's touch mapping, which the touch probe
confirmed upright only); which side button is on top; and that one full
refresh clears the old layout's ghost.

## 2026-11-30: The turned keyboard strip (branch `opus/rotation-keyboard-strip`)

The second and last part of the turned orientation: the keyboard as the
design's row 4e, a strip of 62 x 48 px keys beside the text, with its
numbers and symbols. How it looks and acts is in
[orientation.md](orientation.md#the-keyboard-strip).

**Decision: the strip narrows the app area.** With the keyboard open
turned, `App::area()` is 468 px wide and `App::areaRect()` leaves out the
strip's 252 px (beside the bar: after the text right edge up, before it
right edge down). Every screen then lays out beside it with the code it
already had for the area's size: 6 memo lines above Done, the title row
ending at the strip, a 4-across launcher, the Preferences form. The
upright keyboard below the screen is only for upright.

**Decisions the coordinator made, as built.** Tab types four spaces. The
strip's letters are always A to Z. Numbers and symbols use the same grid
with Tab, Delete, Return and Space in place, the layout keys where Shift
and 123 are, and the upright layouts' character keys in their upright
order. Reading that order, the upright bottom row's full stop is left out
(the third row has one), which leaves 24 keys and an empty seventh row.
Right edge down mirrors right edge up, the strip beside the bar.

**Decision: a keypress's band, turned, is the text and the rule, 472 px.**
The first build used the screen's full width; a keypress then redrew and
presented part of the strip too, 24 to 28 us on the host against 18.8
upright. 472 px from the panel's x 0 is whole bytes held either way, and
brings it to 18.6 to 19.6 us.

**Change to the tests.** The line draw check in the host tests now checks
the band on the panel: whole bytes of its x axis, and 472 px turned.

**Decision: the strip's tables are built at compile time.** Built at
start-up like the upright keyboard's, the three tables cost 2,928 bytes of
static RAM; `constexpr`, they sit in flash. Static RAM is 46,328 bytes, as
on `main`; flash 972,724 bytes (968,040 on `main`).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_keyboard_strip`: the letters' 34 keys and their boxes, numbers and
  symbols in the upright order with their layout keys in place, every
  key's middle and corner hitting it in every layout and nothing off the
  keys or in the empty row; typing turned (Tab's four spaces, a letter,
  Delete, the full stop, Shift's one capital, 123, #+=, ABC, Space,
  Return, Done), each draw equal to a whole one; lower case; right edge
  down with the strip and its rule beside the bar; the strip on the
  launcher (a letter jump, 4 across, 12 a page), the Memos list (typing
  starts a memo) and Preferences. Upright, the host renders equal
  `main`'s byte for byte; turned, only the memo with the keyboard
  changed.
- `./scripts/sim_test.sh`: every case passes. `ui-turned-typing` types on
  the strip; in the windowed build the three keypresses are windowed
  refreshes and the glass ends equal to the background build's.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that 62 x 48 px keys are easy to hit, and
that the strip reads as the design intends under either hand.

## 2026-11-30: Snapshots on the card, Import, Restore, and Eject and Use card (branch `opus/snapshots-import-restore`)

The backup half of the record store, and the way back from the card. The
owner's goal was a storage design where every app's records go onto the
card naturally and there is a first-party backup; the card copy was the
first half. Explicit Import for edits made on a computer was agreed, with
sync later. [storage.md](storage.md) describes all of it for people:
the snapshot folders, the pruning rule, Import's and Restore's rules, and
Eject and Use card.

**Decision: a store id keeps another device's card out, and that card is
left alone entirely.** The store makes a random id on its first boot and
writes it into the card's folder as `store.txt` the first time it uses a
card. A card with another id gets nothing: no copies, no snapshots, no
Import or Restore. The design notes also floated giving each store its own
folder on a shared card; that changes every path on the card, and one
device per card is the supported case, so this build refuses instead. A
card with no `store.txt` (the owner's, from the builds before) is taken on
without a word. Renaming `store.txt` on a computer is the way to take
another device's card, or this device's after its flash was erased.

**Decision: 20 saves between snapshots, and one when a card is found.**
Snapshots come at boot, after 20 saves, and before Import and Restore, and
never when the store and settings are as the newest one holds them (a
hash of every record's id and content, and the settings file, kept in the
manifest). A card put in, Use card and Test card also look at the card's
snapshots, so a fresh card gets its first one at once and the panel's
Snapshot row is filled in; a wake with the same card does not. Saves are
memos left or Done, so 20 is an evening's use, not a keystroke count.

**Decision: keep the 7 newest and the oldest of each of the 4 latest
calendar weeks before them.** The first rule written, "the 7 newest and up
to 4 older ones a week or more apart, going back from the oldest of the
7", kept nothing older in the pruning test: applied after every snapshot,
the snapshot just past the 7 is always within a week of the 7th and is
removed, every time. Weeks fixed in the calendar (Monday to Sunday) give
the same result whether pruning runs once or after every snapshot, which
the test checks both ways.

**Decision: the card copy no longer writes over or removes a person's
edit.** Before, a catch-up left an edited file of the record's current
revision alone (`edited`) but wrote over one of an older revision, and a
save's copy wrote over either. An edit made on a computer to a memo the
device also changed while the card was out was lost without a trace, and
Import could never see it. Now an edited file waits for Import; its
record's copy waits too ("1 waiting"). Import's write-back then gives
every file it brought in its record's card file, our header and all, so
the copy can keep it current again.

**Decision: a new file becomes its memo's file by a rename, never a
delete.** Import writes our header into `shopping.txt` and renames it to
the memo's `<id>.txt`. The brief's limit is that nothing a person put on
the card is deleted; a rename keeps it, under the name every other memo's
file has.

**Decision: Restore refuses a snapshot that does not read whole.**
Restoring part of an app's file would remove every memo whose record was
lost. A damaged snapshot changes nothing, and says so.

**Decision: the settings file leaves the clock out.** Restoring settings
must not set the clock back; the clock chip, not the snapshot, knows the
time.

**Change: Preferences > Storage has two pages.** The card's (Card, Format,
Size, Free, the last test, Test card and Eject or Use card) and the
store's (records, card copy, internal, newest snapshot, Import…,
Restore…, Restart…). Up and Down or the scroll bar move between them; with
the keyboard open the panel scrolls as the others do, now in as many steps
as it needs. Test card moved from y 676 to 476 and Restart… to the second
page; the `ui-storage`, `ui-restart` and `ui-card-copy-1` scenarios moved
with them. Restore's list is a screen of its own, like the memo list; its
question is an alert with a checkbox. While Import or Restore works an
alert with no button is up, and Home waits for it.

**On top of the turned orientation (#22, #23), which landed while this
was built.** The rebase kept rotation's area-based layout. Upright, with the
keyboard closed, the Storage panel pages by its two parts as above. Held
turned, or above the keyboard, its window holds neither part whole, so it
scrolls in three pages, the window less a row at a time; the two-page
rule the other panels had (top and bottom) is what this gives them still.
The new alerts are centered in a turned area as the others are, Restore's
list lays out in the area's width, and the settings file carries the
orientation, which a restore turns to as Preferences would.

**Cost.** Static RAM 46,704 bytes (46,328 on `main`) and flash 1,040,664
bytes (972,724 on `main`, with the turned keyboard). Snapshot texts, Import's files and Restore's records are in
bulk memory, PSRAM on the device.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_backups` is new: the folder, store id, app file and manifest
  formats, a record whose length no longer fits, a file cut short; the
  pruning rule on its own and applied after each of 24 snapshots; a
  person's file keeping a pruned snapshot's folder, an unfinished one
  cleared, another store's left; the first boot's snapshot, none when
  nothing changed, one after 20 saves, none when 20 saves end where they
  began, no date without a good clock; Import
  of an edited file (CR LF, a line break added at the end), an edited file
  of a deleted memo, a copy under another name, a headerless file with a
  byte order mark, a Latin-1 file, Mac dot files, a photo, a folder, files
  too large, a NUL, an empty file, a damaged header, and the write-back;
  another device's card; Restore with a change, a memo brought back to its
  place, one removed, the snapshot taken first, settings only when asked,
  a snapshot not there; Eject with 36 copies waiting and their marks on
  flash, nothing touching the card while ejected, Use card, Test card
  after Eject; a task queued across a pause; the card pulled mid-snapshot,
  mid-import (during its snapshot, and during the write-back) and
  mid-restore (during its snapshot, and after it is applied), each with the
  store whole after a restart and the next boot's catch-up putting the
  card right; and the copy keeping an edit of an older revision until
  Import. `test_ui` adds the two pages, Eject and Use card, Import's busy
  alert, question, result, nothing to import and cancel, Restore's list,
  question with its checkbox, result, and Home from the list; and, held
  right edge up, the panel's three pages, Import's question centered and
  Restore's list.
- `./scripts/sim_test.sh`: every case passes. `ui-backups-1` and
  `ui-backups-2` are new: the card taken on and its first snapshot, Eject
  and Use card, then, with the card's folder changed between the runs as a
  computer would (a memo edited, a new file with CR LF, `._shopping.txt`,
  `.DS_Store`, a photo), Import and Restore through the panel, with the
  card's files checked after.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that a snapshot (three files and a manifest,
written and read back) does not stutter typing or a refresh, since it runs
on the card worker as the copy does; that Eject's power-off reads as off
(GPIO5 high, as sleep already does); that Import of a few hundred files
takes seconds, not minutes; and that a Mac's and Windows' editors produce
files Import reads as the person meant.

## 2026-11-30: The clock from the clock chip, and a real battery indicator (branch `opus/clock-chip-and-battery`)

The owner asked for sensible fixes and controls for the clock, the battery
indicator and the frontlight. This entry is the first two; the frontlight
follows on its own branch. [power.md](power.md) describes both for people:
"The clock" and "The battery".

**Finding: the screen's clock was not the chip's.** The organizer kept its
own clock from the last Set Time, in the settings, and read the BM8563
only to time a sleep. A log line from the owner's unit had the screen 28
minutes behind the chip after a restart. The chip is now the one source:
read at boot, at every wake and once a minute; Set Time and Set Date write
it; the settings keep the time only for a chip that does not answer.

**Decision: a chip without a good time asks, and shows no time until
answered.** VL set (its supply dropped), STOP set, or registers that are
not a date make the clock "not set": "--:--" on the bar and the title tab,
"Not set" in Preferences, no time on the sleep screen. The boot asks Set
Time, then Set Date, as Palm did on its first start, and writes the chip
only once both are confirmed. The alternative, showing the time last set
as before, shows a made-up time as if it were real.

**Decision: a re-read moves the clock at a difference of a second or
more, and logs it above one.** The chip counts whole seconds, so the
organizer's count from one read can sit up to a second behind it; moving at
every difference of one would make the logged differences noise.

**Finding: the only battery profile known for this cell comes from the
stock firmware.** FreeInk's `BatteryMonitor` (upstream, MIT, not
vendored) uploads an 80-byte BATINFO profile to the CW2017 when the gauge
lacks one. Its comment calls it "the exact BATINFO profile the OEM
uploads (app1 table @ DROM 0x3c5d8d00)", and the board profile says it was
"recovered from app1's XTEink Cw2017PowerHal via Ghidra". However FreeInk
licenses its own code, those bytes are taken from the stock firmware
image, which this project does not use. No other profile for this cell
was found.

**Decision: never write the gauge; take its SOC only when it says it holds
a profile, else the voltage.** The profile lives in the gauge's memory,
powered from the cell, so the stock firmware's is believed to still be in
it; the owner's log showed `battery=100 charging=1` on USB, where a gauge
without one reads 0. Each reading checks the profile flag (CONFIG bit 7),
MODE and VERSION, and falls back to a simple resting Li-ion curve on VCELL
otherwise: good to about 10 points at rest, low under load, high while
charging. The boot logs what the gauge holds (`ui: gauge`, with a CRC of
the profile bytes, never the bytes), and every reading logs both levels,
so the device settles which applies.

**Decision: the icon fills to the nearest quarter, and 87% looks as the
design drew it.** Five states, empty to full, with empty at 12% or less.
The design's fixed drawing is three quarters, which 63% to 87% now gives,
so every launcher render made at the simulator's default 87% is unchanged.
The charging bolt sits after the tip rather than over the fill, where at
this size it was lost against the fill; the build id moves right to make
room while charging. A level not known is an empty outline with a question
mark, never a level.

**Decision: 10% alerts once per discharge, 3% sleeps after a second
reading.** Charging or a reading of 15% or more starts a new discharge.
The flag is kept in the sleep record so an hour's deep sleep does not
bring the alert back. A single low reading under load could be a sag, so
3% is read again 5 s later before the device saves and sleeps; that sleep
goes straight to deep sleep, and a press of the power button while still
low goes back to sleep without drawing or mounting anything.

**Fix: the sleep record refused the Keyboard panel.** It counted four
Preferences panels; a deep sleep on the fifth, Keyboard, woke to the
launcher. The record is now version 2, with the low-battery flag, and
takes all five.

**Change: the Restart question no longer says the clock goes back.** It
said "The clock goes back to the time last set", true before the chip was
read. It now says "Memos and settings are kept."

**Change: the simulator's clock chip starts at 9:41:00.** It started at
15:04:05 so the two clocks could be told apart in the log. With the chip
the clock's source, that would have put 3:04 on every screen and broken
every comparison with the host renders; the design's 9:41 keeps them.

**Cost.** Static RAM 46,752 bytes and flash 1,045,772 bytes (46,704 and
1,040,664 in the last entry's build).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_power` adds the clock chip's registers written and read back
  (every minute of a leap year, the range's ends, the weekday), what a
  read says for VL, STOP and a non-date, VCELL, the voltage curve, what a
  reading is worth for each gauge state, and the low-battery rules.
  `test_ui` adds the clock from a model chip at boot, at a wake and after a
  deep sleep, Set Time and Set Date writing it, the minute's re-read, a
  chip that does not answer, the first-start question (both dialogs,
  Cancel, the question waiting for the storage alert, the wake asking
  again), the battery icon's refreshes and states, the Battery row, the
  low-battery alert (waiting behind a menu and a dialog) and the
  low-battery sleep screen, upright and turned, Mono and Gray4.
- `./scripts/sim_test.sh`: every case passes, including the new
  `ui-clock-set`, `ui-clock-unset-1` and `-2`, `ui-battery-voltage` and
  `ui-battery-low-1` to `-3`. The first-start question, the charging
  launcher and the low-battery alert equal the host renders.
- `./scripts/build.sh` builds with no warnings from this project's code.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the gauge still holds the stock
firmware's profile (`ui: gauge ... has_profile=1`); how far its SOC and the
voltage curve are apart; that the BM8563 takes the time written and keeps
it through a restart; that reading the gauge one register at a time, once
a minute, costs nothing noticeable; and that a battery at 3% still has
enough in it for the save and the low-battery screen's full refresh.

## 2026-11-30: Frontlight controls (branch `opus/frontlight`)

The third part of the owner's request about the clock, the battery and the
backlight. [light.md](light.md) describes it for people.

**Decision: drive the two PWM channels directly, not with FreeInk's
FrontlightManager.** FreeInk's X4 Pro profile gives everything needed: GPIO8
cool, GPIO9 warm, 25 kHz, 10 bits, active-high. `FrontlightManager`
(upstream, MIT, not vendored) is licensed compatibly, but it serves many
boards (I2C LED drivers, a PMIC, light kept on through light sleep) and
pulls in SDK libraries not vendored here. Two `ledcAttach` calls and a duty
table are smaller. Its approach is kept: one total duty shared between the
strings, so the brightness holds as the warmth changes, and the pins parked
low and held through sleep rather than left to float.

**Decision: five brightness steps, duty as the square of the step.** 4%,
16%, 36%, 64% and 100%, spaced evenly in perceived light. FreeInk uses a
gamma of 1.66 over 100 levels; with five steps, the square is close and
simpler to read in the log. Whether step 1 is dim enough for night reading
is for the device to say.

**Decision: a brightness or warmth chosen turns the light on.** The brief
asks that a change take effect at once so the person sees it; with the
light off, a new warmth would show nothing. Choosing Off in the Light row
is the one way to set the light off from the panel.

**Decision: the long press fires at 2 s, while still held.** Before, a
press counted only when the button came up, and a long press (3 s) slept.
A light toggle has no reason to wait for the release, and the person feels
it happen; the release that follows is then not a press, so it does not
also sleep. A short press still counts on release, because a sleep must
not be armed with the button down.

**Decision: the Light panel goes last in the list.** It would be handier
after General, but every test and scenario that chooses a panel by its
place in the picker would move; last keeps them as they were. Its number
in the sleep record is 5, and the record now takes six panels.

**Change: the Buttons panel's list has eleven actions.** It is 60 px
taller, so a list that stopped above the bar now starts at y 40, not 100.
The scenarios that tap into such lists (`ui-buttons`, `ui-up-centered`,
`ui-bar-slots`, `ui-full-refresh`) moved their taps 60 px up.

**Change: settings format 7,** three bytes at the end: the light on or off,
its brightness and its warmth. Older records load with the light off at
the middle steps; firmware from before format 7 refuses a format 7 record.
The snapshot's settings file carries the three as `light`,
`light-brightness` and `light-warmth`, and a restore applies them.

**Not found: what the light costs.** Neither the SDK nor anything vendored
gives the LEDs' current. Every change logs the duties and the total in
permille of one string at full, so a drain measurement with the light on
can be read against it.

**Cost.** Static RAM 46,900 bytes and flash 1,058,239 bytes (46,752 and
1,045,772 before), most of it the LED PWM driver.

**The simulator's light** is two numbers printed on stderr at each change.
Its NVS lasts one run, so the light coming back after a restart is shown
by the host tests' settings round trip, not by a scenario.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_power` adds the duties for every step and warmth, a total that
  stays the same across warmths, and the long press at 2 s with its
  release ignored. `test_ui` adds the Light panel from the picker, each
  row's popup, a brightness or warmth turning the light on, the Light
  action on a bar slot and a side button, the action over an open menu,
  the panel after a deep sleep, Light in the Buttons list, and format 7
  with its migration from format 6.
- `./scripts/sim_test.sh`: every case passes. `ui-light` and
  `ui-light-action` are new; `ui-sleep-launcher` now holds the button
  3.5 s to turn the light on, sleeps with it held off, and wakes with it
  on. The Light panel, before and after, and the launcher with the Light
  slot equal the host renders.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that GPIO8 is cool and GPIO9 warm, as the
profile says; that the steps look even; that 25 kHz neither flickers nor
whines; that the held pins keep the light dark through both stages of
sleep; and what the light costs.

## 2026-11-30: Bar slots stay put when turned, and arrows on Rotation and Keyboard (branch `opus/bar-slots-stay-put`)

The owner tried the turned bar, which read top to bottom in the upright
order ("slot 1 at the top"), and changed it: "when the device rotates. the
device bar button slot items should stay put, they should just rotate in
place. also icons like the rotation button, keyboard, and maybe even menu
should have their arrows indicate what they would do and be orientation
appropriate." This replaces the accepted "slot 1 at the top" of the Figma
file's page "Rotation" (`52wsaxxVcZibSB6XjRVV3g`).

**Change: a slot's place comes from the transform.**
`chrome::deviceBarSlot()` takes the slot's rectangle on the upright bar
and maps its corners through `portraitToScreen()`; `deviceBarSlotAt()`
maps the point back with `screenToPortrait()` and divides along the
upright bar. Neither has a case per orientation any more. From the
transform: right edge up, screen y is 479 less portrait x, so the bar's
left end, slot 1, is at the bottom of the strip; right edge down, screen
y is portrait x, so slot 1 stays at the top. Only right edge up changes
order. A tap at one place on the panel is the same slot held any way.

**Decision: Preferences > Buttons keeps its rows 1 first.** The number is
the slot's name, a place on the device. Listing 5 to 1 when held right
edge up would match the strip but raise the question of why the list runs
backwards (design axiom 1). The side buttons' rows are renamed when turned
because Left and Right become wrong; "Bar slot 1" does not.

**Decision: Rotation's arrow is the turn the hand makes.** Right edge up
is a quarter turn anticlockwise from upright (`orientation.h`), right edge
down a quarter turn clockwise. Upright the icon shows the turn to the
orientation Rotation goes to; turned, the turn back. The outline is drawn
as the device is held now, tall or wide, with an 8 px band on its bar
edge so the two turned outlines differ. The old icon's clockwise arrow
was right only for upright to right edge down.

**Decision: the Keyboard's chevron points where the keyboard goes next.**
Up while closed and down while open, upright; turned, toward the text
while closed and back into the bar while open. The chevron sits on that
side of the keyboard.

**Proposal, not built: a Menu arrow.** Drawn on the icon sheet for review:
an up chevron above today's icon. The menu opens at the top of the
screen held any way, so its arrow would never change; this build keeps
today's icon and leaves the choice to the coordinator.

**The bar redraws only with the whole screen**, as before: opening or
closing the keyboard and every turn already redraw it, and the cursor's
line band does not reach it. The state the icons show is
`App::barState()`, passed to `chrome::deviceBar()`.

**Cost.** Flash 1,059,091 bytes (1,058,239 before); static RAM unchanged.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_ui` adds the slots held each way with 4, 5 and 6 slots (every
  pixel of each slot hits it and lies on the upright slot's place on the
  panel; a portrait tap runs the same slot held any way; its icon is drawn
  only inside it), a flick on slot 1 turned, the Rotation icon's turn
  from orientation and last turned, the Keyboard icon's arrow from open
  and closed, and the bar redrawn with the other arrow. Turned taps on the
  bar in the existing tests moved to the slots' new places.
- `./scripts/sim_test.sh`: every case passes. `ui-turned` taps slot 5 at
  the top of the strip; its four turned screens equal the host renders.
- `./scripts/build.sh` builds.
- New renders: `ui-*-bar-stays-sheet.png` (the bar held each way, 4 and
  6 slots, keyboard closed and open, Rotation to either turned one),
  `ui-*-bar-icon-states.png` (every icon state three times up, with the
  Menu proposal), and `ui-*-bar-stays-*.png` (whole screens).
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that the arrows read as meant at the bar's
size, and that the turn the Rotation arrow shows matches the hand.

## 2026-11-30: Each app's own preferences, and Memos' Font and Sort by (branch `opus/memos-preferences`)

Goal: Memos > Options > Preferences opened the device's Preferences app,
which was wrong. On Palm OS an app's Options menu opened that app's own
small preferences dialog, and the system Preferences opened from the
launcher. This builds the mechanism for an app's own preferences and
gives Memos a Palm-style dialog with Font (three sizes) and Sort by.

**Decision: a mechanism keyed by app, declared by each app, as Palm's
`PrefGetAppPreferences` was.** `src/ui/app_prefs.h`: an app declares an
`AppPrefsSpec`, its name, a version and its preferences, each a choice
among named words (or a number). From that one declaration come its
stored form, its lines in a snapshot's settings.txt, and its Preferences
dialog, a picker row per choice with OK and Cancel. A second app adds its
spec to `kAppPrefsSpecs` in `app.cpp` and changes nothing else. Saved
records are versioned: none saved, damaged, or of a version this build
does not know load the defaults; a preference added at the end of a spec
needs no new version, since a shorter record loads with it at its default.

**Decision: in NVS beside the settings, one record per app (`ap-memos`),
not inside the settings record and not in the record store.** The
settings record has one fixed format with a history of versions; putting
Memos' choices in it would make every app's new preference a new settings
format, and a damaged app record would cost the device's settings. The
record store is for records the card copies and Import reads; preferences
are not records. NVS is where the device's settings already live, is
read before the first screen, and survives a restart and a reformat of
the data partition. The settings record's format does not change, so
saved settings load as before.

**Decision: in snapshots as lines of settings.txt, not a file of their
own.** `App::settingsFileText()` is the device's settings followed by
`memos-font: Medium` and `memos-sort-by: Created`, so a computer reads
them, Restore's "Restore settings too" brings them back with the
settings (`applyAppPrefsText`), and a change of them alone makes a new
snapshot (the file is in the snapshot's state hash). Nothing in
`src/store/` changed: the snapshot already took the settings file's text
from a function the firmware gives it. An app's name must not begin a
device setting's key; a test checks the list.

**Decision: room for an app's state beside its preferences.** Palm kept
two kinds, saved (backed up) and unsaved, which apps used for where the
person was. A spec has a kind: `Saved` (the default) or `Unsaved`. An
unsaved spec is kept under `as-<app>`, never written to settings.txt or
applied by Restore, never shown in a dialog, and lost harmlessly (a
missing or damaged record is the defaults). Its values can be numbers (4
bytes each), such as a memo's id. Nothing uses it yet; a later "reopens
where you left it" change declares, say, `kMemosState = {"memos",
nullptr, 1, {memo id, page, line}, 3, AppPrefsKind::Unsaved}`, adds it
to `kAppPrefsSpecs`, and reads and writes it with `AppPrefs::get` and
`set`; the firmware already loads and saves every spec in the list.

**Decision: the Font sizes.** Small is Inter Regular 20 (the alert body's
font, already in flash) and Large Inter Regular 32 (new), around Medium's
26. Each line is twice the font's size apart: 40, 52 and 64 px. Small's
and Large's pitches are multiples of 8 and the first line is at y 80, so
every line's band for a line refresh starts 8 px above it on a multiple
of 8: 40 px tall at Small (the pitch) and 56 at Large, each holding the
text, its descenders, the cursor and the dotted rule. Medium keeps its
52 px pitch and 56 px band exactly as before. At Small, the keyboard's
six lines become eight, which is `EditorView`'s limit, so no change was
needed there. The list follows the size: titles in Inter Medium 20, 26 or
32 (20 and 32 new), numbers in Inter Bold (digit-only subsets at 20 and
32), rows of 48, 62 and 72 px.

| Font | Lines a page: upright, keyboard, turned | Characters a line: upright, turned, beside the strip | List rows a page: upright, keyboard or turned |
|---|---|---|---|
| Small | 14, 8, 8 | 45, 70, 41 | 12, 7 |
| Medium | 11, 6, 6 | 33, 55, 33 | 9, 5 |
| Large | 9, 5, 5 | 27, 41, 25 | 8, 4 |

Characters a line are an average over English prose wrapped with
`wrapText` at each width.

**Decision: Sort by Created, Title and Last edited.** Created is the order
before this (the store's). Title is the first line, A to Z, ignoring
case, stable for equal titles. Last edited orders by the record's `seq`,
the store's count of changes, newest first, never by the clock.
`MemoBook` keeps the list's order as a table of the collection's
indexes, made again when the collection's `changes()` or count moves, so
an Import or a Restore reorders it too; every index the App uses is a
place in that order. Palm's Manual order was not built.

**Change: an app with no preferences of its own has no Preferences item.**
The placeholder apps' and Restore's list's Options menu holds About only
(design axiom 1: no item that sends a person somewhere unexpected). The
launcher's Options > Preferences opens the Preferences app, as before.
Memos' item is "Preferences…", with an ellipsis, since it opens a
dialog.

**Change: the dialog.** 464 px wide, bottom-anchored upright as Set Time
is, 8 px above the keyboard's rule when it is open, centered in the area
turned (beside the strip when it is open). A picker's list opens over the
dialog, which stays under it, and is kept above the keyboard; a tap
outside the list goes back to the dialog; turning closes the list and
keeps the dialog. OK applies the dialog's copy, laying the screen out
again (a memo keeps its first line and, typing, the cursor's line; the
list keeps its first memo, or goes to its top for a new order); Cancel,
Home and sleep drop it.

**Change: `scripts/draw_bench.sh` builds again** (it had lost the
snapshot, Import and backups sources), and times each font size.

**Timings.** Draw times on the host (`scripts/draw_bench.sh`, mono, -Os;
not device times, and the simulator's clock is virtual, so its `draw_ms`
is 0). `main` is one run before this change; the branch, two runs.

| | `main` (Medium) | Small | Medium | Large |
|---|---|---|---|---|
| Memos list, upright | 98 us | 93 us | 102 to 104 us | 118 us |
| Memo read, upright | 115 us | 114 us | 118 to 120 us | 127 to 128 us |
| Memo with the keyboard, upright | 162 us | 160 to 161 us | 163 to 166 us | 164 to 165 us |
| Keypress: tap, draw and present, upright | 19.5 us | 15.4 to 15.6 us | 19.5 to 20.1 us | 20.4 us |
| Memo read, turned | 117 us | 116 us | 120 to 121 us | 125 us |
| Memo with the strip, turned | 170 us | 166 us | 172 us | 171 us |
| Keypress, turned | 18.2 us | 15.6 us | 19.5 to 19.9 us | 20.6 us |

A keypress costs about the same at every size; Small's band is smaller.

**Cost.** Static RAM 46,980 bytes and flash 1,123,463 bytes (46,900 and
1,059,091 on `main`). Nearly all of the 64 KB is the five new fonts.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_ui` adds: app preferences (defaults, save and load, two apps side
  by side, an unknown version, a damaged, shorter and longer record, a
  choice out of range, numbers, the settings.txt lines and their
  application, state left out of both, no clash with the device's keys);
  each sort order in `MemoBook`, with a memo edited after it was made, a
  restart, and a change made in the collection itself; the dialog's OK,
  Cancel, a picker's list and a tap outside it, Home, and nothing saved
  for an OK that changes nothing; the Options menus of Memos, a memo, the
  launcher and a placeholder app; each font size upright and turned
  (pages matching `wrapText` at the width, a word typed until it wraps,
  every line draw equal to a whole draw, the band on multiples of 8, a
  tap on a row); a font change with the keyboard open keeping the
  cursor's line in view; each list order in the App, a new memo first
  under Last edited; the preferences in a snapshot's settings.txt and
  back through Restore with "Restore settings too", and not without it;
  the dialog turned and beside the strip.
- `./scripts/sim_test.sh`: every case passes. New: `ui-memo-prefs` in
  Mono, Gray4 and the windowed build (line refreshes as 56 and 40 px
  windows); four of its screens equal the host renders. `ui-refresh` and
  `ui-bar-slots` follow the new menus.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that Small (20 px) is legible on the glass
and Large reads as a real step up; that the windowed and full-screen line
refreshes look the same at each size; that NVS keeps `ap-memos` across a
restart (the simulator's NVS lasts one run).

## 2026-11-30: The Scroll slot pages down: taps on its halves, a shorter flick down (branch `opus/scroll-slot-down`)

The owner, on the device: "scrolling up generally works but scrolling down
tends to not register for me. I think if i swipe a very tiny amount it
does, but if I swipe off the edge of the screen it does not." The device
logged every contact on a Scroll slot (slot 3 of 5, upright, build b28).
As measurements:

| start | end | dy | ms | before |
|---|---|---|---|---|
| 257,765 | 257,765 | 0 | 66 | none, short |
| 259,758 | 257,776 | 18 | 88 | none, short |
| 261,757 | 261,768 | 11 | 138 | none, short |
| 259,760 | 259,760 | 0 | 88 | none, short |
| 252,758 | 252,766 | 8 | 121 | none, short |
| 257,762 | 281,645 | -117 | 116 | up |
| 259,758 | 251,781 | 23 | 94 | none, short |
| 258,759 | 252,775 | 16 | 292 | none, short |
| 263,744 | 258,782 | 38 | 154 | down |
| 264,767 | 264,767 | 0 | 83 | none, short (during a refresh) |
| 268,755 | 276,693 | -62 | 105 | up |

**Finding: a flick down runs out of glass.** No contact's last point was
below y 782. A flick down starts around y 744 to 761, so it showed 8 to
38 px of travel, and all but one fell under the 24 px threshold. Up has
hundreds of pixels. The dy=0 contacts of 66 to 88 ms may be flicks down
for which the controller reported no second point at all.

**Finding, from the code, not the device: nothing is dropped at the
lift.** FreeInk's `pollGt911()` reads the status byte at 0x814E and, while
its count is above zero, the contact records at 0x8150. A lift is a frame
whose count is zero: it carries no coordinates. The driver then sets the
release edge, latches the held time, and clears only `touchPoint.valid`,
so `getTouchPoint()` still holds the last point read while the finger was
down, which `main.cpp` passes to `App::release()`. There is no lift point
to use. What stays open is whether the GT911 stops reporting a little
short of the bottom edge (782 is the largest y seen; the panel range is
0 to 799, mapped one to one) and how often it reports a moving finger;
the firmware reads it every 5 ms (`kPollMs`), and while a blocking
refresh runs, not at all, so a contact that ends then keeps an older
last point.

**Decision: a tap pages.** A contact too short to be a flick is a tap: on
the slot's upper half it pages up, on its lower half down, as the icon's
two triangles show (design axiom 1). Halves are as the reader sees the
slot, upright or turned; the middle row counts as the lower half
(upright y 760, where the triangles part). A tap may move at most 16 px
across, else it is `sideways`. A button set to Scroll still does nothing:
it has no halves.

**Decision: a flick down needs 8 px, a flick up still 24.** Up has room
and 24 px keeps a drifting tap from paging up. Down has little room; 8 px
takes every flick down in the log. The same thresholds hold turned: the
strip's bottom slot meets the screen's edge just as the upright bar does,
and one rule needs no explanation. The cost is that a tap on the upper
half that drifts 8 px down pages down; the log's taps did not drift.
Scaling the threshold to the room below the start point was considered
and not built: upright it comes to about the same, and it is harder to
say.

**Log.** `reason=` names the rule: `flick`, `tap_upper`, `tap_lower`,
`sideways` or `slow`; `short` is gone. Replayed through the App, the log
above now gives down, down, down, down, down, up, down, down, down, down,
up: every contact pages the way it was likely meant, if the dy=0 ones were
flicks down. Whether they were is the owner's to say.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_ui`'s `test_flick` checks each threshold's edge (up 23 and 24,
  down 7 and 8, across 16 and 17, 600 and 601 ms, the middle row), replays
  the eleven contacts above through the App with the log line each gives,
  and pages the long memo by taps and short flicks. `test_flick_tap_halves`
  taps the upper and lower half of every slot, upright and held either way
  turned, with 4, 5 and 6 slots, and checks the 8 and 24 px thresholds on
  the strip's bottom and top slots turned.
- `./scripts/sim_test.sh`: every case passes. `ui-bar-slots` now flicks
  down 12 px from y 760 and taps the upper half; it adds no page turns,
  because its last Gray4 shot sits close to a minute boundary of the bar's
  clock and must match the host render (three or four added page turns made it
  differ in the clock's digits).
- `./scripts/build.sh` builds.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

Believed, needs the device: that a flick down off the edge now pages
(look for `reason=flick` with dy of 8 or more), that taps land on the
half meant, that 8 px does not turn resting taps on the upper half into
pages down, and what the GT911 reports at the very bottom edge.

## 2026-11-30: Bar icons that show what they do (branch `opus/bar-icons-show-dont-tell`)

The owner reviewed redrawn bar icons on the Figma page "Prefs index"
(rows 4a to 4e, file `52wsaxxVcZibSB6XjRVV3g`) and chose: Rotation
"Proposed A: the screen it will become", Full refresh "Proposed A: the
flash" ("imperfect but I think A does the thing. ship it."), Menu
"Proposed A: the menu bar and its list". For the Keyboard, neither
proposal: "let's keep the chevron motif, but make it so the keyboard
itself doesn't move when it changes ... this is the principle of
'minimize jumpiness'." Light, Home, Up, Down, Scroll and the time stay.
[orientation.md](orientation.md#the-bars-arrows) describes each icon.

**Decision: draw from the design's 1:1 slot, half a pixel down and
right.** The page gives each icon in an 80 x 80 slot with 3 px strokes
centered on whole coordinates, so their edges fall on half pixels. Each
icon is drawn 0.5 px right of and below the slot's middle, which puts every
straight edge on a whole pixel and keeps them crisp in Mono
(`SlotPen` in `src/ui/icons.cpp`). Right edge down's Rotation is the
mirror image about the same point.

**Decision: the faint outline is light gray in Gray4 and dots in Mono.**
The design's #8c8c8c is nearest the panel's light level, so Gray4 draws
it `kLight`. Mono has no gray, and the page's Mono drawing dots it: 3 px
squares at the corners and about every 6 px between, on whole pixels.

**Decision: the keyboard is centered and never moves.** It used to be
centered together with its chevron, so it moved 10 or 11 px when the
chevron changed sides. Now it is drawn at the same pixels in every state,
and each side the chevron can point to keeps a place 4 px past the
keyboard's edge (`keyboardChevronBox()`): above and below upright, left
and right turned. With the chevron, the icon reaches 31 px across from the
slot's middle turned, which leaves 9 px clear in an 80 px slot.

**Departures from the drawings.**

- *Full refresh:* the solid half's long edge is the stroke's middle line,
  not its outer edge, so its lines keep about 2 px of black from the solid
  half in Mono, where the drawing's 1 px would merge. Its corners are the
  outline's own rounded ones; the drawing's round joins stick out at the
  upper right and lower left.
- *Rotation:* `drawRotationIcon()` now takes the orientation it turns to,
  not the turn, since the icon draws that screen; `deviceTurn()` stays as
  the rule for which way the hand turns.
- Everything sits half a pixel right and down of the drawing, as above.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_bar_icon_states` checks that the four Rotation icons differ and put
  their band where the bar will be, that the faint outline is light gray in
  Gray4 and dotted in Mono, that the keyboard's pixels are the same open and
  closed in each orientation outside the two chevrons' places (both render
  modes), and that every state of every bar icon stays at least 6 px inside
  an 80 x 80 slot.
- `./scripts/sim_test.sh`: every case passes, the simulator's screens
  matching the host renders, which include the new icons.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing here has been seen on the X4 Pro.

Believed, needs the device: that the Mono dots read as a faint outline and
not as noise after fast refreshes, that the Full refresh icon's lines stay
apart from its solid half on the panel, and that the steady keyboard reads
better than the old shift when the keyboard is opened and closed.

## 2026-11-30: Preferences' index and a Home that is the launcher under a roof (branch `opus/prefs-index`)

The owner reviewed two rounds on the Figma page "Prefs index" (file
`52wsaxxVcZibSB6XjRVV3g`) and said of round 2: "just tiny tweaks. I say go
for it." The rows built here are R2-1 and R2-2, the index upright and
turned, Palm TX style ("the TX did headings for sections, and then about
5 or so items in the section. two-wide in portrait, three-wide in
landscape. no icon, no sub title"), and R2-3, Home as the launcher's grid
under a small roof ("this is cute. becomes a tall house in portrait"). On
a panel opened from the index: "keep `Preferences` in the upper left. put
the sub page name on the right of the bar."
[launcher.md](launcher.md#preferences-index) describes the index and
[orientation.md](orientation.md#the-bars-arrows) the icon.

**Decision: a table, laid out by a pure module.** `src/ui/prefs_index.h`
takes a `PrefsCatalog` (sections in order, panels in any order with their
section and panel number) and lays it out for a window: headings, names
sorted within each section, lines of two or three, pages of whole lines.
The App holds a pointer to the catalog (`organizerPrefsCatalog()` by
default); the host tests give it an 18-name catalog, as the design filled
it, to check that a long list fits upright, pages above the keyboard, and
keeps its lines beside the strip. The Panel menu and each panel's title
come from the same table, in the index's order.

**Decision: Done is fixed at the panel's lower left, as a memo's is.**
The design draws Done at General's lower left only. Putting it in each
panel's form at y 648 would have left it off screen above the keyboard and
turned, where the panels scroll; Done is how a panel is left now, so it
stays on screen: 72 px above the area's bottom, or 56 px above the
keyboard's rule, at the 480 px form's left. The Buttons and Text panels'
Default moved into the same row, beside it. Each panel shows through a
window that ends 8 px above Done. Upright with the keyboard closed every
panel pages as before; above the keyboard and turned, General now takes
two pages, and Buttons and Storage scroll a little further per page.

**Decision: the index goes in the sleep record as the panel byte's top
bit.** `ResumeState` gains `prefsIndex`, kept with the panel last open.
The record stays 48 bytes at version 2: a record from before the index
never sets the bit, and restores its panel as it did. A record with the
bit and a panel number out of range is refused like any other.

**Decision: Home's grid has the launcher's shape held each way.** The
coordinator read "becomes a tall house in portrait" as the launcher's own
grid, 4 x 5 upright and 6 x 3 turned. The row's drawing is one 3 x 2 grid
of 7 px rings 13 px apart; twenty rings that far apart do not fit an
80 px slot, so they are 10 px apart, their 3 px gaps the strokes' width.
The roof is B's 3 px ("Proposed B: the tiles' weight"), overhanging the
grid by 3.5 px, its rise 10 px over the tall grid and 12 px over the wide
one so it still reads as a roof. Upright it stands 65 px tall, 7 px from
the slot's top and bottom. Another reading of the owner's words, a 2 x 3
grid upright and 3 x 2 turned, would keep the drawing's spacing; it is
not built.

**Decision: two new fonts.** The design's headings are Inter Bold 20 and
its names Inter Regular 24, neither of which the firmware had in full
ASCII, so `tools/fontgen.cpp` generates `kBold20` and `kRegular24`. The
existing fonts' output is unchanged byte for byte. The firmware is
1,181,008 bytes of app0's 2,097,152.

**Departures from the drawings.**

- Done is 130 x 56 px, as a memo's, where the design draws 112 x 52; see
  above for where it sits.
- The Panel menu lists the index's order (General, Light, Storage,
  Buttons, Keyboard, Text), not the old picker's.
- The heading rules start 12 px after the heading's text as this build
  measures it, which can differ from Figma's text box by a pixel.
- A tap on the panel's name at the right of the title row does nothing.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_prefs_index` checks the layout upright, turned and beside the
  strip with the six panels and with 18 names (positions from the design,
  alphabetical order, the empty section left out, pages of whole lines,
  rules clear of the scroll bar, the longest name in the narrowest
  column), a tap on each name and Done, the title row, the Panel menu,
  the keyboard over the index (the list's pixels unchanged), the sleep
  record with the index and without it, and Home's icon taller than wide
  upright and wider than tall turned. `test_power` checks the panel
  byte's bit both ways. `test_bar_icon_states` checks Home inside its slot
  held each way.
- `./scripts/sim_test.sh`: every case passes. The scenarios that open
  Preferences now go through the index; the counts of refreshes changed
  by the shows the Panel pop-up took and the closes it counted.
- `./scripts/build.sh` builds.
- No device access was performed. Nothing here has been seen on the X4 Pro.

Believed, needs the device: that the index's names are easy to hit and
read at Regular 24, that Home's grid reads as Home and its tiles' 1 px
holes survive fast refreshes, and that Done in the lower left is where a
thumb looks for it.

## 2026-11-30: Preferences' index, bigger targets and bolder names, and Home as drawn (branch `opus/prefs-index-bigger-targets`)

The owner tried the index on the device: "prefs index is lovely. just make
the touch targets a little bigger and the font a little bolder."

**Decision: Medium 24 for the names, not SemiBold.** Rendered in Mono at
the panel's pixels, Regular 24's stems are 1 or 2 px wide and Medium's
mostly 2, a step the eye sees; SemiBold 24 is barely heavier than Medium
and comes close to the headings' Bold 20, which would flatten the
difference between a heading and a name. The headings stay as they are:
they still read heavier than the names. The firmware already had
`kMedium24` in full ASCII (the keyboard's keys), so `kRegular24` is no
longer generated and its glyphs leave the firmware.

**Decision: 48 px lines, and each name's target its whole cell.** A line
of names grows from the design's 40 px to 48, the most that keeps 18
names on one page upright (4 headings of 32 px and 11 lines of 48 px,
656 of the 661 px from y 59 to the bar). The name sits 10 px down its
line. A name's target was its column, 232 x 40, starting 8 px left of the
text; now it is the whole cell, the first column reaching the area's left
edge and the last its right edge (or the scroll bar's edge when the list
pages), and the full 48 px line: upright 248 x 48 and 232 x 48.

**Decision: a heading does not end a page.** With taller lines, 18 names
above the keyboard would have ended page 1 with the Connection heading
alone; a heading that would end a page now starts the next with its
names.

What still fits, from the host tests:

| | 6 names | 18 names |
|---|---|---|
| Upright | one page | one page |
| Upright, keyboard open | one page, nothing moves when it opens | two pages (Connection and Apps on page 2) |
| Turned | one page | two pages (Memos and Reader on page 2) |
| Turned, keyboard strip open | one page | two pages, the same lines |

Before, 18 names fitted one page turned and beside the strip; only six
panels exist.

**Decision: Home is the drawing's "Proposed A", one shape held any way.**
The owner on the Home icon of the last change, the launcher's grid shaped
as held (4 x 5 upright, 6 x 3 turned): "oh no. the house icon is tooo
big. in vetical mode is hould just be two wide and 3 tall... wait. it's
the same 'arrow' whether it's rotated or not. just use your propsal A
icon." So Home is row R2-3's "Proposed A: a light roof, 2 px" at its own
size: three 10 x 10 tiles of 3 px with 2 px corners, 13 px apart, under a
2 px roof from (20, 32) up to (40, 22) and down to (60, 32), in the 80 px
slot's own coordinates. Its strokes' edges fall on whole pixels as drawn,
so it takes no half-pixel shift, and its Mono pixels equal the drawing's
Mono version exactly; the host test holds that bitmap. Like Menu and Full
refresh it pictures a thing, so it is the same held any way, drawn upright
to the reader. The coordinator's reading of "becomes a tall house in
portrait" as the launcher's shape held each way was wrong; it is gone,
with its test.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_prefs_index` checks the new line tops, the cells reaching the
  area's edges (a tap at x 0 and at x 479), the pages above with 6 and 18
  names held each way, the heading carried to page 2, the longest name in
  the narrowest column in Medium 24, and that the six names' pixels do not
  move when the keyboard opens. It also checks Home against the
  drawing's Mono pixels, and that the bar's Home is the same size upright
  and turned.
- `./scripts/sim_test.sh`: every case passes; `ui-text` taps Text at its
  new line.
- `./scripts/build.sh` builds.
- No device access was performed.

Believed, needs the device: that Medium 24 is bold enough on the glass,
that 48 px lines and the wider cells are big enough to hit, and that
Home's 2 px roof reads after fast refreshes.

## 2026-11-30: Every app reopens where it was left (branch `opus/reopen-where-left`)

Before, opening an app from the launcher started it fresh: Memos on its
list's first page, Preferences on its index. Only a sleep and its wake
came back to where the person was. Now Memos and Preferences keep where
they were left in the per-app `Unsaved` records that `src/ui/app_prefs.h`
already supported, and open there again.
[launcher.md](launcher.md#where-each-app-was-left) has the details.

**Decision: places as byte offsets, not line numbers.** A memo's place is
the cursor's offset while it was typed in, else the first shown line's
offset. Lines wrap again with Memos' Font and when the device is turned,
so a line number would point elsewhere after either; an offset does not.
It is how turning already keeps a memo's first line
(`firstShownOffset()`).

**Decision: write on leaving, and only a change.** The App records the
place of the app on screen as the person leaves it (Home, another app,
sleep, Restart), sets the app's bit in `takeAppPrefsChanged()` only when a
value differs, and the firmware writes the changed records with the other
app preferences. Nothing is written while typing or paging, so NVS sees at
most one write per app per change of app. The host tests count the
writes.

**Decision: the sleep record decides the screen at wake.** After a wake
from deep sleep, the screen is the sleep record's, as before; an app's
record decides only where the app opens when it is opened. Sleep writes
both from the same moment, so they agree; the coordinator agreed this
rule.

**Decision: the launcher keeps its page as before.** It is not an app
(it is never left for itself), and its page is already kept in memory and
in the sleep record; giving it an NVS record would add a write on every
app opened.

**Change to `AppPrefs::find()`:** it takes the kind, so an app may have a
`Saved` and an `Unsaved` spec under one name (`ap-memos`, `as-memos`).

**Tests changed by the behavior:** two older host tests and two simulator
scenarios went back to Memos or Preferences expecting a fresh start; they
now expect the place they left (`test_memo_new_and_delete`,
`test_keyboard_anywhere`, `ui-text`, `ui-bar-slots`).

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan.
  `test_apps_reopen` checks each app's place saved and restored on
  leaving, typing (cursor's place, keyboard open or closed), the list's
  page above the keyboard, Preferences' panel and index, sleep, a
  placeholder keeping nothing, the records through their stored form into
  a new App (a restart), a memo deleted since, and the NVS writes counted.
  `test_apps_reopen_after_import_and_restore` runs a real Import that cuts
  the memo short and a Restore that removes the memo left open.
- `./scripts/sim_test.sh`: every case passes, `ui-reopen` included.
- `./scripts/build.sh` builds.
- No device access was performed.

Believed, needs the device: that reopening where left feels right rather
than surprising, and that the NVS writes on leaving add no visible delay.

## 2026-11-30: Tasks (branch `opus/tasks-app`)

The launcher's Tasks icon opened a placeholder. Tasks is now a real app, a
to-do list in the spirit of Palm's To Do List, built from page "Tasks" of
the Figma design with the owner's decisions of 2026-11-30: layout C
(headings by due date), descriptions that wrap, typing in place, Palm's
due pick list with Set Date retitled Due Date, no categories yet, the
memo editor for the note, seven preferences, completed tasks in place by
default, and the card file as row 7 proposed. [tasks.md](tasks.md) has
what it does.

**Decision: Sort by means Due date or Priority.** Since C groups by due
date, Sort by offers Due date (C's headings, the default) and Priority
(one list by priority then due date, Palm's default). Ties go by the
order made. This was the coordinator's call; building it found no better
answer. One addition: Completed At the bottom puts done tasks under a
Done heading in the Priority list too, so the one heading there says
what they are.

**Decision: This week is the six days after today.** The calendar week
would be empty on a Sunday, and a weekday in the date column would name
two dates on some days. Six days keeps "Tue" unambiguous.

**Decision: the list is laid out whole, then paged.** Rows have different
heights once descriptions wrap, and headings take 40 px, so pages are
worked out from the rows (`App::taskLayout()`), cached until the tasks,
the date, the preferences, the area or the text being typed change. A
heading never ends a page alone; a page that starts inside a heading's
tasks repeats the heading.

**Decision: one source file for the screens.** `app.cpp` was 3,500 lines;
Tasks' screens are App members in `src/ui/app_tasks.cpp`, and the layout
both share moved to `src/ui/app_layout.h`. The note is the memo editor,
switched by `App::inEditor()` where the code asked for a memo.

**Decision: typing in place is not a line refresh.** A keypress in a
description asks for a fast refresh, drawn whole. The line-only draw is
the memo editor's; the panel's default line refresh is already a fast
refresh of the whole screen, so the saving would be draw time only. A
note, in the memo editor, keeps the line refresh.

**Change to the store: an app may put a record read from the card into
its own form** (`AppRules::normalise`, used by Import and Restore). Tasks
uses it so a file with no header, or with bad values, becomes a task as
Tasks writes one.

**Change to Backups: `snapshotFirst()`**, a snapshot asked for on its own
(reason `purge`), for Purge, which deletes nothing without one.

**Change to the sleep record's check:** screens 0 to 7 are accepted (6 and
7 are Tasks' list and note), where 0 to 4 were. Its format is unchanged.
Restore's list (5) was refused before and is now restored as Preferences >
Storage, as `App::restore()` already did.

**Wording:** Import's and Restore's questions and alerts name the one app
concerned ("memos", "tasks") and say "records" when both are, so the
memos-only screens read as before.

**Stored formats:** no existing record or setting changes. New: the
collection file `/store/tasks.db`, NVS keys `ap-tasks` (17 bytes) and
`as-tasks` (30 bytes), the card folder `/x4-pro-organizer/tasks/`, and
`tasks.txt` and seven `tasks-*` lines in each snapshot. Since a
snapshot's state hash covers every app, the first boot of this build
takes a new snapshot even with no tasks.

**Tests changed by it:** Preferences > Storage has a Tasks row, so its
buttons moved 52 px down in `test_ui` and in `ui-backups-2` and
`ui-restart`; Eject's log line counts two collections flushed
(`flushed=2`); the organizer's app preferences are five specs; the
sleep record's out-of-range screen is 8.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New in
  `test_ui` (`test/host/test_ui_tasks.h`): the record and card file, the
  body's two forms, Import's form; the list's order and headings for each
  Sort by and Completed, Due only, across midnight, a month's and a
  year's end, and the date column; the screens upright, turned, with the
  keyboard, in both render modes; tick, priority, the due pick list and
  Choose date; typing in place, New, Return, an empty task thrown away;
  Details, the note from Details and from the list, Delete; Preferences
  and their round trip through NVS and settings.txt; Purge with its
  snapshot, and with no card; Import (a changed file and one with no
  header) and Restore; reopening where left, through a restart, and a
  task deleted since.
- `./scripts/sim_test.sh`: every case passes; new `ui-tasks` in Mono and
  Gray4, its empty list equal to the host test's render.
- `./scripts/build.sh` builds.
- No device access was performed.

Believed, needs the device: whether wrapped rows and a row growing as it
is typed read well on the glass; how long laying out the list takes at
hundreds of tasks (every description is wrapped once per change).

## 2026-11-30: The Keyboard icon shows a chevron only while the keyboard is open (branch `opus/keyboard-icon-retract`)

The bar's Keyboard icon showed a chevron in both states: the way the
keyboard would open while it was closed, and the way it would close while
it was open. The owner's direction: "on the keyboard button. no chevron
saying to extend the keyboard. chevron appears to 'retract'. same
principle. keyboard itself shouldn't move on change." Closed, the icon is
now the keyboard alone; open, the same keyboard and a chevron pointing the
way it retracts: down upright, right with the right edge up, left with the
right edge down. [orientation.md](orientation.md#the-bars-arrows) has the
description.

**Decision: the icon takes the orientation and whether the keyboard is
open.** `drawKeyboardIcon(s, cx, cy, held, open)` replaces the version
that took an arrow, and `keyboardCloseArrow(held)` replaces
`keyboardArrow(held, open)`, since only the closing direction is drawn
now. The keyboard's pixels are unchanged, and the chevron uses the place
kept for it on that side (`keyboardChevronBox()`), the one the open state
used before. The places on the opening side (above upright, toward the
text turned) are no longer drawn in. The bar has one caller
(`chrome::deviceBar()`), so every slot the Keyboard action can sit in
draws the same way.

**Renders.** `bar-stays-sheet` (the bar upright and turned, keyboard open
and closed) and `bar-icon-states` (each icon state at 3x) change, and a
new `keyboard-icon-states` sheet draws the Keyboard's six states at 4x,
each in Mono and Gray4.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. The
  Keyboard checks in `test_ui` now say: the closing direction each way it
  is held; closed, nothing is drawn outside the keyboard; open, the
  chevron is drawn inside its kept place on the closing side, which does
  not touch the keyboard, and nothing else differs from closed; each state
  fits the 80 px slot with 6 px clear, Mono and Gray4.
- `./scripts/sim_test.sh`: every case passes.
- `./scripts/build.sh` builds.
- No device access was performed.

Believed, needs the device: that a chevron appearing and disappearing on
the glass reads as "this closes it" rather than as a flicker.

## 2026-12-01: Record categories in Memos and Tasks (branch `opus/record-categories`)

Goal: Palm-style categories for Memos' and Tasks' records, as designed on
page "Categories" of the Figma file and decided by the owner on
2026-12-01, on one model the launcher can use later (launcher categories
are not built). docs/memos.md, docs/tasks.md and docs/storage.md
("Categories") say what it does.

**Decision: the number in a field, not in the entry header.** A record
holds its category as the app field `category-number: 3` (absent for
Unfiled). Palm kept it in the record's attribute bits, and the store's
entry has two spare bytes after the title's length, but a field needs no
change to the store's format, keeps the store free of what a category
is, and reads as Unfiled in every record from before this build with no
migration. The key is not `category`, so a number can never be mistaken
for a name on its way to or from the card.

**Decision: a card form on the collection.** The card shows the name
(`category: Work`), the store the number. `Collection::setCardForm` takes
a `CardForm` (`store::CategoryForm`): `toCard` for the card copy,
snapshots and Import's write-back; `fromCard` (names it knows become
numbers, nothing else changes) for Import's reading and Restore;
`resolve` (a name not known made, or Unfiled at the limit) only when the
import or restore is run, so a person who cancels Import's question
leaves the categories as they were. The card file's `hash:` line is the
hash of the card's form, so the card copy's rules (an unedited copy, an
edited one, one of another revision) hold as they were. A rename marks the
category's records' copies waiting in memory (`Collection::recopy`); a
restart before they are written is covered by the boot's full catch-up,
which finds the old name's hash and writes the file again.

**Decision: the lists in a collection of their own,**
`/store/categories.db`, one record per app, rather than NVS (they are data,
not preferences, and grow with the person's names) or the apps' own files
(they would show up as a memo). It is not copied to the card as records:
the card gets categories.txt instead. Its record ids come from the
collection's own sequence, not the chip's random numbers, so the
simulator's memo and task ids are as its scenarios expect.

**Decision: numbers are never given again in an app** (a `next` counter
in the record), so a number left in a record by a write that did not reach
flash can never come to mean another category.

**Decision (the brief's reading, carried out): New and Rename open a name
dialog,** a field, OK and Cancel, the keyboard below it, closed again with
it. New starts with a capital (shift on). Return is OK. Beyond the brief,
and mine: New with a name that exists, or All or Unfiled, shows an alert
and goes back to the name, as Rename onto All or Unfiled does; a merge's
Cancel goes back to Edit Categories with nothing changed; the keyboard
closes for a question that goes back to Edit Categories (Delete, Merge,
the limit) and stays for a name to change.

**Decision: whatever showed a category follows its records.** A list
showing a category deleted shows Unfiled; one merged, the category it
merged into. The design does not say; All was the other choice, and
would leave the person somewhere they did not go.

**Decision: Edit Categories' first line chosen** is the category showing
(or the memo's, or Details'), else the first, so Rename and Delete… are
never dead buttons. The list shows seven lines upright, six turned, and
pages with Up and Down and its arrows.

**Decision: Edit Categories… is in Details' pickers and the memo's own,**
as the design draws them; from Details it comes back to Details.

**Change: a popup list of 18 choices turned** (15 categories, All, Unfiled
and Edit Categories…) has 48 px rows in its two columns, where two columns
of 60 px rows would run off a 480 px area (`chrome::popupItemHeight`).
Every list that fitted before is as it was.

**Change: Tasks Preferences has eight rows** (Categories: Hidden or
Shown), which do not fit 72 px apart in 708 px: the dialog is compact
upright too, rows 46 px apart, and turned they close to 40 px. The
`tasks-*` lines in settings.txt gain `tasks-categories`.

**Change: Task Details is 448 px tall,** its rows 68 px apart, so with
the Category row it still ends above the keyboard (it would have been 4
px into it at 72).

**Change: a memo's save keeps its fields.** `MemoBook::save` stored no
fields; a field a file brought in by Import was dropped at the memo's next
save. It now keeps them, setting only the category.

**Change: memo numbering.** A memo is numbered among the list's memos;
one moved out of the list from inside it (its picker, Details) among its
new category's.

**Stored formats.** Nothing existing is rewritten; existing memos and
tasks load as they are and read as Unfiled.

- New in flash: `/store/categories.db` (the collection format, unchanged),
  written at the first boot of this build with Personal and Work for
  Memos and Tasks.
- Memo and task records gain the optional field `category-number`, only
  when a record is put in a category.
- NVS: `ap-tasks` 17 to 18 bytes (Categories added at the end, same
  version), `as-memos` 26 to 30 and `as-tasks` 30 to 34 bytes (the
  category showing, added at the end). Older records load with the new
  value at its default (Hidden, All).
- Card: record files gain `category: <name>` for a record not Unfiled;
  `/x4-pro-organizer/categories.txt` is new; each snapshot gains
  categories.txt and the manifest line `categories: yes`, and settings.txt
  `tasks-categories`. The store's state hash covers the categories, so the
  first boot of this build takes a new snapshot.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New:
  `test_categories` (the model, seeding once and not after a seed is
  deleted, the limit, names, the card form both ways, a rename rewriting
  card files at the same revision with nothing written to the memos'
  file, categories.txt and a foreign one left alone, snapshots, Import
  with known, unknown and over-limit names, Restore with categories, and a
  store and a snapshot from before categories), and in `test_ui`
  (`test/host/test_ui_categories.h`) the pickers' order, filtering, New
  under All and under a category, the name dialog's empty and long names,
  a name taken, rename, merge, delete with records, the limit, Memo
  Details, Task Details, the memo's own picker, Show Categories, 15
  categories turned, reopening with a category showing through Home and a
  deep sleep, and Import's summary; renders upright and turned in Mono and
  Gray4.
- `./scripts/sim_test.sh`: every case passes. New `ui-categories` in Mono
  and Gray4 with a card: categories.txt, the memo's and the task's files
  naming their categories, the rename's file written again at the same
  revision.
- No device access was performed.

Believed, needs the device: whether the name dialog over the keys and the
picker's lists read well and are quick on the glass; whether the gray
category column reads in Gray4 and in Mono (black there); how long a
delete or merge of a large category takes (one write of every record
moved).

## 2026-12-01: Calc (branch `opus/calc`)

The launcher's Calc icon opened a placeholder. Calc is now a real app, a
pocket calculator in the spirit of Palm's Calculator. There was no design
round: the owner asked for a basic one and left the calls to the build.
[calc.md](calc.md) has what it does.

**Decision: a pocket calculator's arithmetic, kept to 12 digits.** Left to
right, repeat =, Casio-style % (a share of the first number with + and −),
and Error until C. Numbers are doubles, and every result is rounded to 12
significant digits (`%.11e` and back) before it is kept. That is what
removes `0.1 + 0.2`'s artefact, and keeps a chain from adding up its
roundings. A decimal type of its own was the alternative; for a 12-digit
display the rounding gives the same answers with less code.

**Decision: the display holds twelve digits, places after the point
included,** as a 12-digit pocket calculator's does, with an exponent from
1e12 and below 0.00001. A first try kept twelve *significant* digits for
small numbers, which made 0.000012345678 fourteen characters, wider than
the display beside the keyboard's strip.

**Decision: the arrangement with the bigger keys.** Four by six upright;
six by four turned and above the keyboard, chosen by the keys' shorter
side, so above the keyboard the keys are 68 x 66 px rather than 106 x 41.

**Decision: no Edit menu.** There is no clipboard: Memos' Edit items open
"Not implemented". A Copy only Calc could paste was left out (design axiom
1).

**Fonts.** `tools/fontgen.cpp` takes UTF-8 character lists now, and a list
of extra characters after all of ASCII, and sorts each font's glyphs (it
relied on the lists being in code order). New: `kBold36Keys` and
`kBold28Keys` for the keys; `.` and `−` in `kBold48` for the display; `×`,
`÷` and `−` in `kMedium26` for Recent Calculations. Every glyph that was
there before is drawn as it was; `fonts.cpp`'s diff is mostly `kBold48`'s
offsets moving for the point.

**Change to the sleep record's check:** screens 0 to 8 are accepted (8 is
Calc). Its format is unchanged.

**Stored formats:** nothing existing changes. New: the NVS key `as-calc`
(38 bytes). The tape is in memory only.

**Tests changed by it:** the tests that used Calc as the placeholder app
use Calendar (`placeholder-calendar` render, the Options menu, reopening);
the organizer's app preferences are six specs; the sleep record's
out-of-range screen is 9. `scripts/draw_bench.sh` was missing Tasks'
sources and now builds again.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New
  (`test/host/test_ui_calc.h`): chaining, repeat =, a sign replaced, %,
  the memory, +/−, CE, Back, Error until C (also mid-chain), 0.1 + 0.2,
  1 ÷ 3 × 3, twelve digits typed, long and small numbers and the
  exponent, 1e100 as Error, the tape and its ten lines, the saved state's
  round trip (mid-calculation, typing, Error, a bad word, zeros); the
  screen upright, mid-calculation, Error, the menu, Recent Calculations,
  with the keyboard, turned and beside the strip, in both render modes;
  taps in the gaps between keys; leaving and reopening, a restart through
  NVS's bytes, and a deep sleep's restore.
- `./scripts/sim_test.sh`: every case passes; new `ui-calc` in Mono and
  Gray4, its first screen equal to the host test's render.
- `./scripts/build.sh` builds (Flash 58.7%, RAM 14.8%, on top of record
  categories; Calc adds about 21 KB of flash).
- No device access was performed.

Believed, needs the device: whether the keys are big enough and quick
enough with one fast refresh each, and whether the display's small marks
(M and the waiting sign) read on the glass.

## 2026-12-01: Clock (branch `opus/clock`)

The launcher's Clock icon opened a placeholder. Clock is now a real app:
the time large, the weekday and the date, redrawn as the minute changes,
with Set Time… and Set Date… in its Options menu. No design round; the
owner left the calls to the build. [clock.md](clock.md) has what it does.

**Decision: the sleep screen's face.** The time in Set Time's 120 px
digits with am or pm, and the long date under it, as the sleep screen
draws them, so the time looks the same awake and asleep and no new font
was needed. "12:59" is 330 px wide at 120 px, which also fits turned
beside the keyboard's strip.

**Decision: `App::tick()`, called on every pass of the loop.** The App had
no way to ask for a redraw on its own: every refresh followed an input or
a reading (battery, storage). `tick()` is that way, for the passing of
time; Timer will use it too. On Clock's face it asks for a fast refresh
when the minute changes, and a full one on the hour. The screen is drawn
whole; a fast refresh moves only the pixels that changed, so only the
digits and the bar's time move (checked by the host tests on the title
row and the date's rows).

**Decision: a full refresh on the hour.** A guess at how often a face of
big digits left up needs its ghosts cleared. It is one constant to move
once the glass has been seen.

**Not built: keeping the clock right while asleep.** A sleep screen woken
each minute to redraw its time would cost, believed, about a second of
the chip and the panel's waveform each minute, about 16 mAh a day, and a
boot each minute once in deep sleep. Not clearly cheap, so it is a note in
[clock.md](clock.md#sleep). On the charger the device does not sleep, so
Clock is a desk clock there.

**No 12/24-hour or date setting to follow:** Preferences has none. Clock
uses the same formatting as the rest of the organizer.

**Change to the sleep record's check:** screens 0 to 9 (9 is Clock). Its
format is unchanged. **Stored formats:** nothing new, nothing changed.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New
  (`test/host/test_ui_clock.h`): the face upright, with the menu, above the
  keyboard, turned and with the clock not set, in both render modes; no
  tick in the same minute, a fast one at the next and a full one on the
  hour; the title row and the date unchanged between two minutes; no tick
  with a menu open, on another screen or asleep; Set Time… and Set Date…
  from the menu, and the question when the clock is not set; the sleep
  record and a deep sleep's restore.
- `./scripts/sim_test.sh`: every case passes; new `ui-clock` in Mono and
  Gray4, its first screen equal to the host test's render, and the minute
  turned with one fast refresh.
- `./scripts/build.sh` builds (Flash 58.8%, RAM 14.8%; Clock adds about 1.6 KB).
- No device access was performed.

Believed, needs the device: how much a face of big digits ghosts over an
hour of fast refreshes, and whether anything but the digits visibly moves.

## 2026-12-01: Timer (branch `opus/timer`)

The launcher's Timer icon opened a placeholder. Timer is now a real app:
a countdown set in minutes and seconds or from five presets, that keeps
running through sleep and a restart, and when it ends wakes the device,
shows "Timer done" over whatever is on screen, blinks the screen and
pulses the frontlight. The owner's words: "maybe timer (blink the screen
when it goes off kind of thing. I don't think we have audio)". No design
round. [timer.md](timer.md) has what it does.

**Decision: the end is a time on the organizer's clock.** The clock chip's
time, kept in `as-timer` at every change (not only on leaving Timer, since
it runs wherever the person is). A restart, a deep sleep or a light sleep
all come back to the same end, and the timer goes off at the first
`App::tick()` past it.

**Decision: the ESP32's own timer wakes the device, armed a little early.**
Light sleep ends at the hour or at the timer's wake, whichever is first;
deep sleep arms `esp_sleep_enable_timer_wakeup` beside the button's ext1.
That timer runs from the internal RC oscillator, which drifts, so the wake
is armed 1/32 of what is left early, at most 30 s; awake, the App reads the
clock chip and sounds the timer on time. Planned by pure functions in
`power.h` (`timerWakeInMs`, `planLightSleep`), tested in `test_power`.

**Not used: the BM8563's own alarm or timer interrupt.** FreeInk's X4 Pro
profile has no GPIO for the chip's INT line (its sensors field has the
address only), and nothing in the hardware journal traces it. On the M5
PaperS3 the SDK says that line goes to a power latch, not to the ESP32.
Until it is traced on this board there is nothing to use, and the ESP32's
timer is the simpler path anyway.

**Decision: the alert over the screen there is, asleep or awake.** The
coordinator's default opened Timer when it woke the device; keeping one
rule (axiom 1) was preferred, as Palm's alarms showed over any app. A menu
or popup closes for it; a dialog keeps it waiting, while the screen blinks
anyway.

**The alert is the house alert** (icon, plain text, OK), as Categories'
are, with a clock's hands in its circle. The first build drew it in the
"Not implemented" box's dashed frame, which the coordinator's review found
read as a placeholder.

**Decision: the blinks.** Two inversions of 0.7 s every 5 s, each step a
fast refresh, for a minute or until OK, then a full refresh to clear them;
the frontlight on at full while inverted, even when it is off, and back as
Preferences has it after (main.cpp's `applyLight()` takes the App's
`timerLightPulse()`). Auto-sleep is held off for that minute.

**Decision: the countdown moves once a minute, then each second.** With
more than a minute left the display steps by whole minutes from the start
(2:30, 1:30, 1:00), then every second of the last minute: never below what
is left, never above it by a minute, one fast refresh a minute.

**The simulator** models both timer wakes: light sleep ends at the time
asked, and a deep sleep's armed wake is kept with the RTC memory, so the
next run (with `--slept-ms` past it) boots woken by the timer. A new
`--keep-nvs` keeps NVS beside `--flash-dir`, so that run reads `as-timer`;
it is off unless asked, because the scenarios written before it expect an
empty NVS at each run (`ui-memo-persist-2` reopened Memos elsewhere when it
was always on).

**Change to the sleep record's check:** screens 0 to 10 (10 is Timer). Its
format is unchanged. **Stored formats:** nothing existing changes; new NVS
key `as-timer` (30 bytes).

**Also:** the alert box's rectangles moved from `app.cpp` to
`app_layout.h`, for Timer's alert; `docs/simulator.md` lists the Calc,
Clock and Timer cases.

Verified offline on this branch:

- `./scripts/host_test.sh`: every test passes with ASan and UBSan. New:
  `test_power`'s `test_timer_wake` (the early wake, the light sleep's
  plan); `test_ui_timer.h`: formatting and the serial command's parse; the
  countdown, the display's minute steps, pause, resume, reset, a duration
  of 0, the saved state across a restart (running, past its end, paused,
  done, nothing saved, nonsense); the screen idle, set, running, paused,
  with the keyboard, turned, in both render modes; a tick per minute;
  going off over the launcher, inverted at once with the light on, the 24
  blinks and 48 refreshes of the minute, the stop and its full refresh,
  OK; over a menu, over a dialog, Home as OK; the serial start anywhere
  and refused out of range; asleep with it running (the sleep screen's
  line), an early wake that waits, a sleep with the alert up; a deep
  sleep's boot with it running and with it done.
- `./scripts/sim_test.sh`: every case passes; new `ui-timer-open` (Mono
  and Gray4, equal to the host test's render), `ui-timer` (Mono: 25
  blinks and 25 light pulses counted on the model's light),
  `ui-timer-light-sleep` and `ui-timer-deep-sleep-1`, `-2`. `ui-timer`
  does not run in Gray4: there the last minute's refresh each second,
  blocking for 2.2 s, leaves no gap for the Home press. The default build
  queues taps and is not affected; the limit is in timer.md.
- `./scripts/build.sh` builds (Flash 59.1%, RAM 14.8%; Timer adds about
  7 KB).
- No device access was performed.

Believed, needs the device: how the blinks look and ghost, whether 0.7 s
steps keep up with the panel, how far the RC timer drifts over a long
sleep, and that `esp_sleep_enable_timer_wakeup` beside ext1 wakes the X4
Pro from deep sleep as ESP-IDF documents.

## 2026-12-01: The placeholder apps go; the launcher's categories (branch `opus/cull-and-launcher-categories`)

Goal: a "real production" posture, where everything on screen does what
it says, and the launcher's categories the owner asked for with the cull:
"in palmOS, pressing the home button cycled categories ... add at least
one [category] in addition to unfiled and all when we do the fake icon
cull." Design: Figma page "Categories", rows 6a, 6b, 6c, R2-6c (Proposal
A, which the owner agreed) and 7.

**The cull.** The launcher shows Calc, Clock, Memos, Prefs, Tasks and
Timer. The 17 placeholder apps' icons, the placeholder screen, and the two
fonts only their icons used (the Calendar icon's day digits, the Expense
icon's dollar sign) are gone; git keeps the drawings. The label fonts keep
the placeholder names' letters: cutting them down needs `generate_fonts.sh`
run again, with its downloads, for a saving left for later.

**Decision: stored numbers stay, gaps and all.** `AppId` keeps each real
app's number (Calc 0, Clock 3, Memos 10, Prefs 12, Tasks 18, Timer 19);
the others are never given again. Every place a number is stored was
looked for:

- The sleep record (48 bytes, version 2): its screen byte (4 was the
  placeholder screen) and the placeholder's app number. Neither the size
  nor the version changed: the app number byte is written 0 and read and
  ignored, a record from today's build holding 0 to 22 still decodes, and
  screen 4 restores the launcher. Its launcher page is clamped to the
  pages of the category shown.
- Button and bar-slot actions: none opens an app (`ButtonAction` has no
  such action), so nothing there names one.
- Where each app was left (`as-<app>`): keyed by the app's name, never by
  its number.
- The launcher's page: in memory and the sleep record, as before.

**Every menu item works or is gone.** The items that opened "Not
implemented": the launcher's App > Delete… and Info…, and the Edit menu
(Undo, Cut, Copy, Paste) in Memos, a memo, Tasks and a task's note.
Category… is built; the rest went, and `kNotImplemented` with them. An
item no handler takes now logs `ui: menu item unhandled`, and a host test
opens every item of the launcher's, Memos' (list and memo), Tasks' (with
no task chosen), Calc's, Clock's, Timer's and Preferences' menus and
checks none does. Restore's list (About), a task's note (New Task,
Delete Note…) and Delete Task… are handled by name in the same code; the
test does not reach them.

**Decision: the launcher's categories in the same store, its apps as
members.** The launcher registers as a third app in the `categories`
collection, seeded once with Main, System and Utilities. Its apps are not
records, so each app's category is a field on the launcher's own record,
`app-calc: 3`, keyed by the app's name. Alternatives were a record per
app (more writes for App > Category…'s OK, and an Import path they do not
need) or NVS (not in snapshots). A store from before gains the launcher's
record at its first boot; firmware from before ignores it. categories.txt
gains `launcher:` and `app-` lines; Restore reads them by name, and a
snapshot with neither leaves the launcher as it is, since it was taken
before the launcher had categories (Memos' and Tasks' rule, "a text that
names none had none", would have emptied it).

**Decision: the category shown is the launcher's state, written at every
change.** `as-launcher` (14 bytes), like Timer's, not on leaving: the
launcher is left by opening an app, but also by a restart from any
screen, and a write per Home press is small. The sleep record keeps its
page; the category comes from `as-launcher` at boot.

**Home steps.** A to Z, then Unfiled, then All, wrapping, passing a
category with no apps (Unfiled included). Home already on the launcher
used to do nothing (`ui: home already_launcher`); it now steps, so the
tests and scenarios that pressed it to check nothing happened check the
step instead.

**App > Category…** follows R2-6c's Proposal A: a row per app, the dialog's
foot at y 694, growing until it would reach y 22, then paging eight a
page upright and five turned, with the launcher's scroll bar inside its
right edge. `chrome::scrollBarIn` draws the same bar between any two
heights; the screen's bar is it from the title row, byte for byte as
before. The tests give the App a 23-app list (`setLauncherApps`) to see
it page, and to keep the launcher's paging, the keyboard's jump and the
turned launcher's second page tested, which six apps on one page no
longer show.

Not run: the device. Simulator and host tests only.

## 2026-12-01: Edit Categories' buttons, every task row's date, a lighter scroll bar (branch `opus/edit-categories-and-task-date-fixes`)

On top of the launcher's categories (the scroll bar's drawing and App >
Category… are there).

**Edit Categories' buttons.** "Rename" (94 px in SemiBold 24) and
"Delete…" (98 px) nearly filled four equal 102 px buttons. The four now
share the same 408 px by need: OK 80, New 88, Rename 120, Delete… 120. The
alert-style smaller font was the other choice; it would have made these
four buttons the only command buttons in another size.

**Every Tasks row has its date column.** A task under Today or No date
draws no date, and until now its row had no column there, so its due date
could be changed only from Details. The column, its tap target and its
width are now on every row (design axiom 1): the blank spot opens the due
pick list, which opens over the column's right edge. Descriptions under
those headings wrap a little sooner, as everywhere else.

**The scroll bar,** at the owner's word ("the stippled line is a lot. we
can use just gray ... make the bar 1/3 or so of the width of the arrow
head. the full length of the bar should be a very light gray. the filled
in area of the bar should be a medium gray"). Arrows unchanged (12 px);
thumb 4 px. Gray4: a 2 px track of light gray (0xAA, the panel's lightest
level) and a dark gray (0x55) thumb. Mono, the default render, has no
gray, and a dither is what the dotted track was: it draws a 1 px solid
track and a 4 px solid black thumb, as light and thin as 1 bit allows
without the stipple. One function draws every scroll bar, so each screen
changed with it: the launcher (with more than one page), the Memos and
Tasks lists, a memo and a note, Preferences' index and panels, Restore's
list, App > Category…. Edit Categories' list keeps its own arrows.

Not run: the device.

## 2026-12-01: Palm-like pixel fonts at 3x, and every screen on them (branch `opus/palm-3x-fonts`)

The owner threw out Inter and the other outline candidates: fresh pixel
fonts "in the vein of specifically the palm default font (and its bold,
big, and big-bold cousins)", derived from this panel's pixel density, and
"one, operational, no matter if stylistically non optimal, 3x crisp, font"
as the foundation to iterate from. [fonts.md](fonts.md) is the full
account.

**Why 3x.** The panel is about 219 ppi, so its 480 px span about 56 mm,
an m500's 160 px about 57 mm: three pixels here are one of Palm's at the
same size in the hand. The metrics are Palm's system fonts' tripled
(Standard: a 33 px line, caps 21, x-height 15, 3 px stems; Large: 42, 27,
21). The 219 ppi is the X4's panel datasheet's; that the X4 Pro's panel
is the same is believed, not confirmed.

**Decision: skeletons stroked with a pen, then grids as the source.** A
glyph is centre lines with corners rounded on the 3x grid, stroked with
the style's pen (3 x 3 for Standard and Large, 5 x 3 for the bold styles)
by `tools/palm3x/draw_glyphs.py`. The same skeleton makes all four styles
and both digit sizes, which is what made 215 glyphs a style practical. The
script wrote the grids in `fonts/palm3x/` once; from there the grids are
the source, edited by hand, and the script only fills in what is missing
unless told to redraw. A pen with rounded corners (|dx|^3 + |dy|^3) was
chosen over a square one after a first render: the square pen filled the
inside of every rounded corner ("e" and "o" closed up at 15 px).

**Decision: the bold pen is 5 across and 3 down.** Tripling Palm's 1x
bold would give 6 px stems, which leave no room in a 15 px x-height for
the three bars and two counters of "e". Keeping the horizontals at 3 px
is what Palm's 1x bold did (heavier verticals only); that its
double-density bold did the same is a belief, not measured, since no Palm
font data was opened.

**Decision: 1 bit in the Font struct, not a new renderer.** `Font` gains
`bitsPerPixel` (4 for Inter, 1 here) and a fallback glyph; `Surface::text`
draws a 1-bit glyph as whole pixels of the ink tone. Inter's fonts are
untouched and unused, so this pull request can be reverted by itself;
the next removes them.

**Decision: keep the layout grid where it fits.** Standard and Bold take
Memos' old Medium geometry (52 px lines, 62 px list rows, 56 px bands),
Large and Large Bold the old Large's (64, 72, 56). The display digits keep
the boxes of the Inter Bold 120 and 48 px fonts they replace, so Clock,
Timer, Set Time, Set Date, Calc and the sleep screen keep their places.
What did not fit was moved: Preferences > Keyboard's "Show lowercase
letters:" has a line of its own, its picker under it; the Buttons panel's labels end at 252 px so
"Bottom button:" fits in Bold; the launcher's build id is cut with an
ellipsis before the category picker.

**Stored data.** `ap-memos` and `ap-tasks` go to version 2: Font is
Standard, Bold, Large, Large Bold. `AppPrefsSpec` gains an upgrade hook,
and a version 1 record loads Small and Medium as Standard and Large as
Large, the other values as they were; settings.txt's old words load the
same way through `AppPref` aliases. Preferences > Text's stored label
style is unchanged; its Weight now picks Standard or Bold, Size and
Rendering do nothing until they are removed.

**UTF-8.** The editor measured only ASCII; a memo brought in from a card
can hold Latin-1 now drawn. `text.cpp` measures a character on its first
byte, offsetAtX never returns the middle of one, and Delete takes a whole
character.

**Flash.** The six fonts are 65,954 bytes; Inter's glyphs were 363,145.
The firmware's linker already drops the unused Inter, so the app goes from
1,247,643 to 951,547 bytes in this change; removing Inter's source after
it saves little more flash.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: Inter, its generator and FreeType removed; the Text panel keeps Spacing (branch `opus/remove-outline-fonts`)

The follow-up to the pixel fonts ([fonts.md](fonts.md)): Inter's glyphs
(`src/ui/fonts.*`), `tools/fontgen.cpp` with FreeType's module list,
`scripts/generate_fonts.sh` and the FreeType and Inter downloads it made,
the vendored `stb_truetype.h` (used only by fontgen) and Inter's license
file are gone. So is the 4-bit glyph format: `Font` is 1-bit only, every
font has its fallback box, and `Surface::text` lost the coverage path and
its 4 KB tone table.

**Preferences > Text keeps Spacing only.** Size, Weight and Rendering
chose among Inter's 27 label cuts. **Decision: keep the record's bytes.**
The four label bytes stay in the version 7 settings record, so its size
and version do not change and a record written by either build loads in
the other: size, weight and rendering are written as v0.1's 20 px, Medium
and Standard, and on reading they are checked against the ranges they had
(a record out of them is refused, as before) and ignored. settings.txt
writes `label-spacing` only; an older file's `label-size`, `label-weight`
and `label-rendering` lines are skipped. The preview's launcher cells move
up under the one row.

**Flash and RAM.** The app goes from 951,547 to 950,795 bytes; the linker
had already dropped Inter's glyphs once nothing drew them. Static RAM goes
from 48,540 to 44,436 bytes.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: The system font, font families, and Thin (branch `opus/system-font-families`)

Phase 2 of the pixel fonts, after Fonts4OS5 on Palm: the owner wants "a
fonts4OS4 style configuration in preferences", and remembers "the clies
famously had a thin font". [fonts.md](fonts.md) is the full account.

**Decision: a family is the four styles; the styles stay the roles.**
Every text keeps the style it had (Bold titles, Standard lists, the Font
preference's four); the family picks which drawing of the style it gets.
`fonts::kStandard`, `kBold`, `kLarge` and `kLargeBold` stay the names
every screen uses, now copies of the chosen family's fonts that
`fonts::useFamily()` rewrites in place. No screen's code changed, and a
pointer to a style held in a layout table follows the change. The cost:
a cache keyed on a font's address would not notice, so the memo editor's
wrap cache and Tasks' layout key on the family (its glyph table) too.

**Decision: the display digits stay one set.** They are drawn heavy to
read across a room, and a family's character is in its text. Calc's
display and Clock's time are the same in Thin as in Classic.

**Decision: sources move to a folder a set.** `fonts/palm3x/` became
`fonts/classic/`, `fonts/thin/` and `fonts/digits/`; `tools/palm3x/` and
`scripts/generate_palm3x_fonts.sh` became `tools/fonts/` and
`scripts/generate_fonts.sh`; `src/ui/palm3x_fonts.*` became the
generated `font_data.h` and one `font_data_<set>.cpp` a folder, with the
hand-written `fonts.h`/`fonts.cpp` choosing among them. No brand name is
in a file name. Classic's grids are unchanged except for their header
comments.

**Thin's metrics are Classic's.** A Clié pixel is about 1.44 of this
panel's (152 ppi from the PEG-NR70's 320 x 480 on 3.8 in, against 219),
and Sony's high-resolution fonts are believed to have been Palm's metrics
doubled, so Thin at three times Palm is right, and every screen keeps
its layout. That belief rests on Hi-Res Assist measuring with Palm's fonts
and drawing with Sony's, which only works at equal metrics; nothing of
Sony's was opened.

**Decision: pens 2 x 2, bold 3 x 2; counters 1.17 times Classic's.** A
1 px stroke would be 0.7 of a Clié pixel and likely too faint for the
fast refresh; 2 px is the nearest whole width. The bold doubles the
verticals' weight as Palm's did and keeps the horizontals, as Classic's
bold does. With thinner stems alone a line would be about a sixth
narrower; the wider counters keep it within about 5% of Classic's
(Standard, Large) and 12% (bold). The same skeletons serve; Thin is a
first draft from them, not hand-tuned.

**Stored data.** The settings record goes to format 8, 40 bytes: one
byte at the end, the family (0 Classic, 1 Thin). Format 7 and older load
as Classic; firmware from before refuses format 8 and starts from its
defaults, as for any newer record. settings.txt gains `system-font:
Classic` after the buttons; a file without the line leaves the family as
it is. Because settings.txt is in the snapshot's state hash, the first
boot after the update writes one new snapshot even if nothing else
changed. No app record changes.

**Flash.** Thin is 44,715 bytes (30,875 of bitmaps, 13,840 of glyph
tables); the app goes from 950,795 to 996,131 bytes of its 2 MB slot,
and static RAM from 44,436 to 44,524 (the four styles in use).

**Tests.** The UI tests run twice, in Classic and in Thin
(`test_ui --family thin`), and every one passes in both: the screens'
own measurements follow the family. The font tests check every family's
metrics, glyph set and stems, and that Thin has less ink than Classic in
every style.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: The Medium family; the System font picker shows each family in itself; Thin's small marks (branch `opus/medium-font-family`)

The third family, after the fonts of HandEra's 330, which the owner used
through Fonts4OS5: "medium chunky but still thin and small variants
available". [fonts.md](fonts.md#compact) is the full account.

**Decision: a grid of 2 x 2 blocks.** The 330's screen was 240 x 320 on
2.2 x 2.9 in, about 110 ppi, so one of its pixels is 2.0 of this panel's.
Medium is drawn on blocks of 2 x 2: every stem, edge and metric on a
block's edge, which the host tests check glyph by glyph.

**Decision: smaller metrics, the same caps middle.** Standard is a 30 px
line with 16 px capitals and a 12 px x-height (8 and 6 blocks); Large 38,
20 and 14. The ascent puts the capitals' middle where Classic's is, so
every text placed by its top sits centered in the same rows. No screen's
layout changed, and every screen test passes in Medium as in Classic and
Thin. **The rows keep their heights**: a line of Medium holds about a
quarter more text, and the memo rows, bands and list rows stay as they
are. Tighter rows for Medium are a later choice if the glass shows them
sparse.

**Decision: drawn by hand, not Classic with another pen.** At 8 blocks to
the capital, the stroked skeletons quantized to blocks broke the figures,
the s, the k and most symbols. Medium Standard is drawn block by block in
`tools/fonts/medium_hand.py` (160 glyphs), the accented letters composed
from a base and seven hand-drawn accents; Large has its figures and about
60 characters by hand and the rest from the skeletons on the block grid.
The bold styles are the regular widened by a block, as Palm's bold fonts
were made, keeping a one-block gap open.

**The System font picker** draws each family's name in that family's
Standard (`chrome::popupList`'s `itemFonts`), as a font menu does.

**Thin's small marks**, touched up by hand in its grids: the cedilla is a
thin hook, the ordinal ª in Standard and Bold has an open bowl, and the
bold styles' dieresis dots are 2 px apart. The % and the superscript
figures were left.

**Flash.** Medium is 32,074 bytes (18,234 of bitmaps, 13,840 of glyph
tables); the app goes from 996,131 to 1,028,399 bytes, static RAM from
44,524 to 44,532.

**Stored data.** No new format: the settings record's family byte (format
8) takes 2 for Medium. Format 8 firmware from before Medium refuses a
record holding it and starts from its defaults; settings.txt says
`system-font: Medium`.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: The sleep screen: the date large, the time small, white on black (branch `opus/sleep-screen-big-date`)

The owner: "lock screen: we should make the date big, time small. and we
should do the whole thing in WOB. no need for a figma pass, just send
it." The time on the sleep screen was when it fell asleep, so it goes
stale; the date is what a glance wants. [power.md](power.md) describes
the screen.

**Layout.** The weekday in Large Bold, the day of the month in Digits
Large, the month and year in Large, stacked and centered; then, in
Standard, "Asleep since 9:41 am", the battery, a timer's line, a rule and
the wake hint (or the sleep at 3%'s four lines). The column is laid out
from its lines' heights and centered down the screen, so it holds in every
family and turned; the day is spaced by its figures' ink, not Digits
Large's 145 px line. **Decision: Digits Large turned too.** The tallest
column, the sleep at 3% turned, is about 450 px of 480 in Classic, so
Digits Medium was not needed. Upright the gaps are wider (64 px before the
small lines, 28 around the rule; 24 and 18 turned).

**White on black** is the whole screen, every variant, Mono and Gray4: a
black clear and white text and rule. **Refresh.** Unchanged and already
full both ways: the sleep screen is drawn with a full, blocking refresh,
and a wake from light sleep redraws with a full refresh (`App::wake()`);
a deep-sleep wake is a boot.

**Tests.** `test_sleep_screens` draws seven kinds (battery, no battery, a
long date in the evening, the sleep at 3%, a timer running, a timer gone
off, no clock), upright and turned, and checks each in both render modes:
only black and white, the screen black at its edges, the lines inside a
12 px margin and centered down it. The UI tests run it in all three
families.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: The project is PxOS; the card's folder moves to /pxos (branch `opus/pxos-rename`)

The owner renamed the project from x4-pro-organizer to PxOS. Everything
that names the project changes: the README, the About box, the USB
manufacturer string, the build scripts' banners, the card folder
(`/pxos`), and the first lines the firmware writes in its own files
(`pxos store`, `pxos snapshot`, `pxos settings`, `pxos categories`). What
names the hardware keeps X4: the `x4pro-*` environments,
`docs/x4-pro-bringup.md`, the Xteink X4 Pro itself, and the earlier
entries of this journal, which are history. The Figma links keep the
board's own name.

**Decision: move the folder with one rename at the card check.** The
owner's card already holds records, backups, `store.txt` and
`categories.txt` in `/x4-pro-organizer/`. The check renames that folder
to `/pxos/` right after mounting and before the card copy, Test card or
anything else uses the card. One FatFs `f_rename` rewrites root-folder
entries and copies nothing, so the move is instant whatever the card
holds. The other way considered was copying file by file and deleting
the old ones: no two names ever share data, but it is slow on a full
card, needs a file whole in memory to copy it, and its own interruptions
need a marker file and resume rules. A power cut during the rename
leaves the old folder (moved at the next boot), the new one (done), or,
between FatFs's two writes, both names pointing at the same folder.

**Decision: with both folders, use `/pxos/` and never touch the old
one.** The interrupted rename above is one way to get both, and then the
two are one folder: removing or merging through the old name would
remove from the new one. The other is an older build run after the move
(the other app slot), whose newer files a person can sort out on a
computer. Neither is safe to merge automatically. A failed look or
rename leaves the card unmounted (`folder_move_failed`) so that nothing
writes a fresh `/pxos/` beside the old folder; the next check tries
again.

**Old first lines are still read.** `ourFileLine` and the parsers take
`x4-pro-organizer ` as well as `pxos ` (`kOldLinePrefix`); settings and
categories texts take their old first lines. That covers `store.txt` in
internal flash (the store id, which would otherwise be replaced and make
the owner's card another device's), `store.txt` on the card, snapshot
manifests and app files (Restore), pruning, and `categories.txt`.
Nothing rewrites them except `categories.txt`, which the card copy
writes again when its text differs.

**Tests.** `test_old_folder` in `test_storage`: a new card, an old one
(everything under `/pxos/` byte for byte, nothing left), both folders, a
rename that fails (card unused, then moved by the next check), and the
cut between the writes (both, identical) and after. `test_backups` and
`test_categories` read old first lines. The simulator's `rename` case
boots on the card case's card and flash turned back into an old build's
and checks the move, the store id, the records and that the old
snapshots read (none is taken, nothing changed).

Not run: the device. Host tests, the simulator and the firmware build only.
That FatFs R0.15 writes the new entry before removing the old is from
FatFs's source as published, not checked against the binary in the
framework, which ships without `ff.c`.

## 2026-12-01: A first probe of sync with a desktop (branch `opus/memos-sync-probe`)

Goal: find out whether the agreed sync model holds up when run, between
the firmware's record store in the simulator and a separate desktop
written in Rust, over TCP on one computer. Protocol, formats and limits
are in [sync.md](sync.md).

**Decision: the card text on the wire.** A record travels as the same
plain text the device writes to its card, with its rev line naming the
revision a write expects to replace. One text form everywhere, parsed by
code the firmware already has (`parseCardRecord`), and the hash line lets
each side check what it received. The messages around records are short
lines of `key=value` words, cheap to read with a 200-byte buffer.

**Finding: compaction forgot deletions a desktop had not had.** It drops
a deletion once its card file is removed. Deletions after the lowest
desktop's mark are now held through compaction.

**Finding: the store's sequence number could go back.** Loading takes the
highest sequence number in the file; compaction can forget the deletion
that held it, and the next save then reuses a number a desktop has
acknowledged, and is never sent. A rewrite that drops it writes a seq mark
(a card-copy entry of revision 0), in the existing format.

**Finding: the desktop must save only after the device's results, and
settle by content.** A session cut after the device applied writes is
retried with those writes coming back as the device's changes; comparing
content first ("the same both sides is agreed") makes that converge. The
conflict copy's id had to be deterministic (from the store, the id and the
content): with a random one, a retried conflict left a duplicate memo,
which the cut-off session scripts caught.

**Finding: both sides need to know how far the desktop has got.** The
device keeps a mark per desktop (for which deletions to hold, and what to
send); the desktop keeps its own `since`. The device sends from the lower
of the two, so a desktop that lost its state, or a device that lost its
marks, gets a full listing, and a full listing tells the desktop what the
device no longer holds.

Not run: the device. Host tests, the simulator, the firmware build and the
Rust tests only.

## 2026-12-01: Sync over Wi-Fi by serial command (branch `opus/wifi-sync-by-serial-command`)

Goal: make the device's side of sync real over Wi-Fi, so the owner can
flash one build and learn whether the X4 Pro joins, how long it takes, and
whether a session with the desktop works over the air. None of it has run
on the device. Details in [sync.md](sync.md#over-wi-fi).

**Decision: on the main loop.** The radio and the session run where Import
and the bench do, and the screen waits. A task would need locks around the
collections, which only the main loop touches, and serial commands mean
nobody types meanwhile.

**Decision: the editor guard saves before and reloads after.** The memo
being typed is saved as Done saves it before the session, so the store's
revisions decide the rest; after, the editor starts from what the store
holds. A revision check in the editor would have meant a second conflict
path on the device.

**Measured, in the build:** Wi-Fi adds 585,523 B of flash (49.8% to
77.7% of the 2 MB slot) and 23,432 B of static RAM.

**Expected, not observed:** a join in one to a few seconds on a 2.4 GHz
network; the radio's heap use, a few tens of KB of internal RAM while on,
shown by the `ui: heap when=wifi_joined` line; a session of a few hundred
memos in well under a second once connected. These go in the hardware
journal only once the owner has seen them.

**Session scripts now cover compaction.** `held-through-compaction.txt`
deletes on the device, compacts, syncs, compacts again, and adds after.
With the hold taken out it fails at the first compaction; with the seq
mark taken out, the memo added after the second compaction never reaches
the desktop.

Not run: the device. The Wi-Fi code compiles in the firmware build and is
replaced by a model in the simulator.

## 2026-12-01: Fonts, a viewer of the pixel fonts (branch `opus/fonts-app`)

Goal: an app to judge the pixel fonts on the panel itself, character by
character, in sample text and by size, as the owner asked. Details in
[fonts-app.md](fonts-app.md).

**Decision: the digits are styles, not a family.** They are one set for
every family, so the style picker lists them after the four text styles,
and the family picker leaves them as they are. A fourth "Digits" family
would have needed a style list that changes with the family.

**Decision: push buttons for the views, pickers for the font.** The views
are one tap each, as Palm's Date Book's were; the font is two pickers under
the title row, the family's list each family in itself as Preferences'
System font picker. The style picker sits after the widest family's name,
so nothing moves when the family changes. The glyph view drills down from
the grid and has Done, as a memo has.

**Decision: metrics read off the glyphs.** The compiled `Font` holds the
line and the ascent, not the cap height or the x-height. The glyph view
reads those off H (0 for Digits Large) and x, and the host tests check
them against fonts.md's tables, rather than regenerate every font's data
for two bytes.

**Decision: a new launcher member is filed by its seed's name.** On a
device seeded before Fonts, the first load files it once in Utilities,
when there is a category of that name, else Unfiled, and saves the field.
Before, such an app was always Unfiled, which would have put Fonts there
on the owner's device.

**A seventh app moves the launcher's icons.** Memos, Prefs, Tasks and
Timer each move a cell on All, so the host tests' and the scenarios' taps
on them moved too.

Not run: the device.

## 2026-12-01: Sync version 2: a version check, and Memos' categories (branch `opus/sync-version-categories-and-pairs`)

The owner decided the Mac side is two Swift programs on the Rust library:
a menu bar program that syncs and a window program that edits. This is the
first of two pull requests readying the sync code for them: the version
check and categories. Pairs kept twice, a store two processes share, and
a C interface follow. Details in [sync.md](sync.md).

**Decision: one sync version, said first.** Each side's hello carries it;
a mismatch stops the session at step 1, before anything changes, and each
side logs which is newer. A version-1 desktop cannot say so (it closes on
a hello it does not know), which is the one blind case. The firmware's
build and the library's version ride along for display only.

**Decision: categories by name on the wire, numbers for the list.** A
memo travels in its card form (`category: Work`), which the device
already turns into and out of its stored number for the card, Import and
Restore; a write naming a category it does not hold makes it, as Import
does. The list travels with its numbers, so the desktop tells a rename
from a new name. Why not numbers everywhere: a desktop-added name would
need a number the device may already have given, and every memo filed
under it would need renumbering when that collides.

**Decision: content and category reconcile apart.** A memo's content
(fields but the category, and the body) and its category are each taken
from the side that changed them, so a category change on one side and an
edit on the other make one memo, not two. Without this, deleting a
category on the desktop (which moves its memos to Unfiled) while the
device edited one of them kept both versions.

**Decision: what a delete meets.** A name deleted on one side while the
other side files a memo under it comes back: the memo keeps its category,
as a memo edited on one side and deleted on the other comes back. Memos
the deleting side moved to Unfiled stay there. A rename on both sides
takes the device's name, and the desktop counts it.

**On-flash formats unchanged.** `memos.db`, `categories.db` and
`sync.txt` are as before; sync edits the names through `store::Categories`
as Memos > Category… does. The desktop's folder went to format 2, and a
format-1 folder is refused, not read.

Not run: the device.

## 2026-12-01: Pairs, one folder for two processes, and a C interface (branch `opus/desktop-pairs-shared-store-and-swift-surface`)

The second half of readying the sync code for the two Mac programs (the
first was sync version 2). Details in [sync.md](sync.md).

**Pairs.** A memo kept twice is remembered on the desktop as a pair,
device's memo and desktop's, in `pairs.txt`. Keep one deletes the other
(the next sync deletes it on the device); keep both forgets the pair; a
pair ends by itself when either memo goes or the two become the same.
The reconciler reports pairs it made, and a retried session reports the
copy it finds, so a pair is never lost to a cut.

**Decision: a lock and a reload, not a database.** Two processes share
plain files with an advisory lock (`File::lock`, in Rust's standard
library, on every platform). Every change reloads the folder under the
lock, so an edit is made to what is on disk; a session holds the lock
throughout, so an edit waits for it or, through `update_within`, gives
up and tries again. A generation number in a file is how the other
process learns of a change. The test with three processes adding at once
loses edits without the lock.

**Decision: a C interface by hand, not a generated binding.** About thirty
functions of strings and numbers, lists as JSON. No dependency or
build-time tool; any language with a C foreign function interface can
call it. UniFFI would write the Swift for us, at the cost of its runtime
and build step; worth it only if the surface grows. Checked from C (a
whole session through the listener) and from Swift (an XCFramework as a
binary target, the route the Mac programs will take).

Not run: the device, and the Mac programs, which do not exist yet.

## 2026-12-01: PxOS Desktop, the first Mac program (branch `opus/mac-programs-pxos-sync-and-pxos-desktop`)

The owner decided the Mac side is two programs on the Rust library: PxOS Sync in the menu
bar, PxOS Desktop a window. This first pull request is the Swift package, its core, PxOS
Desktop and the Versions window; PxOS Sync is the next. Details in
[mac-programs.md](mac-programs.md).

**Decision: view models in Swift over the C interface, logic in Rust.** `PxOSCore` holds
what the window needs (the list as it shows, the open memo's typing, the device's words
for categories) and calls the library for every change. The device's category rules that
the library did not have yet (Rename onto a name that exists merges) went into the
library, `merge_category`, so a Linux or Windows front end gets them too.

**Decision: the window polls the folder's generation, twice a second.** One small file
read; a reload only when it moved, assigning only what changed, so rows do not move and
the open memo's typing is never replaced. A file-system watch would be quicker to notice,
and Mac-only.

**Decision: a memo kept twice is one row.** The library's pair: the row is the device's
memo, the desktop's copy is hidden from the list and shown on the pair's "From this Mac"
tab.

Not run: the program itself (the owner works on this Mac). Windowless renders, the Swift
tests and an end-to-end check with the simulator only.

## 2026-12-01: PxOS Sync, the menu bar program (branch `opus/pxos-sync-menu-bar-program`)

The second Mac program, which listens for the device and syncs. Details in
[mac-programs.md](mac-programs.md#pxos-sync).

**Decision: one device until forgotten, and a switch.** Sessions are not authenticated and
PxOS Sync listens all the time. The library records the first device store it meets and
turns any other away at its hello, before anything changes; Forget This Device… lets the
next one in. It is no defence against someone who copies the accepted store id off the
network, and the docs say so.

**Decision: the empty new memo is held back in the library.** New Memo makes the memo in
the store at once; a memo made on the desktop and still empty is now never written to the
device. One rule in Rust, for every front end, rather than a deferred create in each.

**Expected, not seen:** the firewall's question when the firewall is on, and possibly
macOS's local network prompt; the program carries a local network usage string in case.
Nothing was launched.

## 2026-12-01: Round 2's draft fonts and a test card in Fonts (branch `opus/round-2-draft-fonts`)

The five round 2 drafts (Classic v2, Thin v2, Mini v2, Block, Nouveau), Standard only and
the basic set, are in `fonts/drafts/` and in the Fonts app's family picker, marked as
drafts, never the System font. Options > Test Card sets round 2's open questions side by
side. Details in [fonts-app.md](fonts-app.md#round-2s-drafts) and
[fonts.md](fonts.md#kerning).

**Decision: each draft carries its own fallback box,** drawn in its pen from its H (stems,
bar, side bearings around 6 px of paper), rather than the compiler supplying one: the box
is a glyph like any other and should look like the family.

**Decision: kerning in the font, applied everywhere text is measured.** `kern` lines in a
grid, a sorted table in the compiled font, a binary search per pair. `Surface::text`,
`textWidth` and the memo editor's wrapping and cursor all apply it, so they agree. A font
without pairs pays one test a character. Measured on the host: drawing a kerned line
about 11% slower, measuring it about 2.6 times; see fonts.md. Kept on.

**Decision: `spacing: both`.** Block and Nouveau space each glyph on both sides, and
Nouveau's `T`, `L` and `/` fill their advance; the compiler's rule that the last column is
blank now holds unless a font says so.

**Decision: the test card is a view from the Options menu,** not a fourth push button: a
fourth does not fit upright. Its glyphs are a small font of their own at private-use code
points (`fonts/drafts/test-card.txt`); the lines and gaps are drawn.

Not run: the device. Host tests, the simulator and the firmware build only.

## 2026-12-01: Preferences > Wi-Fi (branch `opus/wifi-preferences-and-sync-app`)

Goal: join a network on the device, with no serial command, as the first of
three steps to sync by hand (then a Sync app, then finding the Mac by
itself). Details in [wifi.md](wifi.md).

**Decision: a worker, not the main loop, and no busy alert.** A scan takes
seconds and a join up to twenty. The card's copy already runs on a worker
with the panel showing its state; Wi-Fi does the same, with the state in
two status lines kept the same height whatever they say, so the list
below never moves. Storage's busy alert blocks the panel because a copy
must not be interrupted; a scan can be, so nothing blocks.

**Decision: the password shown as typed.** On a touch keyboard with no
key feedback, dots would turn every typo into a twenty-second failed join.
It is never logged (keys log `*`), wiped when the dialog closes, and kept
only in NVS, which is not in any snapshot or card copy.

**Decision: remembered only once joined.** A wrong password leaves the
network that worked before in place, as Palm's panel kept its last good
setting.

## 2026-12-01: The Sync app, and finding the Mac (branch `opus/sync-app`)

Goal: sync by hand with no cable and no typed address. Details in
[sync-app.md](sync-app.md).

**Decision: one change for the app and the lookup.** Without the lookup
the app could only say "No Mac found", and a screen to type an address
would have been deleted by the next change. So the device's DNS-SD
lookup, PxOS Sync's Bonjour advertisement, and the choice among several
Macs came with the app, and the Mac panel's "type this command" went.

**Decision: the session on the main loop, with a wait hook.** A worker
task would have let the main loop draw freely, but the session writes the
memos while the card copy, idle compaction and sleep also touch the store
from the main loop. Keeping the session where the serial command already
ran it keeps one writer. The radio's waits (the join, the lookup's poll,
each read and write on the link) call a hook every few ms; it reads the
touch panel, so Stop is seen at once and every other tap is logged as
ignored. Palm's HotSync was modal the same way, with one Cancel.

**Decision: the lookup's result is not kept, the Mac's name is.** An
address changes with the network; the name does not. Each sync finds the
address again (3 s), which also makes a moved Mac work without a step.

**Decision: Wi-Fi Off means off.** The Sync app does not turn the radio on
when Preferences > Wi-Fi is Off; it says so and offers the way there. A
missing network is checked first, since it is the more useful sentence.

**Finding: the simulator ran script steps only between loop() calls.** A
session runs inside one loop(), so its Stop tap and its step screenshots
could not happen. `InputManager::update()` now runs due steps too, which
is a no-op at the top of loop() and lets the session's own input reads
drive the script.

## 2026-12-01: PxOS Desktop ended in layout (branch `opus/pxos-desktop-window-survives-layout`)

**Finding.** PxOS Desktop's first two runs on screen ended in an Objective-C exception
from a constraints pass: SwiftUI's window controller was adding its toolbar back
(`setToolbar:` growing the window) from inside `NSHostingView.updateConstraints()`. The
title bar code (an `NSViewRepresentable`) removed the window's toolbar from
`viewDidMoveToWindow` and `updateNSView`, both inside SwiftUI's update and layout, and
NavigationSplitView gives SwiftUI a toolbar to keep. Hosted as a scene hosts it, in a
window never shown, the fight shows as three toolbar sets in one layout pass (SwiftUI's,
the removal, SwiftUI's again); hidden, it does not throw, since no visible frame grows.

**Decision: SwiftUI owns the window's chrome.** The name is a principal toolbar item,
centered, with no glass behind it, and the system title is removed with
`.toolbar(removing: .title)`; the scenes use the unified style. The expanded style was
tried first: on this macOS it draws the title at the left. Nothing in the programs
changes an `NSWindow` from SwiftUI's update or layout now.

**Check.** `WindowLayoutTests` hosts PxOS Desktop's root and the Versions window that way
and drives a sync's reload, a selection, an edit, a pair, a resize and the appearance; it
fails when the toolbar is set more than once or removed, as the old code did. What it
cannot show is the exception itself, which needs a window on screen.

## 2026-12-01: A font collection: a default font and each app's own (branch `opus/font-collection`)

Goal: leave Palm's four text styles as reading choices for a plain
collection of fonts, by the owner's decision. Details are in
[fonts.md](fonts.md#each-apps-font) and
[launcher.md](launcher.md#display-options).

**Decision: a font is a choice, a style is not.** Classic, Thin and
Compact are the collection, each a reading font with a bold the interface
uses. Bold, Large and Large Bold are no longer offered for reading; the
interface keeps Large Bold where it used it (Calc's keys, an alert's
question mark). Size is a choice of font: Compact is the small one.

**Decision: Default is the first choice of every app's Font.** It follows
Preferences > Text > Default font (the "system font" renamed), and
choosing it sets an app back, so there is no separate reset and no
option that needs explaining. Memos, Tasks and the launcher's labels have a Font.

**Decision: the launcher's options moved to Display Options.** Palm's
launcher had Options > Display Options; the labels' Font and Spacing are
there now, in the dialog every app's preferences use. Preferences > Text
keeps only the default font, and its launcher preview went with Spacing.

**Decision: one layout for every font.** Memos and Tasks keep Standard's
lines and rows in every font; Large's taller layout went with Large.
Tighter rows for Compact are later work.

**Reading, not confirmed with the owner:** an app's font changes that
app's text (memo text, list titles, task descriptions and dates, their
numbers and priorities in the font's bold), not its chrome (title bar,
menus, dialogs, buttons, device bar, Tasks' headings).

**Old settings.** Memos' and Tasks' records are version 3; a version 1
(Inter's sizes) or 2 (Palm's styles) record loads Font as Default and
keeps the rest, and so does a settings.txt naming any old size or style.
`system-font:` in settings.txt loads as the default font. The settings
record's label spacing byte is read once: Wide moves into the launcher's
Display Options and the byte is written Normal after; a snapshot's
`label-spacing: Wide` does the same on Restore. The host tests cover each
(`test_app_prefs`, `test_settings_text`, `test_launcher_display_options`).

## 2026-12-02: Compact v2 finished, and the launcher's labels in it

The owner split the v2 fonts into finishing them and, later, redoing how
the OS does fonts; this is the first font finished, and the launcher's
labels its first use ("a sort of small first deployment").

**What was drawn.** The draft's 84 glyphs were kept as drawn. The 131 the
collection holds beyond them were added in its kit: the rest of ASCII's
marks, Latin-1's symbols, the 53 accented letters, the dashes, quotes,
bullet, ellipsis, euro, trade mark, arrows and triangles. Bold was drawn
for all 215. `tools/fonts/compact_v2.py` holds the new drawings, the
accent kit and the bold rule, and adds only glyphs a grid lacks.

**Decision: accents are a kit part.** Two rows tall with two of paper
under them, over capitals in the line's top rows and over small letters
where i's dot is, centered on the letter's ink. The tilde needs 9 px for a
wave of 2 px strokes in two rows, so ñ, ã and õ are 1 px wider than their
bases. Å's ring rests on the A, its lower half the A's own top: four rows
over the capitals hold no 6-row ring with a gap. The cedilla is j's tail.

**Decision: Bold's stems are 3 px, not round 1's 4.** The regular widened
1 px to the right keeps the 1:2 and 1:1 slopes even and every corner's
single step; 4 px would close the draft's 4 px counters to 2 and its 2 px
openings entirely. It is Thin's ratio (2 to 3). Where even 1 px closes a
2 px opening, the stroke widens away from it, or the glyph is drawn by
hand. Bold's accents are the same shapes a pixel heavier. Open for the
owner: whether 3 px reads bold enough for titles on the glass.

**Decision: the launcher's Font starts as Compact.** Its initial value is
Compact; Default and the other fonts stay in Display Options. A record
saved before keeps its saved Font (Default for any device that saved
Display Options with the Font untouched), since the record cannot tell an
untouched Default from a chosen one.

**Layout.** Compact's line is 22 px, its ascent 18: text placed by its
top sits about 5 px higher in its row than round 1's Compact did. The
host tests run every screen with Compact as the default font and pass;
about twenty of those renders (launcher, Memos, a memo, Tasks and its
dialogs, Preferences, Fonts, menus, an alert, the keyboard, Calc, Clock,
Sync) were looked at, and nothing clips or overlaps, so nothing was
changed. Rows are not tightened.

**Departures from the principles:** ø and Ø's slash leaves 1 px gaps
beside it for two rows at a time (their counters are 4 and 6 px); ð is a
d with a bar; the fractions are 20 px wide, figures side by side; ™'s M
keeps a 2 px middle stem in Bold. The owner's round 1 Figma notes name no
glyph; none was applied to the draft's own glyphs.

## 2026-12-03: Classic v2 becomes Classic

Classic v2's draft held the basic set, 84 glyphs, on round 1's metrics
(a 33 px line, capitals 21, x-height 15). It now holds the collection's
215 characters in Standard and in a Bold, and they replace round 1's
Classic Standard and Bold; Large and Large Bold stay round 1's.
`tools/fonts/classic_v2.py` holds the new drawings, the accent kit and
the bold rules, and adds only glyphs a grid lacks, as Compact's does.

**Decision: accents are 4 rows over 2 of paper**, the height of i's dot
and its gap, so over a capital they fill the six rows above it and over
a small letter they sit where the dot is. Acute and grave take the kit's
45° stroke (4 px rows); the dieresis is two of i's dots 3 px apart; Å's
ring rests on the A, as Compact's does.

**Decision: Bold's stems are 5 px, round 1's weight**, the regular
widened 2 px to the right, so its counters are 2 px narrower than the
regular's and a line of Bold is a little narrower than round 1's Bold.
A 1 px opening that leaves (a bowl's inner corner, a wedge's tip) is
filled. Where plain widening closes what must stay open, the glyph is
built another way, each a rule over several glyphs: separate marks widen
away from each other; N, K and k thicken their stems in place, keeping
the diagonal's wedge; M, W and w are made bold by halves and mirrored;
small marks with 3 px counters widen 1 px. A few are drawn for Bold
(©, ®, %, &, *, ¶, ß, ™, the ellipsis, ø). Open for the owner: whether
5 px with 5 px counters reads well in titles, against a 4 px stem.

**Layout.** Standard's counters are 1 px wider, so its text is about 7%
wider. Every host test passes with Classic as the default font after
three changes: two of Sync's sentences ("Turn on PxOS Sync on a Mac
there.", "Forget it in PxOS Sync first.") lost their last word to stay
three lines at 348 px turned; Sync's Mac value may run 8 px further, so
"Not found yet" is not cut in the turned layout; and the Fonts app's
grid of Classic is three pages, nine across, its widest glyphs being
32 px. About thirty renders, upright and turned, were set beside main's
and looked at; Edit Categories' "Rename" now nearly fills its 120 px
button, and a turned Sync session cuts "Joined Placeholder Net" with an
ellipsis, as it does any long network name.

**The diagonal audit** (round 2's measure of uneven steps): Standard 38
glyphs measured, 4 flagged; Bold 37 measured, 3 flagged. Each flag is
`1`'s flag (the draft's own), the filled triangles ▶ and ◀ (whose fill
the thickness measure reads as uneven), or ç (the c's curve read on into
the cedilla). Round 1's Standard had 35 of 47 flagged.

**Departures:** Ø's and ø's slash leaves 1 px wedge tips for two rows
where it meets the ring; Bold's ø is 2 px wider than o to hold its
slash; the fractions are 29 px wide (32 in Bold), figures side by side;
Bold's @ keeps a 3 px ring. The owner's round 1 Figma notes name no
glyph; "a regular rise/run" holds for every new diagonal (all on the
kit's two slopes), and no other note was matched to a glyph.

## 2026-12-03: Thin v2 becomes Thin

Thin v2's draft held the basic set, 84 glyphs, on Classic's metrics with
2 px stems. It now holds the collection's 215 characters in Standard and
in a Bold, and they replace round 1's Thin Standard and Bold; Large and
Large Bold stay round 1's. `tools/fonts/thin_v2.py` draws what the draft
lacked, built on `classic_v2.py`'s helpers, since the two fonts share
their metrics.

**Decision: Classic v2's accents, a pixel thinner.** The same shapes in
the same places, ending where i's dot ends, so a word with accents reads
alike in both fonts. The dieresis is two of Thin's 2 x 2 dots, so it is
2 rows tall where Classic's is 4.

**Decision: Bold stays 3 px**, round 1's weight and the 2-to-3 ratio
Compact uses: the regular widened 1 px to the right, with Classic v2's
rules where that would close an opening. M, W and w mirror about a line
between two columns in Thin, so their halves are mirrored whole.

**Layout.** The draft kept round 1's counters, so text sets as wide as
before. Every host test passes with Thin as the default font; about 18
Thin renders, upright and turned, were set beside main's and nothing
moved or clipped. Thin's grid in the Fonts app is two pages now, ten
across, its widest glyph being 28 px.

**The diagonal audit:** Standard 38 glyphs measured, 5 flagged (Y, Ý
and ¥ at the arms' junction, the draft's own flag; ▶ and ◀, the
triangles' fill); Bold 37 measured, 7 flagged (those, Q's tail, and W,
where the mirrored halves meet). Round 1's Thin Standard had 32 of 47.

## 2026-12-03: Block's figures have their own widths

Block's figures were one width, the widest's, as the other fonts' are,
so 1 and 7 sat in wide boxes (17 px in Standard, 21 in Bold). The owner:
Block is "block-y, not monospaced". Each figure now takes its shape's
width and the letters' side bearings: 1 is 9 px (Bold 11), 7 is 15 (17),
the rest unchanged. The shapes did not change, so the diagonal audit's
result for the figures is as before (Bold's 2 scores 2, as it did).

**Decision: figure cells where a number changes in place.** A clock in
proportional figures would shift sideways every minute (design axiom 3,
minimize jumpiness). `Surface::textFigures` sets each figure in a cell as
wide as the font's widest, centered, and is used where a number changes
while on screen with something beside it: the bar's clock (centered in
its slot) and the launcher's title tab when it shows the time (its width
moves the battery and the build id). In a font of one-width figures the
cell is the figure, so Classic, Thin and Compact draw byte for byte as
before: every render of the host tests in those fonts is unchanged but
the ones that show Block's text. Looked at and left as plain text: Calc's
display (the display digits), Timer and Clock (the display digits; their
captions change only when the timer starts), task dates, memo numbers,
Sync's values (left-aligned, changed when a sync ends), Preferences'
battery value (left-aligned, nothing after it).

## 2026-12-03: Narrower accents over i

ì, í, î and ï (and Ì, Í, Î, Ï where the accent was wider than the I) were
as wide as their accent, so "naïve" had a loose i, most of all in Block.
The owner chose to reduce the accent over kerning, which would need a
pair for every neighbour of every accented i.

**Decision: a narrow accent for i and I, as a rule in each font tool.**
Acute and grave become one 1:2 step of the stem's pen (Compact's one 1:1
step), the circumflex an arch of 2 px rows, the dieresis two small dots
2 px apart, each ending where the kit's accents end. ì and í now take at
most 1 px more than i, î and ï at most 5 (they were up to 11 px wider, in
Block's Bold). Compact keeps its circumflex and dieresis, already as
narrow as they read, and its serifed I is as wide as its accents. Other
letters keep the kit's accents. The host tests check those widths and
write a sample line in every font (`ui-mono-accents-over-i.png`).

## 2026-12-04: The serial log never waits on the USB port

The owner found touch much slower on the USB cable than on battery. The
suspect: the log. Reading the Arduino core's USB Serial/JTAG driver
(`HWCDC.cpp`, core 3.3.11; [serial-log.md](serial-log.md) cites the lines)
supports it in part. On the cable the port counts as plugged in whether or
not a program has it open (SOF packets). Once the driver has seen the host
read, a write into its full 256-byte buffer retries up to 20 times with a
100 ms timeout each, so each log line on the UI loop can wait about 2 s
while the host is not reading. Whether the computer stops reading when no
program has the port open is not in the code; the device answers that.

**Decision: drop, never wait, and count.** The core's transmit timeout is
set to 0, so a write that finds no room returns at once. Every line goes
through `serial_log::print()`, which counts what the port did not take and
sends `ui: log dropped bytes=N lines=N` before the next line that gets
through. `flushLog()`, before sleep and now before a restart, is the one
deliberate wait: it raises the timeout to 100 ms for its flush, since the
core's flush at 0 throws the pending text away.

**Measured by the device, not here.** Every log write is timed (total,
longest, writes of 10 ms or more) and the `log` serial command prints the
counts, which build up while no program reads. `log blocking` brings back
the core's own behaviour on the same build, so before and after are
measured on one flash. Not measured yet: whether the log was what
slowed touch.

## 2026-12-04: Layout follows the font's line

Every screen was sized for Classic's 33 px line, so Compact's 22 px line
left most of its room unused. The owner asked for the top bar, the rows
and prose of Memos, Tasks, Preferences and the launcher to follow a line
height set per font ([layout.md](layout.md)).

**Decision: Classic's sizes, scaled by the line, under a 44 px touch
floor.** Each font gives a line for layout (its own line height), and
`LineLayout` scales Classic's numbers by it, so Classic, Thin and Block
lay out as before and a new font needs no table of its own. Anything
tapped keeps 44 px. A screen follows the font it draws in: an app's own
Font, the default font for Preferences, the launcher's Font for the
launcher, and its title row draws in that font's bold so the text fits
the row. Dialogs, popups, the lower-left buttons and the device bar are
unchanged, and so are Calc, Clock, Timer, Fonts, Sync and the Wi-Fi panel.

**Checked:** the host tests in all four fonts, with the tests that tap
by place taking their places from the tests' font, and the simulator's
cases. Rendered against main, every screen of the Classic, Thin and
Block runs is byte for byte the same except those that show the launcher
(its Font starts as Compact), and in the Classic run those that set
Memos' or Tasks' Font to another font (their title rows and Tasks'
headings drawn in that font's bold).

## 2026-12-04: The serial log's counters outlive a reset

On the device, opening the port from the Mac reset the chip, so `log`
always answered with a fresh boot's counters and the nonblocking default,
and the check could not be read. The reset is the USB Serial/JTAG
controller's own, worked by DTR and RTS (esptool resets this port at RTS
set with DTR clear), not the firmware's.

**Decision: keep the counters in RTC memory no boot sets.** The counters,
the mode and unreported drops are kept in a record in `RTC_NOINIT_ATTR`
memory with a check value and the build id's hash, taken up at every boot
but a power-on, and printed at boot as `ui: log at_boot ... boot=N
since=M`. Disabling the reset (`USB_RESET_DISABLE`) was left out: esptool
flashes over the same reset. Opening with DTR kept set and only RTS
cleared is believed to avoid it ([serial-log.md](serial-log.md)); not
tried on the device.

## 2026-12-04: Layout round 2: an app's font throughout, dialogs, buttons

The owner answered round 1's questions: an app "should by default use
it's font preference throughout", with "one of the options 'system'";
"the launcher icons should use compact for now without customization, but
the rest of the launcher should use the selected font"; "dialog should
respect line height as well"; and the buttons get "2px border, a 4px
chamfer at the corner, and scale the padding/gap to fit well with the
font size (limited to your touch target min". Preferences waits for a
pass of its own.

**Decision: a screen's font is in use while it draws and while it takes
a tap.** `App::UseFont` makes `fonts::kStandard` and `kBold` the screen's
font (`screenFont()`) for its drawing, its overlays and its taps and
keys, and puts the default font back for the keyboard and the device bar.
Every chrome part that draws in the styles in use follows without being
told, and what a tap measures is what was drawn. A dialog belongs to the
screen it opens over.

**Decision: a dialog is Classic's scaled, all of it,** its width too, with
its buttons and tapped parts as the rules make them and its anchor kept.
Scaling only the heights left Compact dialogs a third empty across. The
alert marks stay one size: they are drawn strokes, the same in every
font. Set Time and Set Date keep Classic's sizes, as their display digits
and spinners do not scale.

**Decision: a button keeps Classic's width, scaled,** widened only where
its label would leave less than 4 px either side. A rule of label plus
16 px either side moved Classic's Edit Categories buttons past the
dialog's edge (Rename and Delete… leave under 8 px in Classic). The
chamfer's stroke is drawn row by row, two pixels a row along the cut, so
it reads as the sides do at 1x.

**Decision: the launcher's retired Font keeps its place in the record**
(`AppPref::retired`), so Spacing, after it, keeps its own, and a stored
Font is ignored rather than moved.

**Checked:** the host tests in all four fonts, with the tests that tap a
button, a dialog's row, a popup's item or a menu's item asking the App
where it is; the simulator's cases. Rendered against main with the old
round buttons put back for the check, the Classic, Thin and Block runs
change only where the launcher shows (its title row is now the default
font's, 56 px in Classic, not Compact's 48), where Memos' or Tasks' Font
is another font (their buttons, menus and dialogs now in it), and where
the System label or the launcher's one-row Display Options shows.

## 2026-12-04: A black border around the interface

Preferences > Display > Black border draws an 8 px black frame around the
whole screen and lays the interface out inside it ([display.md](display.md),
[layout.md](layout.md#the-black-border)). The owner asked for the toggle
after noticing that a popup 8 px from the top looked flush with the bezel.

**Decision: inset through the app area.** Every screen already lays out in
`App::area()` and is drawn and tapped through `App::areaRect()`, and copes
with 480 x 720, 720 x 480 and 468 x 480. Making the area 8 px smaller on
each side away from the bar gave an inset with drawing and taps matched,
without making `kScreenW`, `kBarY` or the other constants variable. What
had to change was the few places that assumed the area's corner was the
screen's: upright dialogs at fixed places, the 712 px dialog foot, the
480 px keyboard and the 480 px strip.

**Decision: the device bar keeps its place, and the frame is drawn over its
outer pixels.** The slots sit over touch zones; shrinking the bar would
move what stays the same (design axiom 3). The bar is black, so it looks
the same.

**Decision: upright dialogs keep their place on the screen.** They were
drawn 8 px from the screen's edges, the frame's width, so their sides now
meet the frame. Narrowing them to keep a gap would have meant moving every
dialog's right-hand parts.

**Found, not changed:** in Block, the widest font, Tasks Preferences'
longer labels ("Completed:", "Categories:") and the Fonts app's style
picker and Sizes view reach past their dialog or the screen's edge with or
without the frame; with it, their first or last pixels go under it.

**Checked:** the host tests in all four fonts (the setting's record and
text, the panel, and the frame on the launcher, Memos' top-right picker,
Task Details, the keyboard, the launcher turned both ways and the sleep
screen); `render_diff.sh main`, where with the frame off only Preferences'
index changes; the simulator's cases. Not on the device.
## 2026-12-04: a barebones EPUB reader

The owner asked for "a barebones epub reader ... we just need to lay out
the fonts we have. we use bold for headings", with real typography left to
a later reader. Reading a book (`src/book/`) and setting its pages
(`src/ui/reader_layout.cpp`) are kept apart for that later reader.

**Decision: inflate, ZIP and XML are written here,** not vendored.
CrossPoint Reader (MIT) uses miniz's tinfl and expat; its note that the
ESP32's mask ROM exports `tinfl_*` at fixed addresses, which capture a
vendored miniz's symbols unless renamed, is a fact about this chip worth
keeping. Our own inflate decodes into a buffer of the ZIP directory's size
(the window), so it needs no 32 KB ring and no ROM symbol; it is about 250
lines and checked against zlib's output and against damage.

**Decision: a place is (spine item, byte offset in the chapter's text),**
packed in one number (10 bits and 22), never a page number, so a change of
font or a turn opens the page that holds it. The layout is deterministic for
a chapter, area and font.

**Decision: places live in the Reader's app state** (`as-reader`, seven
books, 70 bytes), the repo's model for where an app was left, written on
leaving and never on a page turn. Its 15 numbers needed `kMaxAppPrefs`
raised from 8 to 16; the stored format already allowed it.

**Decision: paragraphs are half a line apart, with no indent,** and lines
the font's own line apart; a heading has a line above it and stays with the
line after it. Every heading is the same Bold.

**Decision: page turns are fast refreshes,** as every other change; no
periodic full refresh was added. To judge on the device.

**Checked:** the host tests (`test_book`, `test_reader_layout`, the Reader's
part of `test_ui` in all four fonts) and the simulator's `ui-reader` and
`ui-reader-restart`. Not on the device.

## 2026-12-05: The black border's width at each edge

After using the 8 px border on the device the owner found the top right
at 8 px and the sides wanting about 4: the bezel covers a different amount
at each edge. Preferences > Display now has a width for each of the four
edges, Off, 4, 8 or 12 px ([display.md](display.md),
[layout.md](layout.md#the-black-border)).

**Decision: the edges are the device's, not the screen's as held.** The
bezel is physical, so turned each edge keeps its width and the inset
follows it (`chrome::heldBorder()`). The rows are named as the device is
held upright.

**Decision: settings format 10 stores each edge's width in pixels,** four
bytes in place of format 9's switch. A format 9 record with the switch on
loads as 8 px on every edge, so a device shows what it showed; off loads
off. `black-border: On` in an older snapshot restores the same way.

**Decision: the keyboard and the strip keep their place on the screen,**
rather than being centered in the area, which with uneven sides would
move them (design axiom 3). Upright dialogs stay centered across the area,
which with uneven sides keeps the gap to the border even and, with the
sides adding to 16 px or less, keeps them whole.

**Decision: "Black border:" on its own line, the rows Top, Bottom, Left
and Right.** "Bottom border:" in Block's Bold, 258 px, would not end at any
panel's label column.

**Found, not changed:** at 12 px on both sides, upright dialogs (464 px)
lose their outer 4 px to the border, Timer and, in Compact, a Preferences
panel's Done button a 1 px column; at 12 px on both of the turned area's
long sides, an app's Preferences dialog loses its foot's last 2 px; turned
at 12 px on the bar's edge, the open keyboard icon's tip loses 3 px.

**Checked:** the host tests in all four fonts, the simulator's cases, the
firmware build, and renders against main (with every edge Off and with
8 px on every edge, only the Display panel changes). Not on the device.

## 2026-12-05: Datebook's event record

Datebook's screens are being designed; the event as a record went first
([datebook.md](datebook.md)): the collection `events`, its card file,
snapshots, Import and Restore, and which events touch a day. No screen
and no launcher entry.

**Decision: `start:` and `end:` only, each a day or a day and a time.**
All day is the start's form, not a field of its own, so a file cannot say
two things at once. An all-day end is its last day, inclusive, as a person
reads "the 28th to the 30th". Times are `YYYY-MM-DD HH:MM` with a space;
`T` reads too.

**Decision: times are the wall clock, with no zone,** as the clock chip
and the store's `created:` lines are.

**Decision: a start that does not read keeps the event, undated, with its
lines as typed,** rather than dropping the line (Tasks' way with a bad
due date) or skipping the file (which would need a hook in Import). An
end that does not read is the start's.

**Decision: a file with no header may begin with field lines,** a start
among them, then a blank line; otherwise an event could not be typed on a
computer, since Import reads a header-less file as all body.

**Decision: the App does not hold the events yet;** `main.cpp` loads the
collection and hands it to the card copy, the backups and compaction.

**Checked:** `test_datebook`, the other host tests, the simulator's cases
(two counts moved: a sixth file in each snapshot, `flushed=3` on Eject),
and the firmware build. Not on the device.

## 2026-12-05: Pairing and sealed sessions for sync (sync version 3)

Goal: a device syncs only with a Mac it paired with by a code, and every
session is authenticated and encrypted. Design in
[sync.md](sync.md#pairing-and-sealed-sessions); the owner agreed
code-on-device pairing for v1.

**Finding: the one PAKE both sides can run from a reviewed library is EC
J-PAKE.** ESP-IDF 5.5's prebuilt mbedTLS (3.6.6) has EC J-PAKE, X25519,
HKDF and AES-GCM, no ChaCha20-Poly1305, no SPAKE2 or CPace. RustCrypto's
SPAKE2 is on Ed25519 (an older draft) and the CPace crates on
Ristretto255, neither of which mbedTLS offers the group operations for; no
widely used Rust crate does EC J-PAKE.

**Decision: mbedTLS's own J-PAKE on the Mac too,** from the vendored source
(`third_party/mbedtls`, the device's version) compiled into the Rust
library, rather than SPAKE2 written by hand on both sides from group
operations. The host tests and the simulator needed mbedTLS on the Mac
anyway. HKDF and HMAC on the Mac are RustCrypto's, independent of it.

**Decision: Noise NNpsk0 for sessions,** the pairing key as the PSK: mutual
authentication, forward secrecy and replay protection from one small,
specified handshake; snow on the Mac, written to the spec on the device
over mbedTLS's primitives, pinned byte for byte to snow's output by a
shared format file and run live against it by the shared suite. It matched
snow's bytes on the first run.

**Decision: encrypt in v1.** Estimated cost on the device: two X25519
multiplications a session and AES-GCM with AES in hardware; +22.8 KB of
firmware. Not measured on the device yet.

**Decision: keys in NVS on the device (not encrypted in this build) and in
the data folder (0600) on the Mac,** the Keychain later, once the Mac
programs are Developer ID signed.

Found on the way: the Sync app scenarios' taps on Preferences' index and on
the turned launcher had gone stale when Display and the Reader moved those
places; `run_sync_app.py` is run by `sync_test.sh`, not `sim_test.sh`.

## 2026-12-05: Zero-length GCM on the device

On the device (b129) pairing worked and every session after it failed:
`esp-aes-gcm: No input supplied`, then `ui: sync secure ok=0
reason=handshake`. **Cause, from ESP-IDF 5.5.5's source**
(`components/mbedtls/port/aes/esp_aes_gcm.c`, the version the prebuilt
libs are; their `esp_config.h` defines `MBEDTLS_GCM_ALT`):
`esp_aes_gcm_crypt_and_tag()` sends every zero-length message to
`esp_aes_gcm_update()`, which returns `MBEDTLS_ERR_GCM_BAD_INPUT` for a
null input or output, whatever the length. Noise's first message seals an
empty payload, and `sync_secure.cpp` passed null for it (and a null output
when opening the Mac's empty payload, and for an empty session frame).
mbedTLS's portable GCM, which every build on a computer used, takes a null
with length 0, so no test saw it.

**Fix:** the GCM calls never pass a null. **Decision: the builds on a
computer refuse a null at the same call,** so the host tests, the
simulator and the shared suite run under the device port's rule; with the
fix taken out, `test_sync_secure` fails 18 checks. The device's own
crypto failures now have their own reason (`crypto`), log line and
ending, apart from the Mac's answer not authenticating (`handshake`).


## 2026-12-05: Developer mode over the cable

The owner: "what if we had a 'dev mode' we could enable on the device and
you could control it remotely ?" Trying a change on the device needed his
hands for every tap while the log was recorded, and the timing kept
missing. Built in the host tests and the simulator; not yet on the device
([developer-mode.md](developer-mode.md)).

**Decision: a Preferences switch gates serial `dev ...` commands,** over
the cable only for now. Anyone with the cable can flash the device, so the
switch guards against accidents, not people. Wi-Fi through the sync pairing
is left for later; the commands are text lines with a line's answer, so a
sealed session could carry them.

**Decision: coordinates as held, the screenshot's frame,** not the touch
controller's portrait frame, so a point read off a screenshot is the point
to tap however the device is held. The answer prints both.

**Decision: the screenshot is the tone buffer, packed as a grayscale PNG
packs it, in base64 log lines with a CRC-32,** sent with the port's flow
control on and given up at the first dropped line. Through the log, so other
tasks' lines can come between its lines without breaking it; no compression,
since 48 KB (96 KB gray) is small for the cable. In the simulator each one
read back by `device.py` is the simulator's own `SHOT` pixel for pixel,
upright and turned, mono and gray. Gray first came out 179 pixels off: the
packing took a tone's top two bits, the panel's planes `quantize4()`'s
thresholds, which differ for antialiased tones; it now uses the thresholds.

**Decision: developer mode is not in settings.txt,** so a restore neither
turns it on nor off.

**Decision (coordinator's review): on the cable, developer mode holds
auto-sleep off entirely;** on battery its commands only count as activity.
"On the cable" is a computer the USB port sees (`HWCDC::isPlugged()`), not
a charger, which already holds auto-sleep off while it charges.

## 2026-12-05: Datebook, the app

Built from the owner-approved Figma page "Datebook" (the four proposed
options A), on the event record already merged. Simulator and host tests
only; not run on the device.

**Decision: the title tab opens the menus in Datebook too,** not Go to
Date as the design drew it: every PxOS screen opens its menus from the
tab, and an exception here would need explaining (design axiom 1). Go to
Date… is in Options beside Go to Today.

**Decision: an hour row is left out when an event off the hour runs
across it** (12:30 to 13:30 stands in 13:00's place), as the design's
Saturday drew it; the design's busy Thursday kept a 15:00 row after a
14:30 event, which this one rule cannot do both ways.

**Decision: Event Time's minutes step by five,** Set Time's by one.

Found on the way: Preferences > Storage listed only the first two apps'
counts (`kStoreAppRows`), so Events' count needed the panel's store page a
row taller, and the tests' TestStorage now copies events as the firmware
does. Datebook's launcher cell moved every app after Clock one cell on in
the host tests and the scenarios.

## 2026-12-06: Stack frames read from the image's bytes

`scripts/stack_frames.py` counted frames from objdump's disassembly. That
disassembly prints about half of the image's functions as blank lines:
4,430 of 9,056 function symbols had an `entry` it could see, and
`runDeviceSync`, the largest frame in the image, was not among them. A
`--limit` on such a function passed without looking at it. None of the
Reader's 74 limited functions was among the unseen, so no limit was
broken unnoticed.

**Decision: read `entry a1, N` from the ELF's bytes** at each function
symbol's address (Python's standard library, no objdump), not from the
disassembly and not from `-fstack-usage`, which covers only what this
project compiles and not the prebuilt ESP-IDF and libc code on the same
stack. The two readings agree on every function both see. 9,024 functions
read; the 32 that do not start with `entry` are FreeRTOS's and the
interrupt vectors' assembly. A `--limit` that matches a function it cannot
read, or matches nothing, now fails.

`--path FUNCTION` follows direct calls and calls through a literal
address (not virtual calls or callbacks) and prints the deepest chain.
From `loopTask`, after builds without exceptions: 6,304 bytes, through
`loop()` 1,312, `sealedSync` 368, `runDeviceSync` 1,856, a record's card
text, `snprintf` and `_svfprintf_r` 800, down to a lock and an assert in
the heap. Not every link of such a chain can happen together, and calls
through pointers are not in it, so it is a guide, not a bound. The device's
`stack_min_free` lines (`when=sync_end`, `when=reader_chapter`) say what
happens.

## 2026-12-08: Preferences' panel picker, and stacked rows only for controls

On the device, after stacked Preferences shipped, the owner asked for two
things: "the upper right should be a dropdown picker to allow switching
between pref panes", and "the vertically stacked item should be an
_option_. specifically for picker controls. Storage for example looks
pretty rough right now."

**Decision: a panel's name in the title row is a picker of panels.** It
opens a popup of every panel in the index's order, the one shown chosen;
a choice opens that panel on its first page. The plain name that took no
tap is gone; the Panel menu stays. The index has no picker.

**Decision: a row stacks only when it has a control.** A picker, or a
framed field that opens a dialog (Set Time, Set Date), keeps its label
on its own line and its box under it. A row that only shows a value is
one line: Bold label from the margin, the value in one column on every
panel (after the widest of the panels' value labels), a prose line's
pitch (52 px at Classic's line) to the next row. Rows of buttons have no
label and their own height. No panel has a field typed into; such fields
are in dialogs and are unchanged.

Pages, Classic then Compact, upright and turned: Storage 4 and 6 to 2
and 3 (Classic), 3 and 4 to 2 and 2 (Compact), paging by its two parts
again where the window holds each whole; Wi-Fi 2 and 3 to 1 and 2
(Classic); General turned 3 to 2 (Classic). General upright stays two
pages in Classic: Dev Mode's box ends 14 px past the window. Every other
panel's count is unchanged.

## 2026-12-08: Drive, a firmware image of its own

The drive mode probe showed the card can be a USB drive at run time
([drive.md](drive.md#how-it-was-found-the-probe)), and what it costs built
into PxOS: TinyUSB's buffers, 32 KB of internal RAM held at every boot,
and 2.8 points of the app slot. The owner chose not to pay that in PxOS.

**Decision: Drive is its own image, in `app1`.** PxOS's Drive app checks,
saves, writes a handoff record in NVS, sets the boot partition to `app1`
and restarts; the Drive image sets it back to `app0` first thing, shares
the card, writes a result record and restarts. `app1` was unused: nothing
in PxOS does OTA updates, and the probes that ran from it are bring-up
tools. PxOS's `.bss` is back to main's (52,888 to 53,008 bytes, the 120
being the Drive app's own state), and its image grew 12,064 bytes for the
Drive app.

**How the images talk.** NVS, namespace `drive`, two fixed-size records
with a magic word, a record format and a CRC: RTC memory was the probe's
way, but two images place their RTC variables differently, and NVS also
survives a power loss, so a handoff with no result says the Drive image
stopped without finishing. PxOS knows `app1` holds a Drive image of its
record format before restarting into it from 48 bytes the linker puts
right after ESP-IDF's app description (`.rodata_custom_desc`), since the
precompiled framework's own description names "arduino-lib-builder" for
every image.

**The session's rules after the device runs.** No timer ends a session
while the computer holds the drive (the probe's idle end was an unsafe
removal to the Mac); the idle limit is a backstop after an eject or a
suspend. An eject within 10 s with nothing written reads as a locked
computer. While the computer holds the drive, the power button says to
eject first, and a 5 s hold ends it anyway: the X4 Pro has no other way
out.

**The clean mark.** The Drive image reads the FAT volume's clean bit
before and after a share, so PxOS can say "not closed cleanly" from the
card itself, not from how the session ended.

Not on the device yet: all of it. The probe's USB code is the part that
ran there.

## 2026-12-09: Preferences: more space between rows, and checkboxes

The owner, after the stacked form on the device: "in prefs we should give
more space between form nodes, and invent a checkbox, but the new layout
ideas are working pretty well." The layout stays.

**Decision: 22 px after a box and 60 px a line, at Classic's line** (14 and
52 before; 15 and 44 at Compact's, 9 and 35 before). They are the most that
keep General on one page upright with Dev Mode a line. 28 px was tried: it
put Dev Mode 22 px past the window, on a second page that repeats the
first. The space after a box is now well over the label's to its own box,
so a label reads with the box under it. One-line rows are at the touch
floor in every font, so a checkbox's row can be one. Pages, upright:
General two to one in Classic, Thin and Block (Compact was one), Storage
still two. Turned: Storage three to four (Compact two to three), Compact's
Display one to two, Compact's Wi-Fi two to one, General still two.

**Decision: a two-state setting is a checkbox.** One tap, no popup, its
whole row tapped, in the buttons' border: Dev Mode, Show lowercase letters,
Light and Wi-Fi. At Compact's line a box scaled from 28 px was 18 px, and
the border's 4 px cut corners made it look like a radio button, so a box is
never under 24 px. Three marks are in the build for the owner to choose
from on the device (layout.md, "Checkboxes").

Not on the device yet: all of it.

## 2026-12-09: Preferences: a No | Yes toggle in place of the checkbox

The owner looked at the three marks on the device and asked for something
else: "our own option of the iOS toggle", right-aligned, "a elongated
[ no | yes ] kind of shape" with a clear inversion on the selected one and
padding between the control and the selection. The checkbox, its marks and
their build flags are gone.

**Decision: a 5 px white ring round the block,** in every font. 4 px was
drawn first and read well enlarged; 5 is so it still reads as space on the
panel, where black spreads a little. The frame is 48 px tall in a 60 px row
(36 in 44 at Compact's line), so General stays one page upright.

**Decision: Show lowercase letters is a picker again,** of Yes and No. Its
label does not fit beside the toggle at Classic's line; the owner chose "a
classic dropdown" over wrapping it.

Not on the device yet: all of it.

## 2026-12-09: Lists and menus with a 1 px border and a stippled shadow

The owner: "now that we have our stipple trick, i wonder if a select
options list can be 1px border + a stipple shadow?" Pickers' lists and
menus, which draw one shadow, have both; the border was 3 px and Mono's
shadow a hard black pixel.

**Decision: the shadow hides what is under it.** The other way, black
pixels alone over what was there, was drawn too: over white they look the
same, but a line of text just below a Compact menu ran into its border and
made it look thick and uneven.

No item moves. A list too tall for an 8 px margin at its top and its foot
now gives up the one at the top, so its shadow stays off the device bar.

**Found, not changed:** turned at Classic's line, Preferences' Panel menu
(eight items, 546 px) is longer than the area (480 px), so its last item,
Text, is off the screen. It was so before.

Not on the device yet.

## 2026-12-09: Lists and menus with a 2 px border

On the device the owner liked the stippled shadow and found the 1 px border
"a little weak right now when it overlays something busy (on the left
side)", where no shadow parts a list from what is under it, so it is 2 px.
The rule above Edit Categories… was 2 px already; it now takes its weight
from the border's.

Not on the device yet.

## 2026-12-09: Preferences' Panel menu is gone

The title row's picker lists the same panels, so the owner approved removing
the menu. Turned at Classic's line it was also taller than the screen, and
Text, its last item, could not be tapped.

**Decision: Preferences' menu is Options, with About alone,** on the index
and every panel. Panel was its only menu; this is what Restore's list, Timer
and Drive show, which have none of their own. Doing nothing was the other
choice, but every other screen's title and Menu control open a menu.

Not on the device yet.

## 2026-12-09: A list's shadow only darkens

Over a launcher icon the owner saw the stippled shadow "inverting or
lightening the icon color. we want it to only darken whatever is below the
shadow." It painted the checkerboard's white pixels too, so black under it
turned half white. This replaces the earlier decision that the shadow hides
what is under it.

**Decision: black pixels alone, in the opposite phase to the icons'
stipple.** Over white the two phases look the same. In the icons' phase the
shadow falls on their gray's own black pixels and disappears there; in the
other, the gray under it is solid black, which reads as a shadow on it.

Not on the device yet.

## 2026-12-09: App slots of 3 MB and 1 MB (branch `opus/app-slot-resize`)

PxOS filled 85% of its 2 MB slot and the Drive image 29% of the other, so
the owner approved giving PxOS 3 MB and Drive 1 MB. `app0` stays at
0x10000 and `app1` moves from 0x210000 to 0x310000. The two cover the same
4 MB as before, so the data partition, NVS, otadata and coredump stay
where they are. `flash.sh --repartition` moves a device, once; the
procedure and what each interruption leaves are in
[x4-pro-bringup.md](x4-pro-bringup.md#from-2-mb-app-slots-to-3-mb-and-1-mb).

**Decision: the partition table is written last.** otadata, then Drive,
then PxOS, then the table. Under the old table the new Drive lands in the
part of the old `app1` its image does not use, and PxOS's place is the
same in both, so each is a write an ordinary update could have made, and
the table on the device says whether the move is done. The table first
would have left a device that says it is on the new layout with Drive not
there yet. The one write that leaves nothing able to start, the table's
4 KB sector, is the shortest.

**Decision: an erased table is refused unless asked for.** A cut inside
that write leaves the table as 0xFF, which tells nothing about what the
device is, and the rule is that only the known old table is moved from.
`--table-erased` is the person saying it.

**Decision: one esptool call.** esptool 5.3.0 writes the files in the
order given and checks each one's MD5 before the next (`cmds.py`,
`write_flash`), so one call keeps the order without connecting again
between the writes, which the connector makes the risky part.

**Finding: nothing stores an app slot's address.** PxOS and the Drive
image look up `app0`, `app1` and the data partition in the device's table,
by subtype or label; the handoff is a boot partition set the same way; the
image id is at an offset into `app1`; nothing does OTA updates. The table
stays at 0x8000, where the stock bootloader reads it. The storage probe's
fixed addresses are the OEM layout's, and it refuses its scratch area on
any other.

**Finding: an older checkout refuses a moved device.** Its `flash.sh`
compares the device's table with its own `dist/partitions.bin` and stops
before the backup (run, from 97ceaac and 1e2eb85, over the model flash).
Its manifest and docs still name 0x210000 for a probe, which would land in
PxOS's slot, and its message points at the bring-up doc, whose move from
the stock layout erases the records. That section now says so at its top,
and this `flash.sh`'s message does too.

Not on the device yet.

## 2026-12-09: Card apps, the first step (branch `opus/card-apps-scripts`)

Small apps kept on the card as a script, on by default
([card-apps.md](card-apps.md)). Two probes came first, on draft pull requests:
one wrote Clock as a script that matched the built-in Clock pixel for pixel,
the other ran scripts from the card on the device and measured it.

**Decision: what an app keeps is a record in the store,** one for each app in
a collection of its own, `app-state`. The other choice was a file of its own
in flash, as the probe had. A script's `state` is all that an app with no
records has, so it is the person's data, and the store already copies, backs
up and restores what is in it.

**Decision: the launcher draws the list it last had, and reads the card
after.** Both at boot and after a sleep the card is not ready when the first
screen is, and reading each app's app.txt takes about 10 ms on the device.
Waiting for either would slow the first screen; drawing without the apps
would move every icon after them a second later, under a finger. So the
last list is kept in NVS, and a wake leaves the launcher alone until the
card's check is done.

**Decision: two apps with one name are both shown.** PxOS's own comes first.
Hiding the card's would be a silence to explain, and renaming it a surprise.

**Finding: the alert's box was too small for an error.** Three lines touched
its frame and a fourth was not drawn. It now grows a line at a time from the
third to the fifth, and ends a longer one in an ellipsis. Alerts of one or
two lines are as they were.

## 2026-12-09: Card apps that are lists of records (branch `opus/card-apps-records`)

An app that is a list of fields, with no code, whose records are in the
store ([card-apps.md](card-apps.md), [storage.md](storage.md#card-apps-records)).
Contacts and Expenses are the samples. The probe before it kept its records
in a place of their own.

**Decision: what is in flash says which collections there are.** The store
lists its folder at boot and makes a collection for every `card-<app>.db`.
The other choices were a list of them kept somewhere, which could disagree
with the files, and the apps on the card, which may be gone.

**Decision: the store knows nothing of an app's fields.** A record has no
title there, and Import, Restore and the backups never read app.txt. So they
do the same with the app there, changed, broken or gone.

**Decision: a record has one page, and it suits being read and being
changed.** A contact is read far more than it is changed and an expense the
other way round. The page shows what a record holds, and a tap on any of it
opens the form at that field, so changing one thing takes the taps it would
take if the form had opened at once. The other choice, a line in app.txt to
say which, would have been one more thing to explain.

**Decision: a record emptied is kept.** A memo emptied is thrown away. Here
an app.txt can lose a field, and what looks empty may not be, so a record
goes only when it is deleted.

**Finding: a power cut in a first save ended all saving.** The temp file it
left, empty, was taken at the next boot for a file that does not read. It
could happen to Tasks' first save too. Fixed.

**Finding: a backup could hold 16 files.** With a file an app, the tenth
card app with records would have ended backups to the Mac, and restores from
it. Both sides take 128 now.

**Finding: a deleted event's note said Details….** Read without the
keyboard, an event's note had the label of a memo's second button, over one
that asks to delete the note. It says Delete… now, as a task's does.

## 2026-12-10: A save says it worked only when it did (branch `opus/store-checked-writes`)

**Finding: a full flash could have emptied a file of records.** Arduino's
`File::close()` drops the answer of `fclose()`, and with littlefs that is
where a full partition is found out: a write of up to a few KB is still in
stdio's buffer when it says it worked. So an append that did not get there
was taken for saved, and a rewrite went on to rename its temp, empty by
then, over the file. Nobody has seen it. The partition is 12 MB, and what
is in it is far less.

**Finding: the other way it could fail, it removed the file.** By its
source, esp_littlefs 1.22.2 (the version the core names) keeps a file whose
close itself failed in its list of open ones until a restart, and refuses
to rename or remove it. The rename of the temp would then have failed, and
the store's answer to that was to remove the old file and try again, which
fails as well. littlefs renames over a file in one step, so the second try
had no use, and it is gone.

**Decision: POSIX's calls, with a sync before the close**
(`src/store/flash_files.h`). Read in the source of ESP-IDF's VFS,
esp_littlefs and littlefs: the errors of write, fsync and close all get
through. Those of close alone are not enough: after a write or a sync that
failed, littlefs closes the file and reports nothing. With the sync first,
an error comes while the file is still open, and the close after it goes
well. The two commit once between them, as the close did by itself, so
a save should take what it took. Not measured.

The other choice was to compare the file's size after closing. It needs a
lookup a save, and it tells less: a file of the right size can be the one
that was there.

**Finding: a file that did not open was taken for one that was not there.**
Arduino's `LittleFS.exists()` opens the file to answer. At boot a
collection whose file did not open, for want of memory for example, would
have been taken for a new one, and its first save would have replaced the
file. The store asks `stat()` now, and only "no such file" is missing.
Anything else refuses the collection's saves until a boot that can read it.

**Decision: a save that fails says so however it is left.** Done said "Not
saved", and Home went to the launcher without a word. Now that a full flash
is noticed, that would be how most people met it. The alert comes up over
wherever they went. In the Tasks and Datebook menus, and at Details…, it
comes up in place of what was asked for, which the next try opens.

Not seen on the device: that a full flash's error gets through is taken
from the source.

## 2026-12-10: Card apps' icons, and waking in one (branch `opus/card-apps-icons`)

`icon.txt`, icons for the three samples, and a wake from deep sleep back to
the card app that was open ([card-apps.md](card-apps.md),
[power.md](power.md#back-to-a-card-app)).

**Decision: an icon is 60 by 60, a mark a pixel.** Measured: every built-in
icon lies in the same 60 by 60 box of its cell, and Drive's fills its
height. Half that, a mark for each 2 by 2, would have been easier to type
but could make neither the 1 px stipple nor a smooth corner, and so would
not have looked like one of them. Two marks are all there are: gray is `#`
and `.` by turns, as it is on the panel.

**Decision: the icons are kept in a file in flash, not in NVS.** The list of
apps is in NVS and stays there. Sixteen icons are 7.5 KB, and NVS has 20 KB
for everything, with room needed for the old and the new while one is
written. The file is read at boot when there are apps, all icons at once,
since opening files is what is slow there.

**Decision: what is wrong with an icon is in the app's About.** An alert
when the app opens would be in the way of a person who only uses it, and
the log is out of reach of one with no cable. The icon is read again when About
is chosen, so nothing is kept for it.

**Decision: a wake into a card app waits for the card.** The other choices
were to draw the launcher and go to the app when the card is ready, which
moves the screen under a finger, and to keep a copy of the app's files in
flash, which would open an app whose card is out or whose files have
changed. The wait is the card's check less the part of `setup()` that runs
beside it, and 1 s at most. It is measured on the device in `ui: card wake
waited_ms`, and not yet known.

**Decision: which app it was is in the sleep record, where it was in NVS.**
The record keeps its size and version, so builds before and after this read
each other's. Its `memoId` was 0 for a card app; it is now a CRC of the
folder's name, and 0 still means the launcher.

## 2026-12-10: Files (branch `opus/files-app`)

A read-only browser for the microSD card ([files.md](files.md)).

**Decision: Files has its own way to the card, with one call in it.** The
card driver refuses every path outside `/pxos`, since the card holds the
owner's files. Letting reads through there would have left one check, on one
flag, between any of PxOS and those files. Instead the driver has a second
interface, `CardFolders`, that lists a folder and has nothing else, and Files
is given only that. The refusal is untouched, and a new test runs the device's
own driver to hold it there: it had none.

**Decision: a folder is read on the UI's task.** It is bounded instead: two
thousand names, a second of reading, two of a card that does not answer. The
card copy's worker would have kept it off that task, behind whatever that
had queued: with a card just put in, every record. The screen would then
have needed a state to wait in, and a redraw to leave it.

**Decision: where it was is not kept.** Other apps open where they were left
after a restart, from NVS. Here that is a path of the owner's, so it is kept
in memory, and a restart or a deep sleep is back at the root.

**Finding: the core dump.** Arduino's ESP-IDF saves the tasks' stacks to the
`coredump` partition when the firmware crashes. Nothing in PxOS reads it or
sends it anywhere. FatFs keeps the name it is reading on the stack, so a
crash at that moment would leave one in flash, as a crash while a memo is
drawn may leave a piece of the memo.

**Finding: no card is noticed only by asking.** The slot has no card detect,
so a card put in was found by a save, a wake or Test card. Files asks every
five seconds, but only while it is showing that there is none.

Not seen on the device: how long a large folder takes, and what a card
pulled out while one is being read does.

## 2026-12-10: The owner's words out of the log (branch `opus/log-no-titles`)

Files logs no name on the card, and its review found that other apps logged
the owner's words: a book's title, the first 48 bytes of a saved memo, task or
event, each key typed, and categories' names. They are gone
([serial-log.md](serial-log.md#what-is-not-in-it)).

**Decision: a category is logged by its number.** Its name was in the line
that says what is on screen, so it was also in the sleep line RTC memory
keeps. The launcher's are by number too, though they start as ours: they can
be renamed.

**Decision: keys typed are logged as `*`, as a password's were.** One a line,
they spelled out what was being written. The tests that read them ask the App
what was typed, or the store.

## 2026-12-10: Empty screens (branch `opus/empty-states`)

Every list that can be empty now says so in the middle of its room
([design-notes.md](design-notes.md#an-empty-screen-says-so-in-the-middle)).

**Decision: a list that is empty because of a category names it.** "No memos
in Work", not "No memos": the rest are in other categories. Tasks' two other
filters, Due only and Completed Hidden, have words of their own.

**Decision: a card app's list goes by the app's name, "Nothing in Contacts".**
`one:` in its app.txt gives the word for one record and none for several, and
guessing one ("No entrys") would be wrong for some.

**Decision: the Reader and Files share what they say of the card.** There is
one table of it. The Reader waits for a card after a wake, so it says when
it turns out that there is none.

**Left as they were:** Datebook, whose empty hours are places to write; an
empty memo or note, the same; Preferences > Wi-Fi, whose status says that no
network is in range, over the buttons that do something about it; Restore,
which opens an alert and not an empty list; Drive, which has no list; and a
chapter of a book with no text or too large, whose words are that page's.

## 2026-12-10: Scrolling by dragging (branch `opus/scroll-drag`)

A drag near a list's right edge turns its pages ([scrolling.md](scrolling.md)).

**Decision: the page a drag is at is drawn only when the panel is free.**
Drawing ahead, as a tap is, would draw every page the finger passes, and
refresh for one it came back from. A step costs next to nothing to draw, so
nothing is lost by waiting. The lift is drawn ahead, as any input is.

**Decision: the bar covers the list.** Nothing under it has to be drawn for a
step, so none of it is: the cursor line's clip would have laid the whole
screen out again to draw a strip of it.

**Decision: whatever draws the screen again ends the drag.** It is simpler
than saying what may go on under one, and the finger is only lifted and put
down again. `App::noteRefresh()` is the one place.

**Found on the way:** Tasks left the clip 8 px short of the area's right and
foot with a black border, so the rule under its title stopped there.

## 2026-12-10: A drag draws where it stops (branch `opus/scroll-settle`)

On the device a swipe over three pages drew the one in between, half a second
late. A step now waits while the finger is passing
([scrolling.md](scrolling.md#few-refreshes)).

**Decision: a step that waited is drawn 80 ms after the finger slows, not at
once.** A finger that turns back is slow for a moment, and one that has
slowed is often about to lift, and a lift just after a bar's refresh began
waits for all of it.

**Not done: drawing early at the bar's ends,** where a finger on its way past
can only be at the last page. It showed the bar up to a quarter of a second
sooner to a finger that stays, and made one that lifts wait for it.

## 2026-12-10: The bar shows to a finger that waits (branch `opus/scroll-hold`)

The owner, of dragging at the edge: "if I hold/dwell I kind of expect it to
show sooner". A finger held still in the strip now shows the bar after 250 ms,
and one that stops after a fast move sees it 40 to 50 ms sooner
([scrolling.md](scrolling.md)).

**Decision: its speed is taken over 60 ms and it must be slow for 50,** from
80 and 80. A swipe of up to half a second that comes to rest and lifts within
30 ms still shows no bar. One that takes longer slows so gently that it can
show one just before it lifts.

## 2026-12-11: Reading a book (branch `opus/reader-ui`)

The Reader's new screens, from the owner's rounds of drawings
([reader.md](reader.md)): keys at the sides of the page, a strip with the
bars, a chapter's start, Contents with each chapter's length, and two
dialogs.

**Decision: how far into a book is by its chapters' bytes of XHTML.** Pages
would need every chapter read and set. The ZIP's directory has the sizes,
and it is read when the book is opened.

**Decision: the book's line is a scroll drag on its side.** A pixel of it is
a page to `ScrollDrag`, with a table that takes each to itself or to the
tick, the end or the ring near it, so a drag knows nothing of chapters. A
finger's waver of a pixel is no move.

**Decision: a tap on the line goes there.** It is how the ring is a way back
in one touch, and what the line looks like it would do. Not near the handle,
where it is more likely the start of a drag.

**Decision: of several entries of Contents in one chapter, the first is in
Bold,** where the last was. The line and the ball are its, and how far into
the chapter the others point is not read.

## 2026-12-11: The library as covers (branch `opus/reader-library`)

The books on the card as a grid of covers, with every book's place, progress
and title kept in flash ([reader.md](reader.md#the-library)).

**Decision: two files in the store's folder, not NVS.** Every book's place is
5 KB at the most and the titles up to 200 KB; NVS has 20 KB for all. The
seven places stay in `as-reader`, so either file can go missing and the book
being read is still where it was, and the firmware before this one finds
its own.

**Decision: how far into a book is written with its place.** Working it out
for a cover would open the book.

## 2026-12-11: The side keys, after using them (branch `opus/reader-side-keys`)

The owner's first notes: no black border at the sides of a book's page, keys
of one size from the screen's edge, more room beside the text, and keys
drawn only while the bars show ([reader.md](reader.md#the-side-keys)).

**Decision: `App::border()` is the border the screen has.** The area, the
drawing and the taps all start from it, so the page and all that shows over
it lay out to the edges with nothing of their own.

## 2026-12-11: One side key a side (branch `opus/reader-one-key-a-side`)

The owner, after using two: "due to the much smaller size vs the kindle 3, the
sw buttons are kind of wrong. basically the whole right side can be next and
the whole left side can be prev. the thumb can reach both".

## 2026-12-12: The side keys are not drawn (branch `opus/reader-hidden-keys`)

The edges of a book's page still turn it, and nothing marks them; the text
is back at 20 px from the screen's sides ([reader.md](reader.md#the-side-keys)).

**Decision: a new version of the Reader's preferences, not a new value.** Side
keys was Edge, Outline or Off; it is On or Off now, in its place in the
record. Version 2 loads a version 1 record through an upgrade, Edge and
Outline as On, so no one's Off is lost. A build before this one reads a
version 2 record as the defaults.

## 2026-12-12: The 12-hour or 24-hour clock (branch `opus/clock-12-hour`)

The owner: "we also need a 12/24 option in prefs somewhere. I'm a 12p man."
Datebook was 24-hour; everything else was 12-hour with no choice
([clock.md](clock.md#12-or-24-hours)).

**Decision: a toggle beside Set Time, not a row or a panel of its own.**
General's rows fill the upright screen at Classic's line, so a row would
have made the panel two pages, and a Formats panel for one choice would move
the index's names and every scenario's taps on them. The toggle says
"12-hr" and "24-hr": with "12-hour" and "24-hour" Set Time's field was too
narrow for "12:59 pm" in Block.

**Decision: the log keeps its forms.** `ui: set_time 8:42 pm` and `ui: clock
minute 9:42` stay 12-hour and Datebook's lines 24-hour, whichever clock is
shown, so the scenarios' waits and counts do not depend on a setting.

**Decision: Event Time's hour runs through the day,** as it did, on the
12-hour clock too (Up from 11 am is 12 pm), where Set Time's keeps its half.
An event moved an hour past 11 am landing at midnight would be a surprise.

## 2026-12-12: Datebook's short hours, lighter lines, the Mac's events without gray (branch `opus/datebook-short-hour-labels`)

**Decision: the Week view's 12-hour labels are "9a", "12p".** "12 pm" in
Compact made the labels' column the widest thing on the left; the short
forms give it back to the seven days. The Day view keeps "9:00 am": its
am or pm sits in a column of its own (`dayTime`), not in `formatHour`, and
it has the room. The 24-hour labels do not change.

**Decision: one light rule for Datebook's horizontal lines.** The owner: "in
the calendar app, we should use an even lighter stipple for the horizontal
lines." The Week view's hour lines were `chrome::divider`, every other pixel
black; the Day view's rules were `chrome::dottedRule`, 2 px dashes every 6
px. Both are now `chrome::lightRule`, one pixel in four, placed by the
screen's column so the dots stand in columns (in Gray4 every other pixel
light gray). The Week view's lines between the days, and the dotted rules
of Memos, Tasks and the rest, are unchanged.

**Decision: no checkerboard in the Mac's events' bars.** The owner: "let's
not use this gray fill color concept for the bars. let's use a 1px border
and then white fill. the gray is leading to some obvious ghosting." On the
1-bit panel the gray was a checkerboard. In the Week view such a bar is a
1 px outline, white inside, and an all-day mark is white inside its 2 px
border. In the Day view, at the owner's "let's thin them a bit and make
them solid dark", the bar is solid black, 3 px to Datebook's own 5, in the
middle of the same place. The Month view's marks keep the checkerboard
(`App::outsideFill`, now theirs alone).

## 2026-12-12: Glance, and titles in the week's bars (branch `opus/datebook-week-titles`)

The owner, after first using Datebook, asked for a font "even smaller than
compact" for "loading text into a bar on the week view", text "not supposed
to be read outright, but is supposed to invite you to tap, or to remind you
what you already read". A probe drew it in two weights at Palm x 1.5 and set
it in the week's bars, through four rounds of the owner's comments in Figma.

**Decision: Glance is a font beside the collection, not of it.** One style,
a limited set (a-z, A-Z, 0-9, space and . , : ' - / & ( )), its grid in
`fonts/glance/`, compiled into `fonts::kGlance`. Never the System font,
never an app's Font: it is for glanceable text only, and a choice in
Preferences would offer it for reading.

**Decision: the 1 px weight only.** The owner chose it over a 2 px weight;
the 2 px weight and the probe's drawing tool stay on the probe branch, not
in the tree, since the grid is now edited by hand like the others.

**Decision: `Font` carries `caps` and `descent`.** The bars place their
titles by the capitals' top (2 px under the bar's top) and stack lines by
capitals and descender, which the compiled font did not say. Both bytes
fill padding, so no `Font` is larger.

**Decision: lanes per group of overlapping events.** Bars side by side
were as many a day as the day's most at once, so one overlap narrowed every
bar of the day ("Gym" showed "Gy" when titles came). Now only events that
overlap, directly or through others, share the width (`assignLanes`). The
Day view's bars are a fixed 5 px at a lane's offset (`daySlots`' own lanes),
so they had nothing to narrow and are unchanged.

**Decision: titles by words, cut with no mark.** The rules on the owner's
board: lines that do not fit are dropped, a word wider than the bar shows
the letters that fit, a bar under 16 px shows none, white on Datebook's
bars and black inside the Mac's outlined ones. A tap shows the title whole,
so an ellipsis would only take room. A line cut short drops a last "&",
"/" or "-" ("Book club &" reads as a fragment).

**Left as it is: the bars' 6 px inset.** Each side of a bar keeps 6 px from
its column's lines. A 2 px inset would give a bar 8 px more, about 1.3 of
Glance's characters; on 26 invented titles it shows a whole further word on
one line for 4 ("Call mom" over "Call", "Write the" over "Write").

**Flash.** The app grew 2,816 bytes, from 2,030,992 to 2,033,808 of app0's
3,145,728 (`build.sh`, 2026-12-12); static RAM is unchanged at 79,228.
Glance's data is 1,646 of them (450 of bitmaps, 1,168 of glyph table, 28
the font). `assignLanes` first sorted with `std::stable_sort`, whose
templates cost 1.6 KB more; an insertion sort, a day holding a few events,
took that back. The Drive image does not draw Glance and is unchanged.

## 2026-12-12: The week view's layout pass

The owner reviewed a screenshot of the Week view and settled its changes
over five rounds of mockups in Figma, drawn at 1:1 from the screenshot and
the view's rules with invented events.

**Decision: overlap instead of lanes.** A group of overlapping events
(as `assignLanes` grouped them) draws its first, the earliest start and
the longest at the same start, 90% wide at the left, and each later one
90% at the right over it, in order of start, with a row of paper round it
where it sits on a bar under it. Lanes made each bar of a group narrower
with each event added; the overlap keeps every bar 90% wide, so titles
keep their room. `stackOverlaps` replaces `assignLanes`, which nothing
else used. Three or more at once follow the same rule; the owner has not
seen that drawn.

**Decision: the strip follows the week.** Rows are the busiest day's
all-day events, 0 to 3, so a week with none gives the grid the strip's
room. Past three, two marks and Compact's ellipsis, which says "more"
without a number that would need reading. The marks' borders are 1 px,
lighter than the 2 px they were.

**Decision: the strip opens over the grid.** A tap anywhere on it
(whenever it has a row) opens it in place, over the top of the grid,
which does not move; the next tap closes it and does nothing else, so a
tap meant to close it never opens a day by accident. In the opened strip
a multi-day event keeps one row across its days (the first row free over
them, which for intervals taken in order of start needs no more rows than
the busiest day); the closed strip keeps each day's own order, as before,
so a mark may change rows where days differ.

**Decision: pixels, not Classic's sizes scaled.** The owner's numbers
(the bars 2 px in, titles 3 px in, marks 9 and 18 px, 8 px of paper above
the buttons) are pixels in every font, as the Week view's were already
(its 12 px mark rows, 6 px bar inset).

**Left as it was: the first hour's label at the strip's rule.** When the
grid's first hour is even (8:00, the default Day starts), its label sits
centred on the grid's top line and its top reaches the rule under the
strip, as it did before. The owner's rule drops a label that runs into the
grid's foot; whether to treat the top the same way is left to the owner.
(Later the same day the owner chose "same rule on top and bottom": a label
whose text would reach the rule over the grid is not shown.)

**Decision: Datebook's buttons 8 px above the device bar, Datebook only.**
The owner chose the Week view's foot as a rule with 8 px of paper above
and below the buttons, and the buttons 8 px above the device bar. The
system's row (`buttonsTop()`, 16 px above at Classic's line, 11 at
Compact's) stays as it is in every other app: the owner wants the room
to prove itself in Datebook before it becomes the system's.
`datebookButtonsTop()` places New and the views in all three views, so
switching views does not move them; the Day and Month views' own feet
still end at `buttonsTop()`. Pixels in every font, so at Classic's line
the buttons moved 8 px, at Compact's 3.

## 2026-12-12: Datebook's Day and Month views follow the Week view (branch `opus/datebook-day-month-pass`)

The owner, after the Week view's layout pass: "same 9p treatment for the
day view. on the month view we can do the reverse, let's get rid of the
far left and far right vertical lines and just run the UI to the edges.
and let's do the action bar on those two to match the week views".

**Decision: the Day view's times as the week's hours.** On the 12-hour
clock a time is "9a" on the hour and "12:30p" off it, the end "–10a".
The digits stay in the view's font with "a" or "p" in the small font in a
column of its own, so the digits keep one right edge as "am" and "pm" did;
with no gap before the letter it reads as one word, as the week's "9a"
does. The column is sized for the widest digits, not the ones on the page,
so the titles keep their place from day to day. The 24-hour clock is
unchanged.

**Decision: one foot for the three views.** The 1 px rule 8 px above the
buttons is drawn under every view (`datebookRuleY()`, in
`drawDatebookFoot`), so switching views moves nothing at the foot. In the
Month view the rule is the last row's bottom line, not a line under it:
the grid's six rows share the room down to it, the last taking what is
left over, so there is one line there, not two a few pixels apart. The
Day view's rows and its scroll bar end `px(4)` above the rule, so the
last row's dotted line does not sit on it.

**Decision: the Month view's grid to the area's edges.** Columns are
`area().w / 7`, the last taking the remainder, as the Week view's are, and
the vertical lines are only the six between the days; the rows' lines run
across the whole area. The days' letters stay centred over their columns,
and a cell's contents keep their offsets from its left edge, so the first
column's number is 2 px further left than it was (3 turned).

## 2026-12-12: the week's events that start together, side by side (branch `opus/datebook-week-labels-and-same-start`)

The 90% overlap let a later event cover an earlier one's title when both
start at about the same time: two at 14:00, the shorter over the longer,
left a sliver of the longer's first line. The owner chose to put such
events side by side.

**Decision: the measure is a title's line on screen, between tops in
order of start.** A bar needs 18 px for a line of Glance with its 3 px
padding, so a later bar whose top is at least 18 px below every earlier
top in its group can cover the earlier bars without hiding a first line.
Comparing each top with the one just before it, not with the group's
first, is what keeps that true for three or more: 0, 15 and 30 px apart
chain into one row of three lanes, where comparing with the first would
put the third over the second 15 px below its top. It is in pixels, not
minutes: upright a half hour is about 22 px, so starts half an hour apart
keep the overlap, and turned it is about 11 px, so they stand side by
side.

**Decision: a row of lanes takes a bar's place in the 90% rule.** The
group's first row is the 90% at the left (or the whole width when it is
the whole group), each later row the 90% at the right, split evenly into
its lanes 2 px apart, the last lane taking what is left over. So the
overlap's look is unchanged where starts are far apart, and side by side
appears only where it is needed. Narrow lanes cut long words to the
letters that fit, as a narrow bar always has.

## 2026-12-12: the Month view's day last shown as a light stipple (branch `opus/datebook-month-active-stipple`)

The owner chose, on a Figma board of two densities, a light stipple
behind the day last shown in place of its 3 px outline, "rather than
inventing new lines", at one dot in eight "to start".

**Decision: a shared helper that draws around what is there.**
`chrome::lightStipple(s, r)` is drawn after the cell's contents and reads
them back from the surface: a dot (Mono: y even and x + y a multiple of
4, in the screen's coordinates; Gray4: light gray) goes only where
nothing in `r` is within 1 px, so the number, today's black box, the
marks and "+N" keep a row of paper round them. Where the dots go is
worked out before any is drawn, so the background is not kept clear of
itself. Other views may use it for a selected or active place.


## 2026-12-14: a dark appearance for the whole system (branch `opus/eng-513-os-dark-mode`)

The owner approved the look after four rounds of mockups in Figma, drawn
by a render-only probe that turned the host renders over after drawing.
This makes it a setting, Preferences > Display > Appearance
([display.md](display.md#appearance)).

**Decision: dark mode's rules in the shared parts, then one turn of the
drawn tones.** The owner's direction was that the page is drawn dark by
the software, not by turning the panel's output over, since faux shadows
cannot be turned over and look right. Two ways fit that. Tone roles
(paper and ink set by a theme) in every app would touch about 500 places
where `src/ui/*.cpp` names black or white, each a chance to change a Light
screen. The way taken changes only the shared parts (`chrome.cpp`, under
`chrome::dark()`) and two app details (Datebook's own events, the Reader's
covers), then turns the tones over in `App::draw()`, clipped to what was
drawn and leaving out the device bar. Light draws exactly as before, which
`render_diff.sh` shows, and the turn is a loop over the pixels in place,
with nothing on the loop task's stack.

**Decision: the turn happens in the tone buffer, before presenting.** The
buffer always holds what the panel shows, so `presentMono()` and the
refresh kinds need nothing new, and a line band or a menu's fast refresh
sends dark pixels as it sent light ones. Two draws paint over the last
screen without clearing it (the drag's wide bar, the Reader's line). Each
turns its rectangle back to light, draws, and turns it over again.

**Decision: with Dark, the Reader's page is always dark.** Its Page
preference chooses only with Light. The Reader draws the page light while
the system is dark, so the one turn makes it dark and a Dark page is never
turned over twice. The simplest reading of "in dark mode, the page should
look as its existing Dark page does". A light page in a dark system was
not asked for.

**Decision: the white line belongs to the bar.** The probe drew it on the
area's last row. Drawn by `chrome::deviceBar()` on the bar's first row, it
is not turned over, and the draws that turn their own rectangle back and
forth cannot reach it.

## 2026-12-16: WxOS ready to flash, with sleep (branch `opus/wxos-device-build`)

Goal: let WxOS be tried on the device, with the power button sleeping and
waking it, and go back to PxOS after. Setup and commands are in
[wxos.md](wxos.md#on-the-device).

**Decision: one flash script, with `--wxos`.** `flash.sh --wxos` is PxOS's
update with WxOS's image at app0; the table check, the write ranges, the
backup and the boot summary are the same code. `build.sh` always builds
`x4pro-wx`, so every build compiles it and `test_flash.py` can test both
ways, at about 12 s of build time.

**Decision: WxOS never writes the data partition.** It mounts without
formatting, and its store's files refuse every write and log it, so PxOS,
flashed back, finds its records byte for byte as it left them. Checked in
the simulator against a flash PxOS wrote, and against one with a temp file
the store's load would remove. On the device, littlefs's mount and
esp_littlefs's grow-on-mount are believed not to write for a filesystem
PxOS made at the partition's size; that was read, not run.

**Decision: PxOS's sleep, cut down.** The rules and the board's calls are
`src/power/`, shared already. PxOS's `sleepNow()` is tied to its App, the
store's flush, the card copy, NVS and the Timer, so WxOS has a short one
of its own. Taken: the short press, light then deep sleep, the wake to the
same screen, auto-sleep at a fixed 2 minutes. Left: a deep-sleep record
(the wake is a boot to Home), the long press's light, the low-battery
alert and sleep, and the repeated last lines. Moved out of `main.cpp`: the
store's PSRAM-first allocator, which WxOS needs too.

## 2026-12-16: WxOS's launcher behind the favourites, and the screen's edges (branch `opus/wxos-launcher-and-screen-edges`)

Goal: the owner's two changes after trying WxOS. The launcher rises behind
the favourites bar, which stays usable, and WxOS gets PxOS's four black
border widths, set from a first device menu. What it does is in
[wxos.md](wxos.md#screen-edges).

**Decision: the launcher's mark shows pressed and closes it.** While the
launcher is open the mark is white on a black square, and a tap on it
closes the launcher, so the mark that opened it is also the way back. The
favourites open their apps as on Home.

**Decision: share PxOS's settings record, not a second store.** The border
is one value for both shells, so WxOS reads PxOS's record in NVS and, when
its menu chooses a width, writes the whole record back through PxOS's
`encodeSettings()`: 52 bytes, read again just before. That keeps PxOS's
other settings as they were and PxOS finds the border after a flash back.
A record this build cannot read is left alone. The record's place moved
to `ui/settings_nvs.h` so the two glues cannot disagree on it; PxOS's
behaviour is unchanged. Considered and not taken: a key of WxOS's own in
NVS, which PxOS would not read, and a file on the data partition, which
WxOS must not write.

**Decision: the border code moves to `ui/border.h`.** `Insets`,
`heldBorder()`, `borderedScreenRect()` and `blackBorder()` were in
`chrome.h`, which WxOS does not include; `chrome.h` now takes them from
there. WxOS lays out in `wx::Area`, the screen inside the border, with the
surface's shift and clip, as PxOS's App does for its area.

**Decision: a width closes the menu.** As every choice in a WxOS menu
does, and as PxOS's popup does; a layer's content never changes in place.
Setting four edges means opening the menu four times, which is rare.

## 2026-12-16: WxOS's black status line and Home as four cards (branch `opus/wxos-home-four-cards`)

Goal: the owner's choices from the design round after trying WxOS: a
black 30 px status line with the time in Small, and Home as four cards a
page with a close box on each card's corner, in place of the card row
turned by sideways flicks, each of which cost a refresh. What is built is
in [wxos.md](wxos.md#homes-cards).

**Decision: the app's line gives up the status line's 6 px.** It is 52 px
(y 30 to 82) in place of 57, so a list still starts at y 84 with eleven
rows a page.

**Decision: a card opened again keeps its place.** "Newest opened first"
is read as when its card was made: a card opened from Home, a favourite or
the launcher stays where it is, so Home does not reshuffle on every visit
(design axiom 3). Home is laid out again only when it is come back to from
an app, on the page holding that app.

**Decision: the quick settings' caret rises out of the black line.** Its
tip is on the status line's foot, so the white caret reads as coming out
of the line, and covers neither the time nor the battery.

## 2026-12-16: WxOS's splash screen (branch `opus/wxos-splash-screen`)

Goal: the owner's "we need a WxOS spash scren just like PxOS has". WxOS
showed nothing new until Home was up, so the old picture sat on the panel
through the start-up. What is built is in
[wxos.md](wxos.md#the-splash-screen).

**Decision: one drawing for both shells.** `ui::drawSplash()` takes the
shell's name and the border, with PxOS's as defaults, so PxOS's call and
its splash are unchanged byte for byte (`test_ui_splash.h` still holds).
Considered and not taken: a copy in `src/wx/` drawn on a WxOS surface,
which would have let the two drift.

**Decision: the name in PxOS's splash font.** It is Classic Bold five
times over, which is also WxOS's Title stand-in, so the brief's choice
between the two is no choice. None of WxOS's stand-ins is large enough at
its own size, and Display has no letters. "WxOS" is 30 px wider than
"PxOS" and still 15 px clear of a 12 px border on each side, so the scale
stays PxOS's.

**Decision: the splash draws the border and lays out inside it.** The
border is then on the panel from the first refresh and does not appear
with Home (design axiom 3). The name and "Starting…" sit about the middle
of the space the border leaves and the number keeps its distance from its
foot, as WxOS's screens place what runs along the bottom; with the same
width on every edge only the number moves. PxOS's splash still has no
border: changing it was not asked for.

**Decision: the splash is WxOS's one asynchronous refresh.** As in PxOS,
it runs while `setup()` mounts the partition and reads the records, then
Home follows with a fast refresh. Every other WxOS refresh still blocks.
`flash.sh --wxos` now reads the boot up to Home's first refresh, since the
splash's timing line comes after `wx: boot board=`.

## 2026-12-20: WxOS reads taps while the panel refreshes (branch `opus/wxos-taps-during-a-refresh`)

Goal: the owner typed in a memo on the device running WxOS and reported
that "keyboard input seems to be blocking/synchronous", and that PxOS may
have the same issue. WxOS's glue refreshed with the blocking call and read
touch only between refreshes, so a tap that started and ended inside a
596 ms refresh was lost. What is built is in
[wxos.md](wxos.md#refreshing-in-the-background).

**Decision: every WxOS refresh but the sleep screen's runs in the
background,** with FreeInk's `displayBufferAsync()`, as PxOS's do: touch
and the pad are read all the while, what changes is drawn into the
framebuffer at once (ahead of the panel while it is busy), and the next
refresh starts when the panel is free. Full refreshes (a border or dark
mode chosen, a wake) run in the background too, as PxOS's full refreshes
do; the sleep screen blocks for FreeInk's `turnOffScreen`, and boot still
waits out the splash. `-DX4_UI_ASYNC_REFRESH=0` keeps the old way, and the
simulator builds it as `x4sim-wx-blocking`.

**Decision: no input queue in WxOS.** PxOS queues taps because its App
draws when it takes one and because a launcher icon holds the inputs after
it until its second refresh. WxOS's shell draws nothing when it takes a
contact and has no such second step, so each press and lift goes to the
shell as it is read, in order, and only the drawing is deferred. A queue
would hold nothing across a loop. Considered and not taken: moving PxOS's
queue into a shared header for both glues, which would have changed PxOS's
code for no behaviour in WxOS.

**Decision: finish each refresh when the panel is seen free.** WxOS calls
`waitRefreshComplete()` (FreeInk's sync of the panel's previous frame)
when the loop sees the panel free, not at the start of the next refresh as
PxOS does, so that sync does not stand between a key typed after a pause
and its refresh. It reads FreeInk's shadow, not the framebuffer, so it is
safe while the glue draws. PxOS logs that time as `sync_ms`
([memos.md](memos.md)); the 2026-11-29 entry believed it most of a 59 ms
part of each draw before it was split out. Doing the same in PxOS would
take it off a key typed after a pause. Not done there: PxOS's behaviour
was not to change in this branch.

**Not built: drawing only the cursor's line.** On this host a WxOS key's
tap, whole draw and whole presentation take about 125 us
(`./scripts/draw_bench.sh`, which now times WxOS's memo), four fifths of
it presenting the whole screen. At the 0.36 ms per host microsecond PxOS
fitted on 2026-11-29 that is about 45 ms on the device, a belief. The cut
needs the shell to draw a band clipped through dark mode, the bar's title
and shift, so it waits for the device's `draw_ms`.

**PxOS's typing path, read for the same question.** By reading
`src/main.cpp` at `82d9a37`, the default build (`X4_UI_ASYNC_REFRESH=1`,
Mono, `X4_UI_LINE_REFRESH_WINDOW=0`) takes every tap during a refresh,
draws each key's line ahead, and shows them all in the next refresh;
typing saves nothing until Done. So nothing there delays a key beyond the
panel's refresh but its own small costs: the key's line draw, FreeInk's
sync of the last refresh (`sync_ms`) at the start of the next, and a
whole-screen draw for a key that wraps, shifts or changes layout. Letters
still show a refresh's worth at a time, up to about 1.2 s after a key
typed just as a refresh began, which no code removes. One thing does lose
keys, in both shells: FreeInk's single-touch API (`pollGt911()`) reports a
press only when the controller goes from no contact to one, and a lift
only when it is back to none, so a finger that lands before the last one
lifts is no new press. The simulator models contacts the same way: with
PxOS's `ui-fast-typing` taps held 200 ms each (so each overlaps the next by
50 ms) PxOS keeps 1 key of 11, and WxOS's `wx-fast-typing-1` the same way
keeps none, one 1.7 s contact read as too slow for a tap. Whether the
owner's typing overlapped is not known; the device's log would show a
`held_ms` far longer than a tap. Reading each contact from the
controller's snapshot (`InputManager::getTouchSnapshot()`, ids and points)
would fix it in both glues; not built.

Verified offline on this branch:

- `./scripts/host_test.sh dist/screens`, `./scripts/render_diff.sh
  origin/main`, `./scripts/sim_test.sh`, `python3 -I scripts/test_flash.py`
  and `./scripts/build.sh`; results in the pull request.
- No device access was performed. Nothing in this entry has been seen on
  the X4 Pro.

## 2026-12-24: PxOS turns a page at a flick anywhere on a list (branch `opus/eng-537-flick-paging-anywhere`)

The owner wants to page "without targeting the scrollbar", as a first step
toward a screen with no device bar by default. Until now a page turned
only from the device bar, the side buttons, the thin bar's arrows, the drag
strip at the right edge, or a Scroll slot.

**Decision: a flick up shows the next page.** WxOS already reads content
flicks that way (the content follows the finger). The Scroll slot reads a
flick up as Page up, since it is a button whose triangles point; the two
now differ, on purpose: one is a control, the other the list itself.

**Decision: a touch on a paged list waits, and its tap is taken at the lift
or after 200 ms kept still.** PxOS acts on the press everywhere else, so a
flick that started on a row would open it. Ways considered:

- Act on the press and undo it if a flick follows: an opened app, a
  dialog or a checked box cannot be undone cleanly, and the panel would
  show it first.
- Take every tap at its lift: a slow press waits as long as the finger
  stays down, which is late.
- Wait until the finger has moved (a flick) or kept still (a tap), the drag
  strip's way. Chosen: a quick tap is down well under 200 ms and is taken
  at its lift; a slow one is taken at 200 ms (`kContentRestMs`) whatever
  the finger does after. A flick moves within its first few polls, so 200
  ms kept still is no flick.

Only screens with more than one page are affected; on a one-page list a tap
still acts as it comes down. The zone is the scroll bar's height left of the
strip, so the title row, the keyboard and Datebook's buttons are unchanged.
The flick itself is `classifyNav()` with no short direction: 24 px either
way, as WxOS found for content on this panel, not the Scroll slot's 8 px
down. A tap kept still goes through the input queue (`Input::Rest`) so that
an app's second step (the launcher's inverted icon) and a refresh in flight
are handled as for a press.

Verified offline: the host tests (`content_flick*()` in `test_ui_scroll.h`)
and `sim/scenarios/ui-flick-content.txt` under `./scripts/sim_test.sh`. Not
seen on the device: how 24 px, 16 px and 200 ms feel, and whether the
taps' added wait shows.

## 2026-12-25: The launcher's bar (branch `opus/eng-540-launcher-bar`)

The launcher's title tab became the floating bar of the design record
([without-the-device-bar.md](without-the-device-bar.md#the-launchers-bar);
what it draws is in [launcher.md](launcher.md#the-launchers-bar)).

**Decision: one bar for every font, the grid at y 56.** The bar's type is
Compact whatever the default font, so it is a fixed size, and the grid
under it starts at `chrome::kLauncherTop` in every font: where Classic's
title row put it, so most renders and the scenarios' taps on the icons did
not move; Compact's grid is 8 px lower than its 48 px title row made it.
The menu bar still draws over the band at the screen's title row height,
which in Compact (48 px) still covers the bar and its shadow (to y 46).

**Decision: the category list opens from where it did.** Its anchor stays
the old picker's text place, which is within a few pixels of the pill's
text, so the popup, the host tests' item taps and the scenarios' did not
move. The pill's tap area runs from 8 px left of it to the area's edge
across the band, which also covers the old picker's tap points.

**Decision: the Wi-Fi fan from the last join.** The radio is on only for a
scan, a join or a sync, so "joined" is the last join's answer for the
network remembered, not a live link. A sync's own join does not change it.

**Decision: no per-minute refresh.** The tab showed the time without a
refresh of its own each minute (only Clock's face has one); the bar keeps
that, so leaving the launcher open costs no refreshes.

**Pixel drawing for the small icons.** The tank, its question mark and
bolt, and the fan are drawn in 1 px cells (`fill()` of 1 x 1), not with the
anti-aliased shapes, so Mono and Gray4 draw them alike and crisp at their
size.

## 2026-12-26: A web page fetched to the card over serial (branch `opus/eng-545-https-fetch-to-card`)

The first step toward a small text browser on the device, in the spirit of
Lynx, with no proxy: `web fetch <url>` gets one page over HTTPS and writes
it to `/pxos/web/` on the card ([web.md](web.md)). The owner's case is
reading an aggregator and the articles it links, and keeping pages to read
later so the radio is not on for every reading. No screen yet; later steps
read the file.

**Decision: real certificate checks, with Mozilla's roots in the firmware.**
No option to skip the check. The roots go in as ESP-IDF's certificate
bundle (each root's subject and key, 52 KB for 113 roots), checked by the
framework's own `esp_crt_bundle`. The Arduino core's bundle script writes
a format ESP-IDF 5.5 no longer reads, so the project has its own
generator, checked byte for byte against ESP-IDF 5.5.5's.

**Decision: gzip asked for, inflated after the whole body arrives.** A
text page compresses three to five times, and the radio's time is the
cost to save. The body goes to PSRAM (at most 2 MiB) and is inflated
there with the EPUB inflater, which wants the output size up front: gzip's
trailer gives it. Streaming the inflate would save PSRAM nobody is short
of. `identity` stays as an option, so the device can measure the
difference.

**Decision: a task of its own for each fetch.** The Wi-Fi worker's 6 KB
stack is too small for a TLS handshake, and a task kept all day for a rare
fetch would hold 16 KB of internal RAM. The fetch's task is made, runs,
logs its heap low-water mark and stack depth, and ends.

**Decision: one user of the radio.** A fetch is refused while
Preferences > Wi-Fi scans or joins; a sync is refused while a fetch runs;
a panel job waits for a fetch to end (`WifiService::setHold()`); sleep
waits too. A fetch joins only when the radio is off, and turns it off only
when it joined.

**Decision: the file named from the URL asked for.** The same link always
maps to the same file, so a later "read it later" can find a page already
fetched without an index. Written as a temporary file and renamed, under
the card's lock.

**The flash it costs.** The TLS client (mbedTLS's SSL and X.509 code,
not linked before: sync's sealed sessions use only its crypto) and the
roots took the app from 2,104,928 to 2,328,576 bytes (+223,648), 74% of
app0's 3 MB. The roots are 52 KB of that; most of the rest is mbedTLS.
Book covers had already taken the app past the old 2 MB slot the same day
(`test_flash.py` and x4-pro-bringup.md cover what that means for a move
from the old layout).

## 2026-12-26: A fetched page in the Reader

The second step toward the text browser ([web.md](web.md#reading-a-page)):
`web open <name>` shows a page `web fetch` kept, in the Reader's page view,
its links underlined. The owner chose tapping a link's text directly, which
is the next step; this one lays out where each link is so a tap can find
it.

**Decision: a new HTML front end, not the EPUB parser widened.** A book's
chapter is XHTML and its reader (`book::XmlReader`) is not raw-text aware:
a `<` in a script breaks it. Web pages need raw text elements, void
elements, unclosed and misnested tags, the old entities written without
`;`, charsets declared in a header or a `<meta>`, and links kept. So
`src/web/html_page.cpp` has its own tokenizer and emits the same
`book::Chapter` blocks the EPUB parser does, using the book code's text
helpers (UTF-8, the entity table, the Windows-1252 table) and changing
none of it. The Reader's layout and drawing take the blocks as they are.

**Decision: the article by structure, three rules, no scoring.** `<main>`
if it holds a fifth of the text, else the dominant `<article>`, else the
body; inside it menus, asides, footers and forms are dropped; if that
loses three quarters of the text the page is read again whole. A
readability-style scorer would do better on messy pages and cost much
more code and time on the chip. The fallback is what keeps a link list
page (the owner's aggregator) a list: there the stories are the page,
not chrome around an article.

**Decision: a `<p>` or `<div>` inside a link does not end its block.** An
aggregator wraps a story's counts in a link around a paragraph; ending
the block there would split each story into two items.

**Decision: a sidecar beside each page, not an index.** `<page>.meta`
holds the URL asked for, the one redirects ended at (what relative links
resolve against), the `Content-Type` (its charset) and the `<title>`. One
small text file a page keeps the card the only record, survives a page
copied or deleted by hand, and gives the next step's list of kept pages
their titles without reading every page.

**Decision: a page is opened as the Reader's book, with no place kept.**
`ReaderData` gains a web flag; the book-only paths (`spineCount`,
chapter sizes, contents, saving the place) check it. The library lists
books only, and going to it closes the page. Keeping a page's place, and
listing pages, wait for the kept list the next step decides.

**Decision: 2 MiB, the fetch's cap, all the way through.** The EPUB
chapter cap of 1 MB guards against one enormous chapter among many; a page
is one chapter and already had to fit in 2 MiB of PSRAM to be fetched. So
any page a fetch kept opens, and a larger file fails with a message. Room
for the text is asked for before parsing, so a page that does not fit
says so and the device goes on.

**Charsets: what is decoded and what is not.** UTF-8, Windows-1252 (and
ISO-8859-1 and US-ASCII read as it, as browsers do) and ISO-8859-15. Any
other is read as UTF-8 and the log says so: the fonts have 215 glyphs, so
a Cyrillic or Japanese page would be boxes whatever the decoding.

**The flash it costs.** The app went from 2,477,488 to 2,502,496 bytes
(+25,008), 79.6% of app0's 3 MB: the HTML front end, its entity table,
the sidecar and the Reader's web paths.

## 2026-12-26: The Browser app

The third step toward the text browser ([browser.md](browser.md)): an app
of its own, with the pages kept on the card in two lists, Recent and
Saved, beside Bookmarks, an address typed with Go to…, and Back. The owner
chose a new app over growing the Reader ("this should be a new 'browser'
app of some kind"), Recent with pages falling out the back and an explicit
Save, both on the card, and Bookmarks with none shipped. Tapping a link is
the next step.

**Decision: the Reader's page code, not a copy.** The Browser keeps its
own `ReaderData` and `App::reader()` returns it while the Browser shows,
so the layout, the drawing, the turning and the links all run unchanged.
The Reader loses its web paths (`openWebPage` moved, the library's close
gone). Its preferences are the Reader's list under `ap-browser`, kept
apart, with full screen and side keys off and not offered: a page's taps
turn it, and the strips would only take room.

**Decision: one list, one kind of item.** Recent and Saved hold pages,
which open their copy at once without Wi-Fi; Bookmarks hold addresses,
which fetch. A row never needs a word saying which it is. Recent keeps 50:
enough for a few days' reading, a small file, and the oldest page's file
removed when it falls out unless Saved. The three are text files in
`/pxos/web/` beside the pages, so the card stays the only record, as the
sidecars made it.

**Decision: the lists picked in the title row, Go to… at the foot.** The
Reader's library picks its order the same way, and New sits at the foot in
Memos and Tasks. Save Page and Add Bookmark are in a Page menu, as
Record's items are in Memos, each swapped for its undoing when it applies.

**Decision: the status line over the foot, nothing else moves.** A fetch
draws a strip over the action bar's place: "Joining <network>…", then
"Loading <host>…", and Cancel. The page or list above stays put and can
still be used. The fetch itself is `main.cpp`'s, asked for by the App and
answered back, as Sync's and Drive's are.

**Decision: Cancel stops at the next step.** `WebFetchOptions::stopped` is
asked before each hop's connection and each read; the join's wait ends
through `net::setWaitHook`, as Sync's Stop does. A cancelled fetch says
nothing.

**Decision: the radio kept on for 3 minutes.** A Browser fetch that turns
the radio on leaves it on (`WebService::start(..., keepRadio)`), and
`main.cpp` turns it off 3 minutes after the last fetch, at once when the
Browser is left or the device sleeps, and before Sync or Preferences >
Wi-Fi use it. Reading a list and then an article or two costs one join of
several seconds, not three. Three minutes is a guess for the device to
check against what the radio costs.

**The launcher.** Browser sorts first, so every cell moved one place. The
host tests tap icons by name; the scenarios' taps were moved by a script
that read which app each meant from the `press app=` or `open app=` line
after it. Turned with the keyboard's strip open, the thirteenth app now
goes to a second page.

**The flash it costs.** 2,535,846 bytes against `main`'s 2,514,398 built
the same way (+21,448), 80.6% of app0's 3 MB: the app, its lists, Cancel
and the radio kept on.

## 2026-12-26: Links in the Browser

The Browser's pages now follow their links, as the owner asked ("tap
directly"), which finishes the browser's first version: a list page, a
tap on a story, the article, Back.

**Decision: a link takes a tap within 20 px of its text.** The boxes are
the ones the underline is drawn from (`reader_links.h`), as tall as the
line. A tap in one follows its link. Failing that, the nearest box within
20 px takes it, about half a fingertip at the panel's 220 dpi, so a
finger a little off still finds the link, and between two the nearer
wins. How well 20 px suits a finger is for the device to say.

**Decision: away from links, the thirds rule stays, and flicks turn.** A
tap that reaches no link turns the page as before: in the left third it
goes back, elsewhere it goes on. On an article that is most of the page.
On a list of links nearly every line is a link, so taps follow links, and
the page turns by flicks (up or left the next, down or right the one
before) and the side buttons. A flick is read when the finger lifts, by
the content flick's rules (`flick.h`), so a tap is taken on lift, or once
it has kept still for 200 ms. The Browser's page joins the screens where
content flicks, which until now were only those with a scroll bar
(`contentFlicksHere()`). Across flicks are the Browser's alone. The Reader's
book pages are left as they are.

**Decision: a kept page opens from its link, with Reload.** A link whose
address Saved or Recent holds opens that copy at once, at its place, with
no Wi-Fi, which is the read-it-later part of the owner's ask: a page read
once costs nothing again. Reload in the Page menu fetches it again and
opens it at the place it was read to. Any other link is fetched like an
address, the page staying up under the status line until the new one
opens, on the history.

**Decision: Save in the title row as well as the menu.** The owner asked
for "an affordance for explicitly saving". Save Page in the Page menu met
it, but out of sight. A ribbon now sits in the title row, between the
title and the place, outlined, filled once the page is Saved, and a tap
toggles it. It sits at a fixed point, left of the room the place keeps,
so it does not move as the page's number grows. The title gives up 28 px
for it.

**The flash it costs.** 2,537,306 bytes, +1,460 over the Browser app, and
+22,908 over `main`, 80.7% of app0's 3 MB.

**`draw_bench.sh` links again.** Its source list had fallen behind (the
covers, the pictures, the sleep screen and the web page code), so it no
longer linked. It now lists them and builds the picture codecs as the
host tests do.

## 2026-12-26: Reader is now Books

With web pages in the Browser, the Reader is the books app only, and the
owner renamed it: "yes, rename Reader to Books". The launcher's label,
the app's title and its alerts' title say Books, in PxOS and in WxOS,
and so do the docs where they mean the app.

**Decision: the label changes, the code's names stay.** `AppId::Reader`,
`app_reader*.cpp`, `ReaderData`, the screen names (`screen=reader:...`),
the log lines (`ui: reader ...`), the scenarios' and renders' names, and
everything stored (`as-reader`, `ap-reader`, the launcher's `app-reader`
category, `reader-places.bin`, `reader-titles.bin`, the covers' cache) keep
"reader". A device keeps its books' places, its preferences and the
app's category, and the serial log reads as it did. Lines that print the
app's label say Books (`ui: press app=Books`, `ui: open app=Books`), as
they say every app's label. `dev open` takes an app's key as well as
its label and title, so `dev open reader` still opens it.

**The launcher.** Books sorts first, before Browser, so Browser through
Prefs each moved one cell on, and Sync, Tasks and Timer stayed. The
scenarios' taps were moved by a script that took the taps the Browser's
move had changed, read which app each meant from its cell, and moved it
to that app's new cell; the turned ones were moved by hand. The host
tests tap by name. The web page notice for a page cut short says "longer
than the Browser takes".

## 2026-12-26: No touch places on the keyboard in the log

The log hid the characters keys typed (`ui: kb key=*`) but not where each
tap landed (`ui: tap seq=N x=X y=Y`, the release's `last=X,Y`), and on the
keyboard a place is a key: a log saved while a Wi-Fi password was typed
held the password. Such a touch now logs `kb=1` in place of its places,
keeping its sequence number and time ([serial-log.md](serial-log.md#what-is-not-in-it)).

**Decision: the keyboard's place while it is open, for every field.**
`App::touchOnKeyboard()` is true when the keyboard is open and the point
is in its place: upright from its rule down, across the whole width;
turned, the strip's keys out to the screen's edge. Both include the black
border beside the keys, since a tap there reaches the edge key. Every
field, not only a password, as `kb key=*` is for every field. It does not
ask whether a key was hit, or what is open over the keyboard: hiding a
touch that typed nothing costs only that touch's place. A release is
hidden when its press was, or when it lifts on the keyboard. Developer
mode's `dev tap`, `hold`, `down`, `flick`, `move` and `up` answers follow
the same rule, the Sync session's ignored taps too, and WxOS's
`wx: contact` line. A touch's place stays everywhere else, and in the
`ui: contact` lines of a flick on a list, which start above the keyboard
(`scrollBottom()` is its rule).

**Limit.** The decision reads the App's state when the touch is read, before
the inputs queued ahead of it apply. A tap that lands on a key while an
earlier queued tap is still to open the keyboard (behind a launcher icon's
second step, `hasPendingStep()`) logs its place. The keyboard is not on
the screen yet then, so it is believed rare.

## 2026-12-27: Covers off the UI's loop

The library made its covers on the App's tick, up to 1.5 s of them a
pass, and the device measured 0.34 to 1.25 s a cover, about 5.2 s for a
first page of nine, with no touch served meanwhile
([hardware-journal.md](hardware-journal.md)). They are made on a worker
now ([reader.md](reader.md#made-off-the-uis-loop)).

**Decision: a worker task, not one cover a pass.** One cover a pass would
still hold a touch for up to 1.25 s. The decoders cannot be sliced finer
without changing them, and their state is on the heap already, so the
job moves whole to a task on core 0, the shape of the web fetch's worker:
the App hands out one job and takes back the result, the worker touches
nothing of the App's. The card needs nothing new: every `book::Books` call
takes the card's lock, as the card copy's worker's files do, and each
cache file is one call. What did need changing was two tables in the book
code built the first time they were used (inflate's fixed code, the zip's
CRC table); with two tasks inflating, one could read a table the other
was rebuilding (`build()` clears it first). They are built before `main()`.

**Decision: one refresh a page.** A fast refresh is about half a second
and flashes, so the page is drawn once, when none of its covers is left
to make. The pictures wait for the slowest of the page, at most some
seconds the first time a library shows, and a refresh the person causes
meanwhile shows those that are in. Drawing after a quiet moment, or every
few covers, would show the first ones sooner at the cost of more flashes;
that is for the device to judge.

**Decision: the sleep screen's cover on the same worker.** It was made on
the tick just after a book opened: two pictures at 480 x 800, likely the
longest of all, as the book's first page wanted touches. It is one more
kind of job, after the library's.

**Limit.** The worker's stack is 16 KB of internal RAM while covers are
being made (half a second after the last), beside the web fetch's when
both run. The pictures in a book's text (`readerPictureTick()`) are still
made on the UI's loop.

## 2026-12-27: Pictures in the text off the UI's loop

The pictures in a book's text were made on the App's tick, as many of the
page's as fit in 1.5 s (at least one), so a large JPEG held the page turn
and every touch for a second or two. They are made on the covers' worker
now ([reader.md](reader.md#on-the-covers-worker)), a job of its own kind.

**Decision: the covers' worker, not a second task.** The job is the
covers' in shape (read a picture from a book, decode it at a size, write a
BMP to the cache), the worker's yield, cancel and lifetime fit it as they
are, and one worker decodes one picture at a time, so the memory a decode
takes (the file, up to 2 MB, and the decoder's state) is held once and a
second 16 KB stack is never needed. A cover and a picture in the text are
never wanted at once but for the sleep screen's cover, which waits for the
page's pictures, as it waits for the library's covers. No reason for a
second task was found.

**Decision: the worker reads one ZIP entry through a Source of its own.**
The App's `book::Book` reads chapters as pages turn, so the worker cannot
share it; opening the book whole on the worker, as a cover does, would read
its directory and package again for every picture. The App finds the
picture's entry in the directory it holds and hands out the entry; the
worker opens the book's file again and reads that one entry
(`book::extractEntry()`, what `Zip::extract()` did, now shared by both).
The entry's local header is checked as before, so a book changed on the
card since reads as damaged, not as another file's bytes.

**Decision: the page drawn once, with a 1.5 s budget kept.** As the
covers, the page is drawn when none of its pictures is left to make, so a
page of several flashes once. The old budget stays, now in waiting time: a
page whose pictures take longer than 1.5 s from the first handed out is
drawn with those that are in, and again when the rest come. A picture that
cannot be made changes the page too (its alt text in its frame), so it
counts as one that came in.

**Limit.** The picture's view (a tap) is still made on the UI's loop, two
decodes at the screen's size; the person asked for it and nothing else is
on screen, but no touch is served for that second either. A job that
finishes just after the page is turned to its picture's page shows it
with one more refresh, not in the turn's own: the page is drawn before the
next tick takes the job in. Timing, stack and refresh counts on the device
are not measured yet.
