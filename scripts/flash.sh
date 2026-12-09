#!/bin/sh
# Build the organizer and flash it to a device already on the organizer's
# layout (partitions.csv): PxOS at app0, the Drive image at app1
# (docs/drive.md), and otadata set to start app0. The update in
# dist/MANIFEST.txt ("On this layout already"), with a check and a backup
# first:
#   1. ./scripts/build.sh, which packages dist/ (scripts/package.sh) and
#      runs the host tests.
#   2. Read the device's partition table (0x8000, 0xC00 bytes) and stop
#      unless it is dist/partitions.bin byte for byte.
#   3. Back up the data partition (0x410000, 0xBD4000 bytes: the memos and
#      tasks) to BACKUP-DIR/pxos-data-<UTC time>.bin, and check its size.
#   4. esptool --no-stub write-flash 0x10000 dist/firmware.bin 0x210000
#      dist/drive/firmware.bin 0xe000 dist/otadata-ota0.bin: both images,
#      and otadata (both sectors) starting app0, whatever a Drive session or
#      a probe in app1 left there. esptool's reset after the write starts
#      the new build.
#   5. Read the boot lines with the port opened safely
#      (scripts/serial_command.py) and print a summary: build id, slot,
#      reset reason, the Drive image beside it, memo and task counts,
#      damaged records.
#
# Usage: flash.sh [--port PORT] (--backup-dir DIR | --no-backup) [--dry-run]
#   --port PORT       the device's port (default: the one /dev/cu.usbmodem*)
#   --backup-dir DIR  an existing folder outside the repository for the data
#                     backup (or PXOS_BACKUP_DIR). A backup holds personal
#                     records: never inside the repository, never published.
#   --no-backup       skip step 3
#   --dry-run         print the commands, run none; no device needed
# Moving a device from the stock layout is a different procedure
# (docs/x4-pro-bringup.md, "Moving to the organizer's layout"); step 2
# refuses such a device. Never erases flash. Coordinate use of the device
# before running this.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd -P)

PORT=""
BACKUP_DIR=${PXOS_BACKUP_DIR:-}
BACKUP=1
DRY=0
usage() { sed -n 's/^# \{0,1\}//; 18,24p' "$0" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case "$1" in
    --port) [ $# -ge 2 ] || usage; PORT=$2; shift 2 ;;
    --backup-dir) [ $# -ge 2 ] || usage; BACKUP_DIR=$2; shift 2 ;;
    --no-backup) BACKUP=0; shift ;;
    --dry-run) DRY=1; shift ;;
    -h|--help) usage ;;
    *) echo "flash.sh: unknown argument $1" >&2; usage ;;
  esac
done

ESPTOOL=.pio-core/penv/bin/esptool
PY=.pio-core/penv/bin/python
APP_OFFSET=0x10000
DRIVE_OFFSET=0x210000
OTADATA_OFFSET=0xe000
DATA_OFFSET=0x410000
DATA_SIZE=0xBD4000
TABLE_OFFSET=0x8000
TABLE_SIZE=0xC00

# The offsets above are partitions.csv's; stop if it has moved on.
csv() { awk -F, -v n="$1" -v c="$2" '$1 == n { gsub(/ /, "", $c); print tolower($c) }' partitions.csv; }
if [ "$(csv app0 4)" != "$(echo $APP_OFFSET | tr A-F a-f)" ] || [ "$(csv app1 4)" != "$(echo $DRIVE_OFFSET | tr A-F a-f)" ] ||
   [ "$(csv otadata 4)" != "$(echo $OTADATA_OFFSET | tr A-F a-f)" ] ||
   [ "$(csv data 4)" != "$(echo $DATA_OFFSET | tr A-F a-f)" ] || [ "$(csv data 5)" != "$(echo $DATA_SIZE | tr A-F a-f)" ]; then
  echo "flash.sh: partitions.csv's app0, app1, otadata or data is not at $APP_OFFSET, $DRIVE_OFFSET, $OTADATA_OFFSET," \
    "$DATA_OFFSET size $DATA_SIZE; update this script" >&2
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
BACKUP_FILE=${BACKUP_DIR:+$BACKUP_DIR/pxos-data-$STAMP.bin}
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

echo "== 1. build and package"
run ./scripts/build.sh

echo "== 2. check the device's partition table"
run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub read-flash "$TABLE_OFFSET" "$TABLE_SIZE" "$TABLE_FILE"
if [ "$DRY" -eq 0 ] && ! cmp -s "$TABLE_FILE" dist/partitions.bin; then
  echo "flash.sh: the device's partition table is not dist/partitions.bin: it is not on the organizer's" >&2
  echo "layout, or the layout changed. See docs/x4-pro-bringup.md. Nothing was written." >&2
  exit 1
fi

if [ "$BACKUP" -eq 1 ]; then
  echo "== 3. back up the data partition"
  run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub read-flash "$DATA_OFFSET" "$DATA_SIZE" "$BACKUP_FILE"
  if [ "$DRY" -eq 0 ]; then
    size=$(wc -c < "$BACKUP_FILE" | tr -d ' ')
    if [ "$size" -ne $((DATA_SIZE)) ]; then
      echo "flash.sh: the backup is $size bytes, not $((DATA_SIZE)); nothing was written" >&2
      exit 1
    fi
    echo "backup: $BACKUP_FILE ($size bytes, sha256 $(shasum -a 256 "$BACKUP_FILE" | cut -d' ' -f1))"
  fi
else
  echo "== 3. no backup (--no-backup)"
fi

echo "== 4. write PxOS to app0, Drive to app1, and otadata to start app0"
run "$ESPTOOL" --chip esp32s3 --port "$PORT" --no-stub write-flash "$APP_OFFSET" dist/firmware.bin \
  "$DRIVE_OFFSET" dist/drive/firmware.bin "$OTADATA_OFFSET" dist/otadata-ota0.bin

echo "== 5. the boot"
run "$PY" -I scripts/serial_command.py --port "$PORT" --wait 10 --until '^ui: power reset=' --boot-summary
if [ "$DRY" -eq 0 ]; then
  echo "expected build: $(sed -n 's/^build id: *\(.*\) (shown.*/\1/p' dist/MANIFEST.txt)" \
    "(PxOS's boot line, and the Drive image's: \"ui: drive image found=1 ... match=1\")"
fi
