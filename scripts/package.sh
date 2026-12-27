#!/bin/sh
# Copy the built images, PxOS's (app0), the Drive image (app1,
# docs/drive.md) and WxOS's (app0 in PxOS's place, docs/wxos.md), to dist/
# with their flash offsets and SHA-256 sums,
# and make the otadata and erase images the flashing procedure writes
# (docs/x4-pro-bringup.md, "Moving to the organizer's layout") and the old
# partition table scripts/flash.sh --repartition moves a device from.
# Reads files only. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

BUILD=.pio/build/x4pro
DRIVE_BUILD=.pio/build/x4pro-drive
WX_BUILD=.pio/build/x4pro-wx
TOOLS=.pio-core/packages/framework-arduinoespressif32/tools
OUT=dist

# The build must be of the tree as it is now. The manifest's source commit
# comes from git and its build id from the build, so a build from before a
# merge or an edit would otherwise be packaged under the new commit.
./scripts/check_build_is_current.sh "$BUILD/generated/x4_build_id.h"
./scripts/check_build_is_current.sh "$DRIVE_BUILD/generated/x4_build_id.h"
./scripts/check_build_is_current.sh "$WX_BUILD/generated/x4_build_id.h"

rm -rf "$OUT"
mkdir -p "$OUT"

cp "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" \
   "$BUILD/firmware.factory.bin" "$BUILD/firmware.elf" "$OUT/"
cp "$TOOLS/partitions/boot_app0.bin" "$OUT/"
mkdir -p "$OUT/drive"
cp "$DRIVE_BUILD/firmware.bin" "$DRIVE_BUILD/firmware.elf" "$OUT/drive/"
mkdir -p "$OUT/wx"
cp "$WX_BUILD/firmware.bin" "$WX_BUILD/firmware.elf" "$OUT/wx/"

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

PY=.pio-core/penv/bin/python

# The layout this package is for (partitions.csv). Every offset below is
# checked against the built table, so a table change cannot leave the
# manifest's addresses behind.
"$PY" "$TOOLS/gen_esp32part.py" "$OUT/partitions.bin" > "$OUT/partitions.txt" 2>/dev/null
field() { awk -F, -v n="$1" -v c="$2" '$1 == n { print $c }' "$OUT/partitions.txt"; }
want() {  # want NAME OFFSET SIZE
  if [ "$(field "$1" 4)" != "$2" ] || [ "$(field "$1" 5)" != "$3" ]; then
    echo "partitions.bin: $1 is at $(field "$1" 4) size $(field "$1" 5), expected $2 size $3" >&2
    exit 1
  fi
}
want nvs 0x9000 20K
want otadata 0xe000 8K
want app0 0x10000 3M
want app1 0x310000 1M
want data 0x410000 12112K
want coredump 0xfe4000 112K
# The layout before it, with two 2 MB app slots.
"$PY" -I "$TOOLS/gen_esp32part.py" -q scripts/partitions-2mb-slots.csv "$OUT/partitions-2mb-slots.bin"
APP_MAX=$((0x300000))
DRIVE_MAX=$((0x100000))
APP_BYTES=$(($(wc -c < "$OUT/firmware.bin")))
if [ "$APP_BYTES" -gt "$APP_MAX" ]; then
  echo "firmware.bin is $APP_BYTES bytes, more than app0's $APP_MAX" >&2
  exit 1
fi
# A warning, not a stop, once the app passes 92% of its slot (about 246 KB
# left, six apps' worth at roughly 40 KB each), so the room runs short in
# plain sight before a build fails.
APP_WARN=$((APP_MAX * 92 / 100))
if [ "$APP_BYTES" -gt "$APP_WARN" ]; then
  echo "warning: firmware.bin is $APP_BYTES bytes, $((APP_BYTES * 100 / APP_MAX))% of app0's $APP_MAX;" \
    "$((APP_MAX - APP_BYTES)) bytes left (docs/build.md, \"Room in the app slot\")" >&2
fi
# The Drive image fits app1 (1 MB), and carries its id where PxOS
# reads it, 0x120 into the image (src/drive/drive_records.h, kImageIdOffset):
# "PXOSDRV", the record format, and this build's id. The linker places it
# (section .rodata_custom_desc, after ESP-IDF's app description); a change
# to the linker scripts that moved it would leave PxOS refusing to share.
# WxOS goes to app0 in PxOS's place (flash.sh --wxos), so it is built for
# the same partition table and must fit the same slot.
if ! cmp -s "$WX_BUILD/partitions.bin" "$OUT/partitions.bin"; then
  echo "$WX_BUILD/partitions.bin is not PxOS's partitions.bin: WxOS was built for another layout" >&2
  exit 1
