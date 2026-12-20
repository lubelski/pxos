#!/bin/sh
# Build the organizer and flash it to a device already on the organizer's
# layout (partitions.csv): PxOS at app0, the Drive image at app1
# (docs/drive.md), and otadata set to start app0. The update in
# dist/MANIFEST.txt ("On this layout already"), with a check and a backup
# first:
#   1. ./scripts/build.sh, which packages dist/ (scripts/package.sh) and
#      runs the host tests.
#   2. Read the device's partition table (0x8000, 0xC00 bytes) and stop
#      unless it is dist/partitions.bin byte for byte. Then check, and
#      print, every range step 4 writes (scripts/flash_layout.py): only
#      app0, app1 and otadata, never the data partition, NVS or coredump.
#   3. Back up the data partition (0x410000, 0xBD4000 bytes: the memos and
#      tasks) to BACKUP-DIR/pxos-data-<UTC time>.bin, and check its size.
#   4. esptool --no-stub write-flash 0x10000 dist/firmware.bin 0x310000
#      dist/drive/firmware.bin 0xe000 dist/otadata-ota0.bin: both images,
#      and otadata (both sectors) starting app0, whatever a Drive session or
#      a probe in app1 left there. esptool's reset after the write starts
#      the new build.
#   5. Read the boot lines with the port opened safely
#      (scripts/serial_command.py) and print a summary: build id, slot,
#      reset reason, the Drive image beside it, memo and task counts,
#      damaged records. WxOS's: build id, reset reason, how long its
#      splash was up, the data partition, the counts and the border.
#
# Usage: flash.sh [--wxos] [--port PORT] (--backup-dir DIR | --no-backup) [--dry-run]
#        flash.sh --repartition [--table-erased] [--port PORT] --backup-dir DIR [--dry-run]
#   --port PORT       the device's port (default: the one /dev/cu.usbmodem*)
#   --backup-dir DIR  an existing folder outside the repository for the data
#                     backup (or PXOS_BACKUP_DIR). A backup holds personal
#                     records: never inside the repository, never published.
#   --no-backup       skip step 3
#   --dry-run         print the commands, run none; no device needed
#   --wxos            write WxOS (dist/wx/firmware.bin) to app0 in PxOS's
#                     place; the same command without it puts PxOS back
#   --repartition     move a device from the layout before 2026-12-09, with
#                     two 2 MB app slots, to this one, once
#   --table-erased    with --repartition, go on although the device's
#                     partition table reads as erased: only for a device a
#                     --repartition was cut off on while it wrote the table
#
# --repartition (docs/x4-pro-bringup.md, "From 2 MB app slots to 3 MB and
# 1 MB") goes ahead only when the device's table is the old one
# (dist/partitions-2mb-slots.bin) byte for byte; when it is already the new
# one it says so and flashes as usual. It always backs up, NVS too
# (pxos-nvs-<UTC time>.bin: the settings, the Wi-Fi password), and step 4
# writes otadata, the Drive image, PxOS and, last, the partition table. The
# records are not moved and not written. Cut off at any point, the same
# command again finishes it.
#
# --wxos (docs/wxos.md) writes WxOS, the second shell, where step 4 writes
# PxOS: everything else is as above, the checks and the backup too. WxOS
# reads and writes PxOS's records, in PxOS's format and with its store's
# code, so a memo typed in WxOS is one PxOS reads. In NVS it writes the
# border, the light and dark mode into PxOS's settings record, and the
# sleep picture into its own namespace (wxos), which PxOS never reads. So a
# later flash.sh without --wxos finds PxOS's records as WxOS left them and
# its settings as they were but for those chosen in WxOS. Not with
# --repartition: move the layout with PxOS first.
#
# Moving a device from the stock layout is a different procedure
# (docs/x4-pro-bringup.md, "Moving to the organizer's layout"), which erases
# the data partition; step 2 refuses such a device. Never erases the whole
# flash. Coordinate use of the device before running this.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd -P)

