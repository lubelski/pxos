# Building

All tools live inside the repository, so a build changes nothing in your
home directory.

| What | Where | Pinned by |
|---|---|---|
| Python 3.11 venv | `.venv/` | `PYTHON` (defaults to `python3.11` on PATH) |
| PlatformIO Core 6.1.19 | `.venv/` | `requirements.txt` |
| pioarduino platform 55.03.311 | `.pio-core/` | `platformio.ini` URL |
| FreeInk SDK | `third_party/freeink-sdk/` | submodule commit |

The platform release pulls Arduino-ESP32 3.3.11, ESP-IDF libs 5.5.5,
xtensa-esp-elf GCC 14.2.0, and esptool 5.3.0. PlatformIO 6.1.19 is the oldest
Core that platform accepts.

## Build

```sh
git submodule update --init third_party/freeink-sdk
./scripts/build.sh
```

`build.sh` creates `.venv/` on first run, compiles the `x4pro` env, and runs
`scripts/package.sh`. The first run downloads about 1 GB into `.pio-core/`.

`package.sh` copies the images to `dist/` and writes `dist/MANIFEST.txt`
(flash offsets, source and SDK commits, decoded partition table) and
`dist/SHA256SUMS`.

`package.sh` also runs `scripts/test_make_otadata.py` and writes
`dist/otadata-ota1-sector1.bin`, the otadata sector that makes the stock
bootloader boot `app1`. See "The otadata sector" in `docs/x4-pro-bringup.md`.

`package.sh` also runs the probe's host tests (`scripts/host_test.sh`), which
need the system C++ compiler (Apple clang here). They write
`dist/host-tests.txt` and the rendered probe screens in `dist/screens/`. To run
them alone: `./scripts/host_test.sh [png-dir]`.

`package.sh` also checks that `firmware.factory.bin` contains the current
bootloader, partition table, otadata, and app, and fails if not. An
incremental build that changes only `partitions.csv` leaves the merged image
stale. Build images for a device from a clean tree:
`rm -rf .pio/build && ./scripts/build.sh`.

Only the SDK submodule itself is needed. Its nested `lucide` icon submodule is
not used and does not need to be initialized.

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
