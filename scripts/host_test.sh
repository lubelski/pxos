#!/bin/sh
# Build and run the host tests with the system C++ compiler: the pixel fonts'
# compiler's (test_fontc), with a check that src/ui/font_data* are what
# fonts/ compiles to and the font workbench's file writer's (every grid saved
# unedited comes back byte for byte), the touch probe's
# (test_probe), the refresh probe's (test_refresh_probe), the organizer
# shell's (test_ui, once with each font as the default: Classic, then Thin,
# Compact and Block, whose screens go in thin/, compact/ and block/ folders), the microSD card checks' and the data partition's mount
# policy (test_storage), the record store's and its card copy's
# (test_store), snapshots, Import, Restore and Eject (test_backups), record
# categories in the store (test_categories), card apps' records there (test_card_records), Datebook's events in the
# store (test_datebook), the device's side of sync
# with a desktop and the shared format files in sync-tests/ (test_sync), its
# pairing and sealed sessions (test_sync_secure), where the store's memory goes (test_store_memory, built
# without the sanitizers since it counts operator new), the power button's and sleep's (test_power), Drive's session rules, records and the card's clean mark (test_drive), the serial log's drops and timing (test_serial_log), developer mode's commands and screenshot framing (test_dev) and the storage
# and clock probe's (test_storage_probe), and WxOS's shell's (test_wx, its
# screens wx-*.png). With an out-dir, also
# writes their screens as portrait PNGs into that folder. Never talks to a
# device.
#
# Usage: host_test.sh [--renders] [--family NAME]... [out-dir]
#   --renders      build and run only the tests that write screens (the
#                  probes' and test_ui), as scripts/render_diff.sh does
#   --family NAME  run test_ui in this font only (classic, thin, compact or
#                  block); repeat for more. Default: all four.
# Instapaper's token, the JSON reader and its answers (test_instapaper). The web fetch's (test_web: URLs, HTTP framing, gzip, the fetch service and
# the root bundle), with a check that src/net/root_bundle_data.cpp is what
# third_party/mozilla-ca/cacert.pem gives (scripts/make_root_bundle.py).
# Every source file is compiled once and the tests linked, HOST_TEST_JOBS
# at a time (default: the number of cores), then the tests all run at once. Each test's output is kept apart and printed whole, in the order
# below, so the output reads as if they ran one after another. Exits
# non-zero if any test fails, after printing every test's output.
set -eu
cd "$(dirname "$0")/.."

RENDERS=0
FAMILIES=""
while [ $# -gt 0 ]; do
  case "$1" in
    --renders) RENDERS=1; shift ;;
    --family)
      case "${2:-}" in
        classic|thin|compact|block) FAMILIES="$FAMILIES $2" ;;
        *) echo "host_test.sh: --family takes classic, thin, compact or block" >&2; exit 2 ;;
      esac
      shift 2 ;;
    -*) echo "host_test.sh: unknown option $1" >&2; exit 2 ;;
    *) break ;;
  esac
done
[ -n "$FAMILIES" ] || FAMILIES="classic thin compact block"
SHOTS=${1:-}

