#!/bin/sh
# Build the storage and clock probe (env x4pro-storage-probe, src/storage_probe/)
# and copy its app image to dist/storage-probe/ with its flash offset and
# SHA-256. Run ./scripts/build.sh first: it sets up .venv/ and the shared
# toolchain, and it replaces dist/. See docs/storage-probe.md.
# Never flashes or opens a serial port.
set -eu
cd "$(dirname "$0")/.."

if [ ! -x .venv/bin/pio ]; then
  echo "No .venv/bin/pio. Run ./scripts/build.sh first." >&2
  exit 1
fi
# In a worktree, use the main checkout's toolchain, as build.sh does.
if [ -L .pio-core ]; then
  PLATFORMIO_CORE_DIR=$(cd .pio-core && pwd -P)
  export PLATFORMIO_CORE_DIR
fi

BUILD=.pio/build-storage-probe
PLATFORMIO_BUILD_DIR=$BUILD .venv/bin/pio run -e x4pro-storage-probe

OUT=dist/storage-probe
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$BUILD/x4pro-storage-probe/firmware.bin" "$BUILD/x4pro-storage-probe/firmware.elf" "$OUT/"
{
  echo "x4-pro-organizer: the storage and clock probe, env x4pro-storage-probe"
  echo "build id:      $(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' \
    "$BUILD/x4pro-storage-probe/generated/x4_build_id.h") (in the boot line and on the screen)"
  echo "source commit: $(git rev-parse HEAD)$(git diff --quiet HEAD -- . ':!dist' || echo ' (dirty)')"
  echo "freeink-sdk:   $(sed -n 's/^- Commit: `\([0-9a-f]*\)`.*/\1/p' third_party/freeink-sdk/VENDORED.md) (vendored)"
  echo
  echo "For the organizer's layout (partitions.csv). To flash, into app1, beside the"
  echo "organizer in app0, with dist/ from ./scripts/build.sh:"
  echo "0x210000  firmware.bin                      (app1 / ota_1)"
  echo "0xf000    ../otadata-ota1-sector1.bin       (second otadata sector: boots app1)"
  echo
  echo "What the probe itself writes, when its tests run:"
  echo "littlefs          nothing on this layout: its scratch area was the OEM layout's app0"
  echo "                  (0x1f0000-0x7effff), and it refuses it here (scratch=refused)"
  echo "NVS               namespace sprobe (crash test counter, clock reset check)"
  echo "microSD           /x4-pro-organizer/probe/ only; never formatted"
  echo
  echo "To go back to the organizer, still in app0: 0xe000 ../otadata-ota0.bin (both sectors)."
} > "$OUT/MANIFEST.txt"
(cd "$OUT" && shasum -a 256 firmware.bin firmware.elf > SHA256SUMS)
cat "$OUT/MANIFEST.txt" "$OUT/SHA256SUMS"