PORT=""
BACKUP_DIR=${PXOS_BACKUP_DIR:-}
BACKUP=1
DRY=0
REPARTITION=0
TABLE_ERASED=0
WXOS=0
usage() { sed -n '/^# Usage:/,/^#$/s/^# \{0,1\}//p' "$0" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case "$1" in
    --port) [ $# -ge 2 ] || usage; PORT=$2; shift 2 ;;
    --backup-dir) [ $# -ge 2 ] || usage; BACKUP_DIR=$2; shift 2 ;;
    --no-backup) BACKUP=0; shift ;;
    --dry-run) DRY=1; shift ;;
    --repartition) REPARTITION=1; shift ;;
    --table-erased) TABLE_ERASED=1; shift ;;
    --wxos) WXOS=1; shift ;;
    -h|--help) usage ;;
    *) echo "flash.sh: unknown argument $1" >&2; usage ;;
  esac
done
if [ "$REPARTITION" -eq 1 ] && [ "$BACKUP" -eq 0 ]; then
  echo "flash.sh: --repartition always backs up first; give --backup-dir DIR, not --no-backup" >&2
  exit 2
fi
if [ "$WXOS" -eq 1 ] && [ "$REPARTITION" -eq 1 ]; then
  echo "flash.sh: --wxos does not go with --repartition; move the layout with PxOS first, then flash WxOS" >&2
  exit 2
fi
if [ "$TABLE_ERASED" -eq 1 ] && [ "$REPARTITION" -eq 0 ]; then
  echo "flash.sh: --table-erased goes with --repartition" >&2
  exit 2
fi

ESPTOOL=.pio-core/penv/bin/esptool
PY=.pio-core/penv/bin/python
TABLE=dist/partitions.bin
OLD_TABLE=dist/partitions-2mb-slots.bin
APP_OFFSET=0x10000
DRIVE_OFFSET=0x310000
OTADATA_OFFSET=0xe000
NVS_OFFSET=0x9000
NVS_SIZE=0x5000
DATA_OFFSET=0x410000
DATA_SIZE=0xBD4000
TABLE_OFFSET=0x8000
TABLE_SIZE=0xC00
# What goes to app0: PxOS, or WxOS in its place.
# WxOS's summary reads on to its first screen's refresh, which comes after
# the splash's timing line.
if [ "$WXOS" -eq 1 ]; then
  APP_IMAGE=dist/wx/firmware.bin SHELL_NAME=WxOS BOOT_LINE='^wx: refresh n=1 '
else
  APP_IMAGE=dist/firmware.bin SHELL_NAME=PxOS BOOT_LINE='^ui: power reset='
fi

# The offsets above are partitions.csv's; stop if it has moved on.
csv() { awk -F, -v n="$1" -v c="$2" '$1 == n { gsub(/ /, "", $c); print tolower($c) }' partitions.csv; }
lower() { echo "$1" | tr A-F a-f; }
if [ "$(csv app0 4)" != "$(lower $APP_OFFSET)" ] || [ "$(csv app1 4)" != "$(lower $DRIVE_OFFSET)" ] ||
   [ "$(csv otadata 4)" != "$(lower $OTADATA_OFFSET)" ] ||
   [ "$(csv nvs 4)" != "$(lower $NVS_OFFSET)" ] || [ "$(csv nvs 5)" != "$(lower $NVS_SIZE)" ] ||
   [ "$(csv data 4)" != "$(lower $DATA_OFFSET)" ] || [ "$(csv data 5)" != "$(lower $DATA_SIZE)" ]; then
  echo "flash.sh: partitions.csv's app0, app1, otadata, nvs or data is not at $APP_OFFSET, $DRIVE_OFFSET," \
    "$OTADATA_OFFSET, $NVS_OFFSET size $NVS_SIZE, $DATA_OFFSET size $DATA_SIZE; update this script" >&2
  exit 1
fi