OUT=.pio/host
OBJ=$OUT/obj
LOGS=$OUT/logs
rm -rf "$OBJ" "$LOGS"
mkdir -p "$OBJ/nosan" "$LOGS"
JOBS=${HOST_TEST_JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
# Sync's pairing and sealed sessions use mbedTLS: the vendored files
# (third_party/mbedtls), built once into a library every test links (only
# the tests that call it take anything from it).
./scripts/build_mbedtls_host.sh
MBEDTLS="-Ithird_party/mbedtls/include -Ithird_party/mbedtls -DMBEDTLS_CONFIG_FILE=\"pxos_mbedtls_config.h\""
MBEDTLS_LIB=.pio/mbedtls/libpxos_mbedtls.a
# Card apps' scripts run on the vendored Lua (third_party/lua).
./scripts/build_lua_host.sh
LUA="-Ithird_party/lua"
LUA_LIB=.pio/lua/libpxos_lua.a
# Pictures in books are decoded by the vendored JPEGDEC and PNGdec
# (third_party/jpegdec, third_party/pngdec), built once into a library.
./scripts/build_picture_codecs_host.sh
PICTURE_CODECS_LIB=.pio/picture_codecs/libpxos_picture_codecs.a
# test/host/esp stands in for the device's headers, for test_sdmmc_card.
FLAGS="-std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -idirafter test/host/esp $MBEDTLS $LUA"
NOSAN="-std=c++20 -O1 -Wall -Wextra -Werror $MBEDTLS $LUA"
export FLAGS NOSAN MBEDTLS_LIB LUA_LIB PICTURE_CODECS_LIB

STORE="src/store/record.cpp src/store/collection.cpp src/store/card_copy.cpp src/store/bench.cpp src/store/snapshot.cpp \
  src/store/import.cpp src/store/backups.cpp src/store/categories.cpp src/store/card_records.cpp src/store/sync.cpp src/store/outside.cpp"
FONT_DATA="src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp \
  src/ui/font_data_digits.cpp src/ui/font_data_drafts.cpp src/ui/font_data_glance.cpp"
BOOK="src/book/inflate.cpp src/book/zip.cpp src/book/xml.cpp src/book/epub.cpp src/book/card_books.cpp"
# The picture code (src/picture/), both shells': decoding, drawing, and the
# sleep pictures, every one in src/picture/sleep/ built in. The sleep
# pictures are inflated by src/book/inflate.cpp, which is in $BOOK, so a
# binary with $PICTURE and not $BOOK adds it.
PICTURE="src/picture/picture.cpp src/picture/codec_gif.cpp src/picture/draw.cpp src/picture/sleep_pictures.cpp $(echo src/picture/sleep/*.cpp)"
WEB="src/web/html_page.cpp src/web/web_pages.cpp src/web/web_lists.cpp src/web/json.cpp src/web/instapaper.cpp"
UI="src/probe/render.cpp src/ui/app.cpp src/ui/chrome.cpp src/ui/marks.cpp \
  src/ui/fonts.cpp src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp src/ui/font_data_digits.cpp src/ui/font_data_drafts.cpp src/ui/font_data_glance.cpp src/ui/gfx.cpp src/ui/icons.cpp src/ui/settings.cpp src/ui/app_prefs.cpp src/ui/prefs_index.cpp src/ui/app_preferences.cpp src/ui/records.cpp src/ui/memos.cpp \
  src/ui/tasks.cpp src/ui/app_tasks.cpp src/ui/app_categories.cpp src/ui/calc.cpp src/ui/app_calc.cpp src/ui/app_clock.cpp src/ui/card_apps.cpp src/ui/card_state.cpp src/ui/script_vm.cpp src/ui/app_cards.cpp src/ui/app_script.cpp src/ui/card_fields.cpp src/ui/app_records.cpp src/ui/app_fonts.cpp src/ui/app_reader.cpp src/ui/app_reader_bars.cpp src/ui/app_reader_library.cpp src/ui/app_reader_web.cpp src/ui/app_browser.cpp src/ui/app_instapaper.cpp src/ui/reader_links.cpp src/ui/reader_covers.cpp src/ui/reader_pictures.cpp src/ui/app_reader_pictures.cpp src/ui/app_sleep_screen.cpp src/ui/reader_layout.cpp src/ui/reader_files.cpp src/ui/splash.cpp src/ui/datebook.cpp src/ui/app_datebook.cpp src/ui/app_sync.cpp src/ui/app_drive.cpp src/ui/files.cpp src/ui/app_files.cpp src/ui/app_scroll.cpp src/drive/drive_screens.cpp src/drive/drive_records.cpp src/drive/drive_session.cpp src/ui/app_dev.cpp src/ui/timer.cpp src/ui/app_timer.cpp src/ui/app_buttons.cpp src/ui/text.cpp src/ui/keyboard.cpp src/ui/wifi.cpp src/ui/app_wifi.cpp src/storage/card.cpp src/net/web_fetch.cpp $STORE $BOOK $PICTURE $WEB"

# WxOS's shell (src/wx/, docs/wxos.md) and what it shares with PxOS's.
WX="src/wx/shell.cpp src/wx/menu.cpp src/wx/parts.cpp src/wx/keyboard.cpp src/wx/dialog.cpp src/wx/thumbnail.cpp \
  $PICTURE src/book/inflate.cpp src/ui/gfx.cpp src/ui/marks.cpp \
  src/ui/icons.cpp src/ui/fonts.cpp src/ui/settings.cpp src/ui/app_prefs.cpp src/ui/splash.cpp src/ui/memos.cpp src/ui/tasks.cpp \
  src/ui/records.cpp src/ui/text.cpp src/storage/card.cpp $FONT_DATA $STORE"

# Each test binary, one a line: "name: sources". test_store_memory is built
# without the sanitizers, since it counts operator new.
{
  echo "test_probe: test/host/test_probe.cpp src/probe/render.cpp"
  echo "test_refresh_probe: test/host/test_refresh_probe.cpp src/refresh_probe/refresh_probe.cpp src/probe/render.cpp"
  echo "test_ui: test/host/test_ui.cpp src/dev/dev_apps.cpp src/dev/dev_command.cpp $UI"
  echo "test_wx: test/host/test_wx.cpp $WX"
  echo "test_storage_probe: test/host/test_storage_probe.cpp src/storage_probe/records.cpp \
    src/storage_probe/store_tests.cpp src/storage_probe/fat_check.cpp src/storage_probe/rtc.cpp \
    src/storage_probe/probe_app.cpp src/storage/card.cpp src/probe/render.cpp"
  if [ "$RENDERS" -eq 0 ]; then
    echo "test_fontc: test/host/test_fontc.cpp"
    echo "test_wifi: test/host/test_wifi.cpp src/net/wifi_service.cpp src/ui/wifi.cpp"
    echo "test_web: test/host/test_web.cpp src/net/web_fetch.cpp src/net/web_service.cpp src/net/root_bundle.cpp \
      src/net/root_bundle_data.cpp src/book/inflate.cpp src/book/zip.cpp src/book/xml.cpp $WEB"
    echo "test_instapaper: test/host/test_instapaper.cpp $WEB src/net/web_fetch.cpp src/book/inflate.cpp src/book/zip.cpp \
      src/book/xml.cpp"
    echo "test_web_page: test/host/test_web_page.cpp src/net/web_fetch.cpp src/book/inflate.cpp src/book/zip.cpp \
      src/book/xml.cpp src/storage/card.cpp $WEB"
    echo "test_storage: test/host/test_storage.cpp src/storage/card.cpp src/storage/data_mount.cpp"
    echo "test_sdmmc_card: test/host/test_sdmmc_card.cpp src/storage/sdmmc_card.cpp src/storage/card.cpp"
    echo "test_store: test/host/test_store.cpp src/storage/card.cpp src/ui/records.cpp src/ui/settings.cpp $STORE"
    echo "test_backups: test/host/test_backups.cpp src/storage/card.cpp src/ui/records.cpp src/ui/settings.cpp $STORE"
    echo "test_sync: test/host/test_sync.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_sync_secure: test/host/test_sync_secure.cpp src/store/sync_secure.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_categories: test/host/test_categories.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_card_records: test/host/test_card_records.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_datebook: test/host/test_datebook.cpp src/ui/datebook.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_store_memory: test/host/test_store_memory.cpp src/storage/card.cpp src/ui/records.cpp $STORE"
    echo "test_power: test/host/test_power.cpp src/power/power.cpp src/power/crash_report.cpp"
    echo "test_drive: test/host/test_drive.cpp src/drive/drive_session.cpp src/drive/drive_records.cpp src/drive/fat_volume.cpp"
    echo "test_serial_log: test/host/test_serial_log.cpp src/log/serial_log.cpp"
    echo "test_dev: test/host/test_dev.cpp src/dev/dev_command.cpp"
    echo "test_book: test/host/test_book.cpp $BOOK src/picture/picture.cpp src/picture/codec_gif.cpp src/storage/card.cpp"
    echo "test_picture: test/host/test_picture.cpp $PICTURE src/book/inflate.cpp src/ui/gfx.cpp src/ui/fonts.cpp $FONT_DATA"
    echo "test_reader_layout: test/host/test_reader_layout.cpp src/ui/reader_layout.cpp src/ui/text.cpp src/ui/fonts.cpp \
      src/ui/gfx.cpp $FONT_DATA $BOOK src/picture/picture.cpp src/picture/codec_gif.cpp"
  fi
} > "$OUT/binaries.txt"

# obj SOURCE FLAVOUR: the object file a source compiles to, FLAVOUR san or
# nosan.
obj() { echo "$OBJ/$([ "$2" = nosan ] && echo nosan/)$(echo "$1" | tr / _).o"; }
flavour() { if [ "$1" = test_store_memory ]; then echo nosan; else echo san; fi; }

# Compile every source once, in parallel, the tests' own first (test_ui.cpp
# takes longest). A failing compile prints its errors whole.
while IFS=: read -r name srcs; do
  f=$(flavour "$name")
  for s in $srcs; do echo "$f $s $(obj "$s" "$f")"; done
done < "$OUT/binaries.txt" | sort -r -u > "$OUT/objects.txt"
# shellcheck disable=SC2016
if ! xargs -P "$JOBS" -n 3 sh -c '
  if [ "$1" = nosan ]; then f=$NOSAN; else f=$FLAGS; fi
  c++ $f -c -o "$3" "$2" 2>"$3.log" || { cat "$3.log" >&2; exit 1; }
' sh < "$OUT/objects.txt"; then
  echo "host_test.sh: compile failed" >&2
  exit 1
fi

# Link each test, in parallel.
while IFS=: read -r name srcs; do
  f=$(flavour "$name")
  objs=""
  for s in $srcs; do objs="$objs $(obj "$s" "$f")"; done
  echo "$f $OUT/$name$objs"
done < "$OUT/binaries.txt" > "$OUT/links.txt"
# shellcheck disable=SC2016
if ! xargs -P "$JOBS" -L 1 sh -c '
  if [ "$1" = nosan ]; then f=$NOSAN; else f=$FLAGS; fi
  bin=$2
  shift 2
  c++ $f -o "$bin" "$@" "$MBEDTLS_LIB" "$LUA_LIB" "$PICTURE_CODECS_LIB" 2>"$bin.log" || { cat "$bin.log" >&2; exit 1; }
' sh < "$OUT/links.txt"; then
  echo "host_test.sh: link failed" >&2
  exit 1
fi

if [ -n "$SHOTS" ]; then
  mkdir -p "$SHOTS"
  for family in $FAMILIES; do [ "$family" = classic ] || mkdir -p "$SHOTS/$family"; done
fi

# Run the tests in parallel. Each one's output (stdout and stderr) goes to
# its own log, and its exit status to a file beside it.
ORDER=""
start() {  # start LABEL COMMAND...: run COMMAND in the background as LABEL
  label=$1
  shift
  key=$(printf '%s' "$label" | tr -c 'a-z0-9_' '_')
  ORDER="$ORDER $key"
  echo "$label" > "$LOGS/$key.label"
  (
    set +e
    "$@" > "$LOGS/$key.txt" 2>&1
    echo $? > "$LOGS/$key.status"
  ) &
}
if [ "$RENDERS" -eq 0 ]; then
  start "test_fontc" "$OUT/test_fontc"
  start "fonts current" ./scripts/generate_fonts.sh --check
  start "base letters current" python3 tools/fonts/base_letters.py --check
  start "font workbench files" python3 -I tools/fonts/workbench/test_font_file.py
  start "root bundle current" python3 -I scripts/make_root_bundle.py --check
  start "sleep pictures current" python3 -I scripts/sleep_picture.py --check
fi
start "test_probe" "$OUT/test_probe" ${SHOTS:+"$SHOTS"}
start "test_refresh_probe" "$OUT/test_refresh_probe" ${SHOTS:+"$SHOTS"}
for family in $FAMILIES; do
  if [ "$family" = classic ]; then
    start "test_ui" "$OUT/test_ui" ${SHOTS:+"$SHOTS"}
  else
    start "test_ui ($family)" "$OUT/test_ui" --family "$family" ${SHOTS:+"$SHOTS/$family"}
  fi
done
if [ "$RENDERS" -eq 0 ]; then
  for t in test_wifi test_web test_instapaper test_web_page test_storage test_sdmmc_card test_store test_backups test_sync test_sync_secure test_categories test_card_records test_datebook test_store_memory test_power \
           test_drive test_serial_log test_dev test_book test_picture test_reader_layout; do
    start "$t" "$OUT/$t"
  done
fi
start "test_wx" "$OUT/test_wx" ${SHOTS:+"$SHOTS"}
start "test_storage_probe" "$OUT/test_storage_probe" ${SHOTS:+"$SHOTS"}
wait

failed=""
for key in $ORDER; do
  label=$(cat "$LOGS/$key.label")
  status=$(cat "$LOGS/$key.status" 2>/dev/null || echo 1)
  if [ "$status" -eq 0 ]; then
    echo "$label:"
  else
    echo "$label: FAILED (exit $status)"
    failed="$failed, $label"
  fi
  cat "$LOGS/$key.txt"
done
if [ -n "$failed" ]; then
  echo "host_test.sh: failed: ${failed#, }" >&2
  exit 1
fi
