#!/bin/sh
# Copy the built images to dist/ with their flash offsets and SHA-256 sums.
# Reads files only. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

BUILD=.pio/build/x4pro
TOOLS=.pio-core/packages/framework-arduinoespressif32/tools
OUT=dist
rm -rf "$OUT"
mkdir -p "$OUT"

cp "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" \
   "$BUILD/firmware.factory.bin" "$BUILD/firmware.elf" "$OUT/"
cp "$TOOLS/partitions/boot_app0.bin" "$OUT/"

# An incremental build can leave firmware.factory.bin from an older
# partitions.bin or firmware.bin. Refuse to package a stale merged image.
F="$OUT/firmware.factory.bin"
region() { dd if="$F" bs=4096 skip=$(($1 / 4096)) count=$(( ($2 + 4095) / 4096 )) 2>/dev/null | head -c "$2"; }
for part in "0x8000 partitions.bin" "0xe000 boot_app0.bin" "0x10000 firmware.bin" "0x0 bootloader.bin"; do
  set -- $part
  if ! region "$1" "$(wc -c < "$OUT/$2")" | cmp -s - "$OUT/$2"; then
    echo "firmware.factory.bin is stale ($2 at $1 differs). Run: rm -rf .pio/build && ./scripts/build.sh" >&2
    exit 1
  fi
done

# otadata sector that boots app1 (ota_1) on the X4 Pro as found on
# 2026-11-29: stock entry seq 1 in the first sector, second sector erased.
# Written to 0xf000 only, so the stock entry at 0xe000 is never rewritten.
PY=.pio-core/penv/bin/python
"$PY" -I scripts/test_make_otadata.py -q > /dev/null

# Probe host tests; also renders each probe screen as a portrait PNG.
./scripts/host_test.sh "$OUT/screens" > "$OUT/host-tests.txt"
"$PY" -I scripts/make_otadata.py --target ota_1 --assume-active 0:1 \
  -o "$OUT/otadata-ota1-sector1.bin" > "$OUT/otadata-ota1.txt"

{
  echo "x4-pro-organizer firmware: the organizer (launcher and Preferences), env x4pro"
  echo "build id:      $(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' "$BUILD/generated/x4_build_id.h") (shown on the launcher and in the boot line)"
  echo "source commit: $(git rev-parse HEAD)$(git diff --quiet HEAD -- . ':!dist' || echo ' (dirty)')"
  echo "freeink-sdk:   $(sed -n 's/^- Commit: `\([0-9a-f]*\)`.*/\1/p' third_party/freeink-sdk/VENDORED.md) (vendored)"
  echo "chip: esp32s3, flash 16MB, mode dio"
  echo "host tests: $(tail -n 1 "$OUT/host-tests.txt")"
  echo
  echo "To flash (keeps the stock bootloader, table, NVS, and stock app0):"
  echo "0x7f0000  firmware.bin               (app1 / ota_1)"
  echo "0xf000    otadata-ota1-sector1.bin   (second otadata sector: boots ota_1)"
  echo
  echo "otadata generator output:"
  sed 's/^/  /' "$OUT/otadata-ota1.txt" | grep -v '^  write:'
  echo
  echo "Not for this device. Each one overwrites the stock app0 selection or image:"
  echo "0x0       bootloader.bin"
  echo "0x8000    partitions.bin"
  echo "0xe000    boot_app0.bin   (otadata: boots ota_0)"
  echo "0x0       firmware.factory.bin  (bootloader, table, boot_app0, firmware at 0x10000)"
  echo
  echo "partition table in partitions.bin:"
  .pio-core/penv/bin/python "$TOOLS/gen_esp32part.py" "$OUT/partitions.bin" 2>/dev/null
} > "$OUT/MANIFEST.txt"

(cd "$OUT" && shasum -a 256 bootloader.bin partitions.bin boot_app0.bin firmware.bin \
  otadata-ota1-sector1.bin firmware.factory.bin firmware.elf > SHA256SUMS)
cat "$OUT/MANIFEST.txt" "$OUT/SHA256SUMS"