if [ "$BACKUP" -eq 1 ]; then
  if [ -z "$BACKUP_DIR" ]; then
    echo "flash.sh: give --backup-dir DIR (or PXOS_BACKUP_DIR), or --no-backup" >&2
    exit 2
  fi
  if [ ! -d "$BACKUP_DIR" ]; then
    echo "flash.sh: backup folder $BACKUP_DIR does not exist" >&2
    exit 2
  fi
  BACKUP_DIR=$(cd "$BACKUP_DIR" && pwd -P)
  # Not inside this checkout, nor inside the main checkout a worktree sits in.
  MAIN=$(dirname "$(cd "$(git rev-parse --git-common-dir)" && pwd -P)")
  for repo in "$ROOT" "$MAIN"; do
    case "$BACKUP_DIR/" in
      "$repo"/*)
        echo "flash.sh: $BACKUP_DIR is inside the repository ($repo); backups hold personal data, keep them outside" >&2
        exit 2 ;;
    esac
  done
fi

if [ -z "$PORT" ]; then
  # Lists /dev only; nothing is opened.
  set -- /dev/cu.usbmodem*
  if [ "$#" -eq 1 ] && [ -e "$1" ]; then
    PORT=$1
  elif [ "$DRY" -eq 1 ]; then
    PORT="<port>"
  else
    if [ -e "$1" ]; then echo "flash.sh: several ports ($*); name one with --port" >&2
    else echo "flash.sh: no /dev/cu.usbmodem* port; is the device connected?" >&2; fi
    exit 2
  fi
fi

STAMP=$(date -u +%Y%m%d-%H%M%S)
TABLE_FILE=$(mktemp -t pxos-table) || exit 1
trap 'rm -f "$TABLE_FILE"' EXIT

run() {  # run COMMAND...: print it, and run it unless --dry-run
  printf '+'
  for arg in "$@"; do
    case "$arg" in *" "*) printf " '%s'" "$arg" ;; *) printf ' %s' "$arg" ;; esac
  done
  echo
  [ "$DRY" -eq 1 ] || "$@"
}

back_up() {  # back_up OFFSET SIZE FILE: stops unless FILE ends up SIZE bytes
  run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub read-flash "$1" "$2" "$3"
  [ "$DRY" -eq 0 ] || return 0
  size=$(wc -c < "$3" | tr -d ' ')
  if [ "$size" -ne $(($2)) ]; then
    echo "flash.sh: the backup $3 is $size bytes, not $(($2)); nothing was written" >&2
    exit 1
  fi
  echo "backup: $3 ($size bytes, sha256 $(shasum -a 256 "$3" | cut -d' ' -f1))"
}

echo "== 1. build and package"
run ./scripts/build.sh

echo "== 2. check the device's partition table"
run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub read-flash "$TABLE_OFFSET" "$TABLE_SIZE" "$TABLE_FILE"
MOVE=0  # 1: write the partition table too
table_is_erased() {
  [ "$(wc -c < "$TABLE_FILE" | tr -d ' ')" -eq $((TABLE_SIZE)) ] &&
    [ "$(LC_ALL=C tr -d '\377' < "$TABLE_FILE" | wc -c | tr -d ' ')" -eq 0 ]
}
if [ "$DRY" -eq 1 ]; then
  MOVE=$REPARTITION  # printed as for a device not moved yet
elif cmp -s "$TABLE_FILE" "$TABLE"; then
  [ "$REPARTITION" -eq 0 ] || echo "the device is on this layout already: nothing to move, flashing as usual"
elif cmp -s "$TABLE_FILE" "$OLD_TABLE"; then
  if [ "$REPARTITION" -eq 0 ]; then
    echo "flash.sh: the device is on the layout before 2026-12-09, with two 2 MB app slots. To move it to" >&2
    echo "this one, its records left where they are, run flash.sh --repartition --backup-dir DIR" >&2
    echo "(docs/x4-pro-bringup.md, \"From 2 MB app slots to 3 MB and 1 MB\"). Nothing was written." >&2
    exit 1
  fi
  MOVE=1
elif table_is_erased && [ "$TABLE_ERASED" -eq 1 ]; then
  MOVE=1
elif table_is_erased && [ "$REPARTITION" -eq 1 ]; then
  echo "flash.sh: the device's partition table reads as erased. If a --repartition of this device was cut" >&2
  echo "off while it wrote the table, run the same command with --table-erased added. Nothing was written." >&2
  exit 1
else
  echo "flash.sh: the device's partition table is not dist/partitions.bin: it is not on the organizer's" >&2
  echo "layout, or the layout changed. Do not use the move from the stock layout (docs/x4-pro-bringup.md) on" >&2
  echo "a device with records on it: that erases them. Nothing was written." >&2
  exit 1
fi

# What step 4 writes. The move writes the table last: until then the device
# is on its old layout, where everything written before the table is either
# PxOS's own place or the unused end of the old app1.
if [ "$MOVE" -eq 1 ]; then
  set -- "$OTADATA_OFFSET" dist/otadata-ota0.bin "$DRIVE_OFFSET" dist/drive/firmware.bin \
    "$APP_OFFSET" dist/firmware.bin "$TABLE_OFFSET" "$TABLE"
else
  set -- "$APP_OFFSET" "$APP_IMAGE" "$DRIVE_OFFSET" dist/drive/firmware.bin "$OTADATA_OFFSET" dist/otadata-ota0.bin
fi
if [ "$DRY" -eq 1 ] && [ ! -f "$OLD_TABLE" ]; then
  echo "(dist/ is not built: the ranges written are checked and printed after the build)"
else
  if [ "$MOVE" -eq 1 ]; then "$PY" -I scripts/flash_layout.py move "$OLD_TABLE" "$TABLE"; fi
  "$PY" -I scripts/flash_layout.py writes "$TABLE" "$@"
fi

if [ "$BACKUP" -eq 1 ]; then
  echo "== 3. back up the data partition"
  DATA_FILE=$BACKUP_DIR/pxos-data-$STAMP.bin
  back_up "$DATA_OFFSET" "$DATA_SIZE" "$DATA_FILE"
  if [ "$REPARTITION" -eq 1 ]; then
    [ "$DRY" -eq 1 ] || "$PY" -I scripts/flash_layout.py backup "$DATA_FILE"
    echo "and NVS, the settings"
    back_up "$NVS_OFFSET" "$NVS_SIZE" "$BACKUP_DIR/pxos-nvs-$STAMP.bin"
  fi
else
  echo "== 3. no backup (--no-backup)"
fi

if [ "$MOVE" -eq 1 ]; then
  echo "== 4. write otadata to start app0, Drive to the new app1, PxOS to app0, and the new partition table"
else
  echo "== 4. write $SHELL_NAME to app0, Drive to app1, and otadata to start app0"
fi
if ! run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub write-flash "$@"; then
  echo "flash.sh: the write did not finish. The records were not touched. Reconnect the device and run the" >&2
  echo "same command again (docs/x4-pro-bringup.md says what each interruption leaves)." >&2
  exit 1
fi

echo "== 5. the boot"
run "$PY" -I scripts/serial_command.py --port "$PORT" --wait 10 --until "$BOOT_LINE" --boot-summary
if [ "$DRY" -eq 0 ] && [ "$WXOS" -eq 1 ]; then
  echo "expected build: $(sed -n 's/^build id: *\(.*\) (shown.*/\1/p' dist/MANIFEST.txt) (WxOS's boot line," \
    "\"wx: boot board=... build=...\"). Back to PxOS: the same command without --wxos."
elif [ "$DRY" -eq 0 ]; then
  echo "expected build: $(sed -n 's/^build id: *\(.*\) (shown.*/\1/p' dist/MANIFEST.txt)" \
    "(PxOS's boot line, and the Drive image's: \"ui: drive image found=1 ... match=1\")"
fi
