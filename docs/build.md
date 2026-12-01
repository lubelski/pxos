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

`package.sh` copies the images to `dist/` and writes `dist/MANIFEST.txt`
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
partition. It runs `scripts/test_make_otadata.py` first, checks every
partition's offset and size in the built `partitions.bin` against the ones
the manifest names, and fails if the app is larger than its 2 MB slot.

`package.sh` also runs the host tests (`scripts/host_test.sh`): the touch
probe's and the organizer shell's. They need the system C++ compiler (Apple
clang here), and write `dist/host-tests.txt` and the rendered screens in
`dist/screens/`: the probe's, and each organizer screen in both render modes
(`ui-mono-*.png`, `ui-gray4-*.png`). To run them alone:
`./scripts/host_test.sh [png-dir]`.

`package.sh` also checks that `firmware.factory.bin` contains the current
bootloader, partition table, otadata, and app, and fails if not. An
incremental build that changes only `partitions.csv` leaves the merged image
stale. Build images for a device from a clean tree:
`rm -rf .pio/build && ./scripts/build.sh`.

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

The refresh and tap probe, which times windowed refreshes and counts lost
taps, is env `x4pro-refresh-probe`. After `build.sh`,
`./scripts/build_refresh_probe.sh` builds it and writes its `firmware.bin`
for `app1` (0x210000) to `dist/refresh-probe/`. See
[refresh-probe.md](refresh-probe.md).

The storage and clock probe, which times record files on littlefs and the
card, tests saves under resets and checks the clock chip, is env
`x4pro-storage-probe`. After `build.sh`, `./scripts/build_storage_probe.sh`
builds it and writes its `firmware.bin` for `app1` (0x210000) to
`dist/storage-probe/`. See [storage-probe.md](storage-probe.md).

## Fonts

The UI's text is the project's own Palm-like pixel fonts, glyph grids in
`fonts/palm3x/` compiled into `src/ui/palm3x_fonts.h` and
`src/ui/palm3x_fonts.cpp`, which are committed. After editing a grid, run:

```sh
./scripts/generate_palm3x_fonts.sh
```

It builds `tools/palm3x/fontc.cpp` with the system C++ compiler and
downloads nothing. The host tests check that the committed files are
current. See [fonts.md](fonts.md).

Inter 4.1 (SIL Open Font License 1.1), which the UI drew until
2026-12-01, is still rasterized ahead of time into `src/ui/fonts.h` and
`src/ui/fonts.cpp`, unused, until it is removed. To change a face or size,
edit the lists in `tools/fontgen.cpp` and run:

```sh
./scripts/generate_fonts.sh
```

It downloads the pinned Inter and FreeType 2.13.3 releases once into
`.pio/fonts/`, checks their SHA-256, builds the parts of FreeType that
`tools/fontgen-ftmodule.h` lists with the system C compiler, builds
`tools/fontgen.cpp` (which also uses the vendored
`third_party/stb/stb_truetype.h`), and rewrites the two files. The same
inputs give the same files, byte for byte. Building the firmware or the
simulator does not need it.

FreeType makes only the launcher label fonts whose rendering is Hinted (see
"Launcher label text" in [launcher.md](launcher.md)). It runs on the host,
under the FreeType License, and none of its code goes into the firmware.
The FreeType tarball's SHA-256 was taken from the GNU Savannah download and
matched the SourceForge mirror's copy; its GPG signature was not checked.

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