fi
WX_BYTES=$(($(wc -c < "$OUT/wx/firmware.bin")))
if [ "$WX_BYTES" -gt "$APP_MAX" ]; then
  echo "wx/firmware.bin is $WX_BYTES bytes, more than app0's $APP_MAX" >&2
  exit 1
fi
DRIVE_BYTES=$(($(wc -c < "$OUT/drive/firmware.bin")))
if [ "$DRIVE_BYTES" -gt "$DRIVE_MAX" ]; then
  echo "drive/firmware.bin is $DRIVE_BYTES bytes, more than app1's $DRIVE_MAX" >&2
  exit 1
fi
DRIVE_ID=$("$PY" -I -c '
import struct, sys
b = open(sys.argv[1], "rb").read()[0x120:0x120 + 48]
if b[:8] != b"PXOSDRV\0":
    sys.exit("no Drive image id at 0x120")
fmt = struct.unpack("<I", b[8:12])[0]
build = b[12:36].split(b"\0")[0].decode()
print(fmt, build)
' "$OUT/drive/firmware.bin") || { echo "drive/firmware.bin: $DRIVE_ID" >&2; exit 1; }
DRIVE_FORMAT=${DRIVE_ID%% *}
DRIVE_ID_BUILD=${DRIVE_ID#* }
WANT_FORMAT=$(sed -n 's/^constexpr uint32_t kRecordFormat = \([0-9]*\);.*/\1/p' src/drive/drive_records.h)
BUILT_ID=$(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' "$DRIVE_BUILD/generated/x4_build_id.h")
if [ "$DRIVE_FORMAT" != "$WANT_FORMAT" ] || [ "$DRIVE_ID_BUILD" != "$BUILT_ID" ]; then
  echo "drive/firmware.bin's id says format $DRIVE_FORMAT build \"$DRIVE_ID_BUILD\";" \
    "expected format $WANT_FORMAT build \"$BUILT_ID\"" >&2
  exit 1
fi

# The Reader's code runs on the UI's task, 16 KB of stack, from deep inside a
# draw: no function of it may take more than 1 KB of that
# (docs/reader.md, "The stack"). So too the covers' code (the sleep
# screen's cover too, and the pictures in a book's text), the picture code
# and the decoders' main steps, which run on the covers' worker. (The sleep's gray pass is inlined into
# sleepNow(), which the loopTask chain below counts.) And the deepest chain of calls the image
# shows from the task's start (loopTask) may take at most 12 KB of the 16:
# calls through pointers are not in that count, so it keeps 4 KB for
# them. Checked in the built image, since the host's stacks are too large
# to show it.
"$PY" -I scripts/test_stack_frames.py > /dev/null 2>&1 || { "$PY" -I scripts/test_stack_frames.py; exit 1; }
"$PY" -I scripts/stack_frames.py .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump \
  "$OUT/firmware.elf" --limit 1024 'book::' --limit 1024 'ui::layoutChapter' --limit 1024 'ui::wrapText' \
  --limit 1024 'ui::App::(reader|drawReader|tapReader|sleepCoverTick|tookSleepCover|takeCover|cancelCover|chooseSleepScreen|drawSleepPicture)' \
  --limit 1024 'ui::ReaderCovers::' --limit 1024 'ui::readOrMakeCover' --limit 1024 'ui::makeCover' \
  --limit 1024 'ui::CoverWork::' --limit 1024 'picture::' \
  --limit 1024 'ui::ReaderPictures::' --limit 1024 'ui::makeBookPicture' \
  --limit 1024 'ui::App::(openReaderPicture|drawReaderPicture|takeBookPicture)' \
  --limit 1024 '(DecodeJPEG|JPEGDecodeMCU|JPEGPutMCU|JPEGIDCT|DecodePNG|inflate)' \
  --path loopTask --path-limit 12288 > /dev/null
# The covers' task has 16 KB too (src/ui/cover_worker_esp32.cpp), where the
# covers and the pictures in a book's text were made on the UI's task
# before: held to the same 12.
"$PY" -I scripts/stack_frames.py .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump \
  "$OUT/firmware.elf" --path coverWorkerTask --path-limit 12288 > /dev/null
# A web fetch's task has 16 KB (src/net/web_worker_esp32.cpp): its own
# chain and the TLS handshake's, which it reaches through a pointer (the
# transport), held to 6 KB each, the same 12 of the 16.
"$PY" -I scripts/stack_frames.py .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump \
  "$OUT/firmware.elf" --path webFetchTask --path-limit 6144 > /dev/null
"$PY" -I scripts/stack_frames.py .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump \
  "$OUT/firmware.elf" --path ssl_starttls_handshake --path-limit 6144 > /dev/null
# WxOS's loop task has 16 KB too (src/wx/wx_main.cpp), held to the same 12.
"$PY" -I scripts/stack_frames.py .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump \
  "$OUT/wx/firmware.elf" --path loopTask --path-limit 12288 > /dev/null

# One certificate bundle in the image: ESP-IDF's default bundle names are
# this project's roots (src/net/root_bundle_data.cpp, docs/web.md,
# "Certificates"), and IDF's own 69 KB copy is not linked.
NM=.pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm
sym() { "$NM" "$OUT/firmware.elf" | awk -v s="$1" '$3 == s { print $1 }'; }
ROOTS_AT=$(sym _ZN3net11kRootBundleE)
IDF_START=$(sym _binary_x509_crt_bundle_start)
IDF_END=$(sym _binary_x509_crt_bundle_end)
ROOTS_BYTES=$(sed -n 's/^const size_t kRootBundleBytes = \([0-9]*\);$/\1/p' src/net/root_bundle_data.cpp)
if [ -z "$ROOTS_AT" ] || [ "$IDF_START" != "$ROOTS_AT" ] || [ -z "$ROOTS_BYTES" ] ||
   [ $((0x${IDF_END:-0} - 0x$ROOTS_AT)) -ne "$ROOTS_BYTES" ] ||
   grep -q 'x509_crt_bundle\.S\.obj' "$BUILD/firmware.map"; then
  echo "firmware.elf: ESP-IDF's default certificate bundle is not the project's roots" \
    "(net::kRootBundle at ${ROOTS_AT:-none}, $ROOTS_BYTES bytes;" \
    "_binary_x509_crt_bundle_start ${IDF_START:-none}, _end ${IDF_END:-none})" >&2
  exit 1
fi

# otadata for the move: both sectors written at once, seq 1 (boots app0,
# ota_0) in the first and the second erased. The same state the stock
# device was found in, so nothing left in otadata from the OEM layout
# survives the move.
"$PY" -I scripts/test_make_otadata.py -q > /dev/null
"$PY" -I scripts/make_otadata.py --target ota_0 --assume-erased --full \
  -o "$OUT/otadata-ota0.bin" > "$OUT/otadata-ota0.txt"
# The second sector alone, seq 2: boots app1 (ota_1), for a probe build
# flashed there. Writing otadata-ota0.bin at 0xe000 goes back to app0.
"$PY" -I scripts/make_otadata.py --target ota_1 --assume-active 0:1 \
  -o "$OUT/otadata-ota1-sector1.bin" > "$OUT/otadata-ota1.txt"

# Erased flash for app1 and the data partition, 0x310000 to 0xfe3fff. The
# move from the stock layout writes it, so the data partition reads as blank (all 0xFF) at the
# organizer's first boot and is formatted then (src/storage/data_mount.h),
# and nothing of the OEM layout's app images stays in app1. The flasher
# stub cannot run on this unit, and esptool's erase-region needs it, so
# the erase is a write of 0xFF bytes. It compresses to almost nothing.
ERASE_BYTES=$((0xfe4000 - 0x310000))
"$PY" -I -c "import sys; sys.stdout.buffer.write(b'\xff' * $ERASE_BYTES)" > "$OUT/erased-app1-and-data.bin"

# flash.sh, over a model of the device's flash in a file, with these images.
"$PY" -I scripts/test_flash.py -q > "$OUT/flash-tests.txt" 2>&1 || { cat "$OUT/flash-tests.txt" >&2; exit 1; }

# Probe host tests; also renders each probe screen as a portrait PNG.
./scripts/host_test.sh "$OUT/screens" > "$OUT/host-tests.txt"

{
  echo "pxos firmware: the organizer (launcher and Preferences), env x4pro; Drive, env x4pro-drive;"
  echo "               WxOS, the second shell, env x4pro-wx (docs/wxos.md)"
  echo "build id:      $(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' "$BUILD/generated/x4_build_id.h") (shown on the launcher and in the boot line)"
  echo "source commit: $(git rev-parse HEAD)$(git diff --quiet HEAD -- . ':!dist' || echo ' (dirty)')"
  echo "freeink-sdk:   $(sed -n 's/^- Commit: `\([0-9a-f]*\)`.*/\1/p' third_party/freeink-sdk/VENDORED.md) (vendored)"
  echo "chip: esp32s3, flash 16MB, mode dio"
  echo "app: $APP_BYTES bytes of app0's $APP_MAX"
  echo "drive: $DRIVE_BYTES bytes of app1's $DRIVE_MAX (the Drive image, record format $DRIVE_FORMAT)"
  echo "wxos: $WX_BYTES bytes of app0's $APP_MAX (wx/firmware.bin, build id as above)"
  echo "host tests: $(tail -n 1 "$OUT/host-tests.txt")"
  echo
  echo "The organizer's layout (partitions.csv). The procedure, with the backup"
  echo "first, is docs/x4-pro-bringup.md, \"Moving to the organizer's layout\"."
  echo
  echo "Moving a device from the stock layout to this one, one write-flash. It erases"
  echo "the data partition: never on a device with records on it. Keeps the bootloader"
  echo "(0x0), NVS (0x9000) and coredump (0xfe4000):"
  echo "0x8000    partitions.bin             (this partition table)"
  echo "0xe000    otadata-ota0.bin           (8 KB: boots app0, second sector erased)"
  echo "0x10000   firmware.bin               (app0 / ota_0)"
  echo "0x310000  erased-app1-and-data.bin   ($ERASE_BYTES bytes of 0xff: app1 and data)"
  echo
  echo "Then Drive into the erased app1, a second write-flash (docs/drive.md):"
  echo "0x310000  drive/firmware.bin         (app1 / ota_1: the Drive image)"
  echo
  echo "From the layout with two 2 MB app slots (partitions-2mb-slots.bin), with its"
  echo "records left in place: scripts/flash.sh --repartition."
  echo
  echo "On this layout already, an update (scripts/flash.sh) is both images and"
  echo "otadata, so the device starts PxOS whatever a share left:"
  echo "0x10000   firmware.bin               (app0 / ota_0: PxOS)"
  echo "0x310000  drive/firmware.bin         (app1 / ota_1: the Drive image)"
  echo "0xe000    otadata-ota0.bin           (both sectors: boots app0)"
  echo
  echo "WxOS in PxOS's place (scripts/flash.sh --wxos, docs/wxos.md): the same three"
  echo "writes, WxOS's image at app0. It reads PxOS's records and never writes the data"
  echo "partition; in NVS it writes only the black border, into PxOS's settings record."
  echo "A plain scripts/flash.sh puts PxOS back:"
  echo "0x10000   wx/firmware.bin            (app0 / ota_0: WxOS)"
  echo "0x310000  drive/firmware.bin         (app1 / ota_1: the Drive image, unused by WxOS)"
  echo "0xe000    otadata-ota0.bin           (both sectors: boots app0)"
  echo
  echo "A probe build (scripts/build_*_probe.sh) runs from app1 in Drive's place,"
  echo "and back (Drive comes back with the next scripts/flash.sh):"
  echo "0x310000  <probe>/firmware.bin"
  echo "0xf000    otadata-ota1-sector1.bin   (second otadata sector: boots app1)"
  echo "0xe000    otadata-ota0.bin           (both sectors: boots app0 again)"
  echo
  echo "otadata generator output:"
  sed 's/^/  /' "$OUT/otadata-ota0.txt" "$OUT/otadata-ota1.txt" | grep -v '^  write:'
  echo
  echo "Not for this device:"
  echo "0x0       bootloader.bin         (the stock bootloader stays; see the procedure)"
  echo "0xe000    boot_app0.bin          (Arduino's otadata; otadata-ota0.bin replaces it)"
  echo "0x0       firmware.factory.bin   (bootloader, table, boot_app0, firmware at 0x10000)"
  echo "0x210000  anything               (app1 until 2026-12-09: now inside app0)"
  echo "0x7f0000  anything               (the OEM layout's app1: now inside the data partition)"
  echo
  echo "partition table in partitions.bin:"
  cat "$OUT/partitions.txt"
} > "$OUT/MANIFEST.txt"

(cd "$OUT" && shasum -a 256 bootloader.bin partitions.bin partitions-2mb-slots.bin boot_app0.bin firmware.bin otadata-ota0.bin \
  otadata-ota1-sector1.bin erased-app1-and-data.bin firmware.factory.bin firmware.elf \
  drive/firmware.bin drive/firmware.elf wx/firmware.bin wx/firmware.elf > SHA256SUMS)
cat "$OUT/MANIFEST.txt" "$OUT/SHA256SUMS"
