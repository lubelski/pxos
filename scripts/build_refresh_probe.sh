#!/bin/sh
# Build the refresh and tap probe (env x4pro-refresh-probe, src/refresh_probe/)
# and copy its app image to dist/refresh-probe/ with its flash offset and
# SHA-256. Run ./scripts/build.sh first: it sets up .venv/ and the shared
# toolchain, and it replaces dist/. See docs/refresh-probe.md.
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

BUILD=.pio/build-refresh-probe
PLATFORMIO_BUILD_DIR=$BUILD .venv/bin/pio run -e x4pro-refresh-probe

OUT=dist/refresh-probe
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$BUILD/x4pro-refresh-probe/firmware.bin" "$BUILD/x4pro-refresh-probe/firmware.elf" "$OUT/"
{
  echo "x4-pro-organizer: the refresh and tap probe, env x4pro-refresh-probe"
  echo "build id:      $(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' \
    "$BUILD/x4pro-refresh-probe/generated/x4_build_id.h") (in the boot line and on the menu)"
  echo "source commit: $(git rev-parse HEAD)$(git diff --quiet HEAD -- . ':!dist' || echo ' (dirty)')"
  echo "freeink-sdk:   $(sed -n 's/^- Commit: `\([0-9a-f]*\)`.*/\1/p' third_party/freeink-sdk/VENDORED.md) (vendored)"
  echo
  echo "For the organizer's layout (partitions.csv). To flash, into app1, beside the"
  echo "organizer in app0, with dist/ from ./scripts/build.sh:"
  echo "0x210000  firmware.bin                      (app1 / ota_1)"
  echo "0xf000    ../otadata-ota1-sector1.bin       (second otadata sector: boots app1)"
  echo
  echo "To go back to the organizer, still in app0: 0xe000 ../otadata-ota0.bin (both sectors)."
} > "$OUT/MANIFEST.txt"
(cd "$OUT" && shasum -a 256 firmware.bin firmware.elf > SHA256SUMS)
cat "$OUT/MANIFEST.txt" "$OUT/SHA256SUMS"
