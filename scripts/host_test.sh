#!/bin/sh
# Build and run the host tests with the system C++ compiler: the pixel fonts'
# compiler's (test_fontc), with a check that src/ui/font_data* are what
# fonts/ compiles to, the touch probe's
# (test_probe), the refresh probe's (test_refresh_probe), the organizer
# shell's (test_ui, once with each font as the default: Classic, then Thin,
# Compact and Block, whose screens go in thin/, compact/ and block/ folders), the microSD card checks' and the data partition's mount
# policy (test_storage), the record store's and its card copy's
# (test_store), snapshots, Import, Restore and Eject (test_backups), record
# categories in the store (test_categories), the device's side of sync
# with a desktop and the shared format files in sync-tests/ (test_sync), where the store's memory goes (test_store_memory, built
# without the sanitizers since it counts operator new), the power button's and sleep's (test_power), the serial log's drops and timing (test_serial_log) and the storage
# and clock probe's (test_storage_probe). With an argument, also
# writes their screens as portrait PNGs into that folder. Never talks to a
# device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/host
mkdir -p "$OUT"
FLAGS="-std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined"
STORE="src/store/record.cpp src/store/collection.cpp src/store/card_copy.cpp src/store/bench.cpp src/store/snapshot.cpp
  src/store/import.cpp src/store/backups.cpp src/store/categories.cpp src/store/sync.cpp"
c++ $FLAGS -o "$OUT/test_fontc" test/host/test_fontc.cpp
c++ $FLAGS -o "$OUT/test_probe" test/host/test_probe.cpp src/probe/render.cpp
c++ $FLAGS -o "$OUT/test_refresh_probe" test/host/test_refresh_probe.cpp src/refresh_probe/refresh_probe.cpp \
  src/probe/render.cpp
c++ $FLAGS -o "$OUT/test_ui" test/host/test_ui.cpp src/probe/render.cpp src/ui/app.cpp src/ui/chrome.cpp \
  src/ui/fonts.cpp src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp src/ui/font_data_digits.cpp src/ui/font_data_drafts.cpp src/ui/gfx.cpp src/ui/icons.cpp src/ui/settings.cpp src/ui/app_prefs.cpp src/ui/prefs_index.cpp src/ui/records.cpp src/ui/memos.cpp \
  src/ui/tasks.cpp src/ui/app_tasks.cpp src/ui/app_categories.cpp src/ui/calc.cpp src/ui/app_calc.cpp src/ui/app_clock.cpp src/ui/app_fonts.cpp src/ui/app_sync.cpp src/ui/timer.cpp src/ui/app_timer.cpp src/ui/text.cpp src/ui/keyboard.cpp src/ui/wifi.cpp src/ui/app_wifi.cpp src/storage/card.cpp $STORE
c++ $FLAGS -o "$OUT/test_wifi" test/host/test_wifi.cpp src/net/wifi_service.cpp src/ui/wifi.cpp
c++ $FLAGS -o "$OUT/test_storage" test/host/test_storage.cpp src/storage/card.cpp src/storage/data_mount.cpp
c++ $FLAGS -o "$OUT/test_store" test/host/test_store.cpp src/storage/card.cpp src/ui/records.cpp src/ui/settings.cpp $STORE
c++ $FLAGS -o "$OUT/test_backups" test/host/test_backups.cpp src/storage/card.cpp src/ui/records.cpp src/ui/settings.cpp \
  $STORE
c++ $FLAGS -o "$OUT/test_sync" test/host/test_sync.cpp src/storage/card.cpp src/ui/records.cpp $STORE
c++ $FLAGS -o "$OUT/test_categories" test/host/test_categories.cpp src/storage/card.cpp src/ui/records.cpp $STORE
c++ -std=c++20 -O1 -Wall -Wextra -Werror -o "$OUT/test_store_memory" test/host/test_store_memory.cpp \
  src/storage/card.cpp src/ui/records.cpp $STORE
c++ $FLAGS -o "$OUT/test_power" test/host/test_power.cpp src/power/power.cpp
c++ $FLAGS -o "$OUT/test_serial_log" test/host/test_serial_log.cpp src/log/serial_log.cpp
c++ $FLAGS -o "$OUT/test_storage_probe" test/host/test_storage_probe.cpp src/storage_probe/records.cpp \
  src/storage_probe/store_tests.cpp src/storage_probe/fat_check.cpp src/storage_probe/rtc.cpp \
  src/storage_probe/probe_app.cpp src/storage/card.cpp src/probe/render.cpp
if [ $# -gt 0 ]; then mkdir -p "$1" "$1/thin" "$1/compact" "$1/block"; fi
echo "test_fontc:"
"$OUT/test_fontc"
echo "fonts current:"
./scripts/generate_fonts.sh --check
echo "test_probe:"
"$OUT/test_probe" "$@"
echo "test_refresh_probe:"
"$OUT/test_refresh_probe" "$@"
echo "test_ui:"
"$OUT/test_ui" "$@"
for family in thin compact block; do
  echo "test_ui ($family):"
  if [ $# -gt 0 ]; then
    "$OUT/test_ui" --family $family "$1/$family"
  else
    "$OUT/test_ui" --family $family
  fi
done
echo "test_wifi:"
"$OUT/test_wifi"
echo "test_storage:"
"$OUT/test_storage"
echo "test_store:"
"$OUT/test_store"
echo "test_backups:"
"$OUT/test_backups"
echo "test_sync:"
"$OUT/test_sync"
echo "test_categories:"
"$OUT/test_categories"
echo "test_store_memory:"
"$OUT/test_store_memory"
echo "test_power:"
"$OUT/test_power"
echo "test_serial_log:"
"$OUT/test_serial_log"
echo "test_storage_probe:"
"$OUT/test_storage_probe" "$@"
