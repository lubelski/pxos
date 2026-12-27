# Building

All tools live inside the repository, so a build changes nothing in your
home directory.

| What | Where | Pinned by |
|---|---|---|
| Python 3.11 venv | `.venv/` | `PYTHON` (defaults to `python3.11` on PATH) |
| PlatformIO Core 6.1.19 | `.venv/` | `requirements.txt` |
| pioarduino platform 55.03.311 | `.pio-core/` | `platformio.ini` URL |
| FreeInk SDK, four libraries | `third_party/freeink-sdk/` (vendored) | commit in `third_party/freeink-sdk/VENDORED.md` |

The platform release pulls Arduino-ESP32 3.3.11, ESP-IDF libs 5.5.5,
xtensa-esp-elf GCC 14.2.0, and esptool 5.3.0. PlatformIO 6.1.19 is the oldest
Core that platform accepts.

## Build

```sh
./scripts/build.sh
```

`build.sh` creates `.venv/` on first run, compiles the `x4pro` env (the
organizer, `src/main.cpp` and `src/ui/`), and runs `scripts/package.sh`. The first run downloads the toolchain into `.pio-core/`
(about 5.4 GB once unpacked).

`package.sh` checks the stack frames of the Reader's code in the built
image (`scripts/stack_frames.py`, [reader.md](reader.md#limits-and-memory))
and stops when one takes more than 1 KB, or when one's frame cannot be
read. It also stops when the deepest chain of calls the image shows from
the UI task's start (`--path loopTask`) takes more than 12 KB of that
task's 16 KB stack. It copies the images to `dist/` and writes `dist/MANIFEST.txt`
(the build id, flash offsets, source and SDK commits, decoded partition
table) and `dist/SHA256SUMS`.

`package.sh` first checks that the build is of the tree as it is now: the
id in `.pio/build/x4pro/generated/x4_build_id.h` must equal what
`scripts/build_id.sh` prints. If it does not, after a pull or a merge with
no rebuild, or an edit since the build, it stops before touching `dist/`
and says to run `./scripts/build.sh`. Without this, the manifest would name
the new commit beside the old build's images.
`scripts/check_build_is_current.sh` does the check, and
`scripts/test_check_build_is_current.sh`, run by `sim_test.sh`, tests it.

## The build id

Each firmware build carries an id from git, `b<commit count> <short hash>`,
with `+` after the hash when tracked files differed from `HEAD`, for example
`b58 0dde9f2`. `scripts/build_id.sh` prints it. PlatformIO runs
`scripts/pio_build_id.py` before every build (`extra_scripts` in
`platformio.ini`), which writes it to `.pio/build/<env>/generated/x4_build_id.h`
for `src/main.cpp`. The header is rewritten only when the id changes. The
launcher draws the id beside the battery, the boot line logs it
(`build="..."`), and `MANIFEST.txt` records it. The simulator includes
`sim/include/x4_build_id.h` instead, a fixed `sim`, so its screens do not
change from commit to commit.

`package.sh` also writes the images the move to the organizer's layout
needs (`partitions.csv`, and "Moving to the organizer's layout" in
`docs/x4-pro-bringup.md`): `dist/otadata-ota0.bin`, both otadata sectors,
booting `app0`; `dist/otadata-ota1-sector1.bin`, the second sector alone,
booting `app1`, for a probe build there; and
`dist/erased-app1-and-data.bin`, 0xFF bytes for `app1` and the data
partition. `dist/partitions-2mb-slots.bin` is the layout before
2026-12-09, which `flash.sh --repartition` moves a device from. It runs `scripts/test_make_otadata.py` first, checks every
partition's offset and size in the built `partitions.bin` against the ones
the manifest names, and fails if the app is larger than its 3 MB slot.
It warns, and goes on, once the app passes 92% of the slot (see "Room in
the app slot" below).

`package.sh` also runs `scripts/test_flash.py`: `flash.sh` from a copy,
with a stand-in for esptool that keeps the flash in a file, and the images
just built. Its output is `dist/flash-tests.txt`.

`package.sh` also runs the host tests (`scripts/host_test.sh`): the touch
probe's and the organizer shell's. They need the system C++ compiler (Apple
clang here), and write `dist/host-tests.txt` and the rendered screens in
`dist/screens/`: the probe's, and each organizer screen in both render modes
(`ui-mono-*.png`, `ui-gray4-*.png`). To run them alone:
`./scripts/host_test.sh [png-dir]`. They compile in parallel, one job a
core (`HOST_TEST_JOBS` sets how many), and then run side by side.

`package.sh` also checks that `firmware.factory.bin` contains the current
bootloader, partition table, otadata, and app, and fails if not. An
incremental build that changes only `partitions.csv` leaves the merged image
stale. Build images for a device from a clean tree:
`rm -rf .pio/build && ./scripts/build.sh`.

## Room in the app slot

The organizer runs from `app0`, 3 MB (`partitions.csv`). `MANIFEST.txt`
gives the app's size (`app: N bytes of app0's 3145728`). `package.sh`
stops when the app is larger than the slot, and warns, without stopping,
once it passes 92% of it: about 246 KB left, roughly six apps at 40 KB
each. Until 2026-12-09 the slot was 2 MB, which the app had filled to 85%
(1,787,000 bytes). On 2026-12-26 the Reader's picture decoders took it
past the old slot's 2 MB, which matters only to a device still on that
layout ([x4-pro-bringup.md](x4-pro-bringup.md#if-it-is-cut-off)), and the
web fetch's TLS client and root certificates ([web.md](web.md)) from
2,104,928 to 2,328,576 bytes.

On 2026-12-27 three changes took back 154,112 bytes (2,571,968 to
2,417,856): ESP-IDF's own copy of Mozilla's roots, which the web fetch
never read, is no longer linked (68,992; [web.md](web.md#certificates));
the RMT driver for the devkit's colour LED, which the X4 Pro does not
have, is left out with `ESP32_ARDUINO_NO_RGB_BUILTIN` (23,408, and 4 KB of
IRAM); and the three sleep pictures are stored deflated (61,712;
[power.md](power.md#the-sleep-screen)).

`.pio/build/x4pro/firmware.map` says where the bytes go, and
`.pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm
--size-sort -r -C -S .pio/build/x4pro/firmware.elf` lists the largest
symbols. In the map, string literals merged across files are listed once
at their merged size and then again, at the same address, at each file's
own size, so a plain sum counts them twice.

The firmware builds without C++ exceptions (`-fno-exceptions` in
`platformio.ini`): nothing in it catches one, and their unwind tables and
handlers took about 130 KB. Out of memory, which threw `std::bad_alloc`
into nothing and ended in `std::terminate`, is now a logged abort
(`ui: out_of_memory`, [storage.md](storage.md)). The host tests and the
simulator still build with exceptions. Turning them off changes stack
frames a little (`runDeviceSync`'s went from 1,728 to 1,856 bytes).

## The Drive image

`build.sh` builds two images: the organizer (env `x4pro`, `app0`) and the
Drive image (env `x4pro-drive`, `app1`), which shares the card with a
computer as a USB drive ([drive.md](drive.md)). `package.sh` copies the
Drive image to `dist/drive/`, stops when it is larger than `app1` or
lacks its id at `0x120`, and gives its size in `MANIFEST.txt` (`drive: N
bytes of app1's 1048576`). The organizer links nothing of TinyUSB: its
`build_src_filter` leaves out `src/drive_image/` and
`src/drive/usb_drive.cpp`. `flash.sh` writes both, and otadata.

## Other builds

The organizer draws in 1-bit (Mono) by default. To build it in the panel's 4
gray levels, which have not been tried on the device:

```sh
PLATFORMIO_BUILD_FLAGS=-DX4_UI_RENDER_GRAY=1 PLATFORMIO_BUILD_DIR=.pio/build-gray \
  .venv/bin/pio run -e x4pro
```

Two flags change how the organizer refreshes (see "Refresh and taps" in
[memos.md](memos.md#refresh-and-taps)). `X4_UI_ASYNC_REFRESH` is on by
default: refreshes run in the background and touch is read meanwhile, so
taps made then are queued and drawn; `-DX4_UI_ASYNC_REFRESH=0` makes every
refresh block. `-DX4_UI_LINE_REFRESH_WINDOW=1`, off by default and not
tried on the device, shows a keypress on one line with a windowed refresh
of that line. Pass them as `PLATFORMIO_BUILD_FLAGS` with their own
`PLATFORMIO_BUILD_DIR`, as for Gray4.

The portrait touch probe, for bring-up on another unit, is its own env:

```sh
PLATFORMIO_BUILD_DIR=.pio/build-probe .venv/bin/pio run -e x4pro-probe
```

In a worktree, set `PLATFORMIO_CORE_DIR` to the main checkout's `.pio-core`
first, as `build.sh` does. Neither command packages images into `dist/`.

A probe flashed to `app1` (1 MB) takes the Drive image's place until the
next `flash.sh`.

The refresh and tap probe, which times windowed refreshes and counts lost
taps, is env `x4pro-refresh-probe`. After `build.sh`,
`./scripts/build_refresh_probe.sh` builds it and writes its `firmware.bin`
for `app1` (0x310000) to `dist/refresh-probe/`. See
[refresh-probe.md](refresh-probe.md).

The storage and clock probe, which times record files on littlefs and the
card, tests saves under resets and checks the clock chip, is env
`x4pro-storage-probe`. After `build.sh`, `./scripts/build_storage_probe.sh`
builds it and writes its `firmware.bin` for `app1` (0x310000) to
`dist/storage-probe/`. See [storage-probe.md](storage-probe.md).

## Fonts

The UI's text is the project's own pixel fonts, glyph grids in
`fonts/classic/`, `fonts/thin/` and `fonts/digits/` compiled into
`src/ui/font_data.h` and `src/ui/font_data_<set>.cpp`, which are
committed. After editing a grid, run:

```sh
./scripts/generate_fonts.sh
```

It builds `tools/fonts/fontc.cpp` with the system C++ compiler and
downloads nothing. The host tests check that the committed files are
current. See [fonts.md](fonts.md).

## Worktrees share one toolchain

In a git worktree, `build.sh` uses the main checkout's `.pio-core/` instead of
downloading a second copy. It finds the main checkout through
`git rev-parse --git-common-dir`, so nothing is written outside the
repository. It creates the main checkout's `.pio-core/` if needed, links it
into the worktree as `.pio-core` (ignored by git), and sets
`PLATFORMIO_CORE_DIR` to the real path for PlatformIO. Every `.pio-core/` path
in the scripts and these docs works the same in a worktree.

Run from the main checkout, `build.sh` uses `.pio-core/` there, as set by
`core_dir` in `platformio.ini`. A worktree that already has its own
`.pio-core/` folder, from before this change, keeps using it; delete that
folder to switch to the shared one. Each worktree still has its own small
`.venv/` and its own `.pio/` build output.

## The vendored FreeInk SDK

The FreeInk SDK is vendored, not a submodule. `third_party/freeink-sdk/` holds
the four libraries the firmware links (`BoardConfig`, `XteinkDetect`,
`InputManager`, `FreeInkDisplay`) plus the SDK's `LICENSE` and `NOTICE`, copied
unchanged at one upstream commit. `VENDORED.md` there records the upstream
URL, the commit, the exact paths copied, and any local patches. The
simulator uses only `BoardConfig`'s headers. The SDK's own `test/` folders and
its other libraries are not copied.

`InputManager.cpp` includes `<Logging.h>` only for touch controllers this
firmware does not build (the TMA525C, the Eego A4's GSLX680, and GT911 with
`FREEINK_GT911_INT_WAKE`). For the X4 Pro none of those are on, so no
`Logging.h` is needed.

To move to another upstream commit:

```sh
./scripts/update-vendored-freeink-sdk.sh COMMIT
git diff --stat third_party/freeink-sdk
```

The script fetches upstream at `COMMIT` into a temporary folder, replaces the
vendored paths, and rewrites `VENDORED.md`. It refuses to run while
`VENDORED.md` lists local patches, so an update never drops one silently. Run
the build and the simulator after an update, and commit the result.

## Simulator

`./scripts/sim_test.sh` builds the headless host simulator with the system
C++ compiler and runs its scripted cases. It needs no PlatformIO. `build.sh`
replaces `dist/`, so run it after `build.sh`. See
[simulator.md](simulator.md).

## Reproducibility

Two clean builds of the same commit give identical `bootloader.bin`,
`partitions.bin`, `boot_app0.bin`, and `otadata-ota1-sector1.bin`. `firmware.bin` differs in 66 bytes:
the build time string, the app ELF SHA-256 in the app descriptor, and the
image checksum and hash that cover them. Compare app builds with
`esptool image-info` or by code size, not by file hash.

PlatformIO's `build_cache_dir` is left off on purpose. With it on, a cache hit
skips the step that writes `firmware.factory.bin`.

## Check the images without a device

```sh
.pio-core/penv/bin/esptool --chip esp32s3 image-info dist/firmware.bin
.pio-core/penv/bin/esptool --chip esp32s3 image-info dist/bootloader.bin
```

Both should report `Chip ID: 9 (ESP32-S3)`, `Flash mode: DIO`,
`Flash size: 16MB`, and a valid checksum and hash.

To check an otadata image with ESP-IDF's own bootloader code, compiled for the
host (needs network and `cc`), give it the full 8 KB otadata:

```sh
scripts/verify_otadata_idf.sh OTADATA-8K.bin
```

Neither script flashes, erases, resets, or opens a serial port. Flashing is a
separate, manual step. See `docs/x4-pro-bringup.md`.
