#!/bin/sh
# Build the headless host simulator: the firmware's own sources, compiled with
# the system C++ compiler against the host stand-ins in sim/include/ and
# FreeInk's real BoardConfig.h and GrayscaleCapabilities.h. Writes seven
# runners to .pio/sim/:
#   x4sim           the organizer (src/main.cpp, src/ui/) as the firmware builds
#                   it: Mono, refreshes in the background with taps queued and
#                   drawn meanwhile, keypresses shown with a fast refresh
#   x4sim-gray      the same, built with -DX4_UI_RENDER_GRAY=1 (Gray4, which
#                   always refreshes blocking)
#   x4sim-blocking  built with -DX4_UI_ASYNC_REFRESH=0: every refresh blocks,
#                   and taps that start during one are merged or lost
#   x4sim-window    built with -DX4_UI_LINE_REFRESH_WINDOW=1: a keypress that
#                   changes one line refreshes only that line's band
#   x4sim-probe   the portrait touch probe (src/probe/probe_main.cpp)
#   x4sim-wx        WxOS, the second shell (src/wx/wx_main.cpp, docs/wxos.md):
#                   refreshes in the background, touch read meanwhile
#   x4sim-wx-blocking  WxOS built with -DX4_UI_ASYNC_REFRESH=0: every refresh
#                   blocks, and a tap that starts and ends inside one is lost
# The microSD slot is a model card (sim/sdmmc_card.cpp, test/host/fake_card.h)
# in place of src/storage/sdmmc_card.cpp, and the board's sleep calls are a
# model (sim/power_board.cpp) in place of src/power/board.cpp, and the card
# copy's worker runs in the main loop (sim/card_worker.cpp) in place of
# src/store/card_worker_esp32.cpp's task, and the sync link is a TCP socket
# to this computer (sim/sync_link.cpp) and the radio a model
# (sim/wifi_model.cpp), in place of src/net/wifi_esp32.cpp's Wi-Fi, and the
# web model sites (sim/web_model.cpp) in place of src/net/web_transport_esp32.cpp's
# connections, the web fetch run in the main loop (sim/web_worker.cpp), and
# the covers too (sim/cover_worker.cpp). Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/sim
OBJ=$OUT/obj
mkdir -p "$OBJ"
# Sync's pairing and sealed sessions run on the vendored mbedTLS
# (third_party/mbedtls), as the firmware's run on ESP-IDF's.
./scripts/build_mbedtls_host.sh
# Card apps' scripts run on the vendored Lua.
./scripts/build_lua_host.sh
# Pictures in books: the vendored JPEGDEC and PNGdec.
./scripts/build_picture_codecs_host.sh
LIBS=".pio/mbedtls/libpxos_mbedtls.a .pio/lua/libpxos_lua.a .pio/picture_codecs/libpxos_picture_codecs.a"
CXX="c++ -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Ithird_party/mbedtls/include -Ithird_party/mbedtls -DMBEDTLS_CONFIG_FILE=\"pxos_mbedtls_config.h\" \
  -Ithird_party/lua \
  -DFREEINK_DEVICE_X4PRO=1 -DBOARD_HAS_PSRAM -DEINK_DISPLAY_SINGLE_BUFFER_MODE=1 \
  -Isim/include -Isrc -Ithird_party/freeink-sdk/libs/hardware/BoardConfig/include \
  -Ithird_party/freeink-sdk/libs/display/FreeInkDisplay/include"

# Objects shared by the runners. The font data files are large; rebuild each only
# when it changes.
for f in sim/sim.cpp sim/littlefs.cpp sim/sdmmc_card.cpp sim/power_board.cpp src/storage/card.cpp src/storage/data_mount.cpp \
         src/probe/render.cpp src/ui/app.cpp src/ui/chrome.cpp src/ui/marks.cpp src/ui/fonts.cpp src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp src/ui/font_data_digits.cpp src/ui/font_data_drafts.cpp src/ui/font_data_glance.cpp src/ui/gfx.cpp src/ui/icons.cpp \
         src/ui/settings.cpp src/ui/app_prefs.cpp src/ui/prefs_index.cpp src/ui/app_preferences.cpp src/ui/records.cpp src/ui/memos.cpp src/ui/tasks.cpp src/ui/datebook.cpp src/ui/app_datebook.cpp src/ui/app_tasks.cpp src/ui/app_categories.cpp src/ui/calc.cpp src/ui/app_calc.cpp src/ui/app_clock.cpp src/ui/card_apps.cpp src/ui/card_state.cpp src/ui/script_vm.cpp src/ui/app_cards.cpp src/ui/app_script.cpp src/ui/card_fields.cpp src/ui/app_records.cpp src/ui/app_fonts.cpp src/ui/app_reader.cpp src/ui/app_reader_bars.cpp src/ui/app_reader_library.cpp src/ui/reader_covers.cpp src/ui/reader_pictures.cpp src/ui/app_reader_pictures.cpp src/ui/app_sleep_screen.cpp src/picture/picture.cpp src/picture/codec_gif.cpp src/picture/draw.cpp src/picture/sleep_pictures.cpp src/ui/reader_layout.cpp src/ui/reader_files.cpp src/ui/splash.cpp src/book/inflate.cpp src/book/zip.cpp src/book/xml.cpp src/book/epub.cpp src/book/card_books.cpp src/ui/app_sync.cpp src/ui/app_drive.cpp src/ui/files.cpp src/ui/app_files.cpp src/ui/app_scroll.cpp src/drive/drive_screens.cpp src/drive/drive_records.cpp src/drive/drive_session.cpp src/ui/app_dev.cpp src/dev/dev_command.cpp src/dev/dev_apps.cpp src/ui/timer.cpp src/ui/app_timer.cpp src/ui/app_buttons.cpp src/ui/text.cpp src/ui/keyboard.cpp src/power/power.cpp src/power/crash_report.cpp \
         src/store/record.cpp src/store/collection.cpp src/store/card_copy.cpp src/store/bench.cpp src/store/snapshot.cpp \
         src/store/import.cpp src/store/backups.cpp src/store/categories.cpp src/store/card_records.cpp src/store/sync.cpp src/store/outside.cpp src/store/sync_secure.cpp sim/card_worker.cpp sim/sync_link.cpp sim/wifi_model.cpp src/net/wifi_service.cpp src/ui/wifi.cpp src/ui/app_wifi.cpp sim/wifi_worker.cpp src/log/serial_log.cpp \
         src/net/web_fetch.cpp src/net/web_service.cpp sim/web_model.cpp sim/web_worker.cpp sim/cover_worker.cpp \
         src/web/html_page.cpp src/web/web_pages.cpp src/web/web_lists.cpp src/web/json.cpp src/web/instapaper.cpp src/ui/app_reader_web.cpp src/ui/app_browser.cpp src/ui/app_instapaper.cpp src/ui/reader_links.cpp \
         src/wx/shell.cpp src/wx/menu.cpp src/wx/parts.cpp src/wx/keyboard.cpp src/wx/dialog.cpp src/wx/thumbnail.cpp \
         src/picture/sleep/*.cpp; do
  o=$OBJ/$(echo "$f" | tr / _).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$0" -nt "$o" ] || [ -n "$(find sim/include src test/host -name '*.h' -newer "$o")" ]; then
    $CXX -c -o "$o" "$f"
  fi
done
# The picture code (src/picture/), both shells': decoding (GIF's here, JPEG's
# and PNG's in the codecs' library), drawing, and the sleep pictures, every one in src/picture/sleep/ built in.
PICTURES="$OBJ/src_picture_codec_gif.cpp.o $OBJ/src_picture_sleep_pictures.cpp.o $(for f in src/picture/sleep/*.cpp; do printf '%s ' "$OBJ/$(echo "$f" | tr / _).o"; done)"
# The model microSD card is shared: sim.cpp sets its mode from --sd-card.
SHARED="$OBJ/sim_sim.cpp.o $OBJ/sim_wifi_model.cpp.o $OBJ/src_probe_render.cpp.o $OBJ/sim_sdmmc_card.cpp.o $OBJ/src_storage_card.cpp.o"
UI="$OBJ/src_ui_app.cpp.o $OBJ/src_ui_chrome.cpp.o $OBJ/src_ui_marks.cpp.o $OBJ/src_ui_fonts.cpp.o $OBJ/src_ui_font_data_classic.cpp.o $OBJ/src_ui_font_data_thin.cpp.o $OBJ/src_ui_font_data_compact.cpp.o $OBJ/src_ui_font_data_block.cpp.o \
  $OBJ/src_ui_font_data_digits.cpp.o $OBJ/src_ui_font_data_drafts.cpp.o $OBJ/src_ui_font_data_glance.cpp.o $OBJ/src_ui_gfx.cpp.o \
  $OBJ/src_ui_icons.cpp.o $OBJ/src_ui_settings.cpp.o $OBJ/src_ui_app_prefs.cpp.o $OBJ/src_ui_prefs_index.cpp.o $OBJ/src_ui_app_preferences.cpp.o $OBJ/src_ui_records.cpp.o $OBJ/src_ui_memos.cpp.o \
  $OBJ/src_ui_tasks.cpp.o $OBJ/src_ui_datebook.cpp.o $OBJ/src_ui_app_datebook.cpp.o $OBJ/src_ui_app_tasks.cpp.o $OBJ/src_ui_app_categories.cpp.o $OBJ/src_ui_calc.cpp.o $OBJ/src_ui_app_calc.cpp.o $OBJ/src_ui_app_clock.cpp.o $OBJ/src_ui_card_apps.cpp.o $OBJ/src_ui_card_state.cpp.o $OBJ/src_ui_script_vm.cpp.o $OBJ/src_ui_app_cards.cpp.o $OBJ/src_ui_app_script.cpp.o $OBJ/src_ui_card_fields.cpp.o $OBJ/src_ui_app_records.cpp.o $OBJ/src_ui_app_fonts.cpp.o $OBJ/src_ui_app_reader.cpp.o $OBJ/src_ui_app_reader_bars.cpp.o $OBJ/src_ui_app_reader_library.cpp.o $OBJ/src_ui_reader_covers.cpp.o $OBJ/src_ui_reader_pictures.cpp.o $OBJ/src_ui_app_reader_pictures.cpp.o $OBJ/src_ui_app_sleep_screen.cpp.o $OBJ/src_picture_picture.cpp.o $OBJ/src_picture_draw.cpp.o $PICTURES $OBJ/src_ui_reader_layout.cpp.o $OBJ/src_ui_reader_files.cpp.o $OBJ/src_ui_splash.cpp.o \
  $OBJ/src_book_inflate.cpp.o $OBJ/src_book_zip.cpp.o $OBJ/src_book_xml.cpp.o $OBJ/src_book_epub.cpp.o $OBJ/src_book_card_books.cpp.o $OBJ/src_ui_app_sync.cpp.o $OBJ/src_ui_app_drive.cpp.o $OBJ/src_ui_files.cpp.o $OBJ/src_ui_app_files.cpp.o $OBJ/src_ui_app_scroll.cpp.o $OBJ/src_drive_drive_screens.cpp.o $OBJ/src_drive_drive_records.cpp.o $OBJ/src_drive_drive_session.cpp.o $OBJ/src_ui_app_dev.cpp.o $OBJ/src_dev_dev_command.cpp.o $OBJ/src_dev_dev_apps.cpp.o $OBJ/src_ui_timer.cpp.o $OBJ/src_ui_app_timer.cpp.o $OBJ/src_ui_app_buttons.cpp.o \
  $OBJ/src_ui_text.cpp.o $OBJ/src_ui_keyboard.cpp.o $OBJ/sim_littlefs.cpp.o $OBJ/src_storage_data_mount.cpp.o \
  $OBJ/src_power_power.cpp.o $OBJ/src_power_crash_report.cpp.o $OBJ/sim_power_board.cpp.o $OBJ/src_store_record.cpp.o $OBJ/src_store_collection.cpp.o \
  $OBJ/src_store_card_copy.cpp.o $OBJ/src_store_bench.cpp.o $OBJ/src_store_snapshot.cpp.o \
  $OBJ/src_store_import.cpp.o $OBJ/src_store_backups.cpp.o $OBJ/src_store_categories.cpp.o $OBJ/src_store_card_records.cpp.o $OBJ/sim_card_worker.cpp.o \
  $OBJ/src_store_sync.cpp.o $OBJ/src_store_outside.cpp.o $OBJ/src_store_sync_secure.cpp.o $OBJ/sim_sync_link.cpp.o \
  $OBJ/src_net_wifi_service.cpp.o $OBJ/src_ui_wifi.cpp.o $OBJ/src_ui_app_wifi.cpp.o $OBJ/sim_wifi_worker.cpp.o $OBJ/src_log_serial_log.cpp.o \
  $OBJ/src_net_web_fetch.cpp.o $OBJ/src_net_web_service.cpp.o $OBJ/sim_web_model.cpp.o $OBJ/sim_web_worker.cpp.o $OBJ/sim_cover_worker.cpp.o \
  $OBJ/src_web_html_page.cpp.o $OBJ/src_web_web_pages.cpp.o $OBJ/src_web_web_lists.cpp.o $OBJ/src_web_json.cpp.o $OBJ/src_web_instapaper.cpp.o $OBJ/src_ui_app_reader_web.cpp.o $OBJ/src_ui_app_browser.cpp.o $OBJ/src_ui_app_instapaper.cpp.o $OBJ/src_ui_reader_links.cpp.o"

$CXX -o "$OUT/x4sim" src/main.cpp $SHARED $UI $LIBS
$CXX -DX4_UI_RENDER_GRAY=1 -o "$OUT/x4sim-gray" src/main.cpp $SHARED $UI $LIBS
$CXX -DX4_UI_ASYNC_REFRESH=0 -o "$OUT/x4sim-blocking" src/main.cpp $SHARED $UI $LIBS
$CXX -DX4_UI_LINE_REFRESH_WINDOW=1 -o "$OUT/x4sim-window" src/main.cpp $SHARED $UI $LIBS
$CXX -o "$OUT/x4sim-probe" src/probe/probe_main.cpp $SHARED
# WxOS (docs/wxos.md): its own glue and shell, with the store, the fonts,
# the drawing layer and the data that PxOS's shell shares.
WX="$OBJ/src_wx_shell.cpp.o $OBJ/src_wx_menu.cpp.o $OBJ/src_wx_parts.cpp.o $OBJ/src_wx_keyboard.cpp.o $OBJ/src_wx_dialog.cpp.o $OBJ/src_wx_thumbnail.cpp.o \
  $OBJ/src_picture_picture.cpp.o $OBJ/src_picture_draw.cpp.o $PICTURES $OBJ/src_book_inflate.cpp.o \
  $OBJ/src_ui_gfx.cpp.o $OBJ/src_ui_marks.cpp.o $OBJ/src_ui_icons.cpp.o $OBJ/src_ui_fonts.cpp.o $OBJ/src_ui_font_data_classic.cpp.o \
  $OBJ/src_ui_font_data_thin.cpp.o $OBJ/src_ui_font_data_compact.cpp.o $OBJ/src_ui_font_data_block.cpp.o \
  $OBJ/src_ui_font_data_digits.cpp.o $OBJ/src_ui_font_data_drafts.cpp.o $OBJ/src_ui_font_data_glance.cpp.o \
  $OBJ/src_ui_settings.cpp.o $OBJ/src_ui_app_prefs.cpp.o $OBJ/src_ui_splash.cpp.o $OBJ/src_ui_records.cpp.o $OBJ/src_ui_memos.cpp.o $OBJ/src_ui_tasks.cpp.o \
  $OBJ/src_ui_text.cpp.o $OBJ/sim_littlefs.cpp.o $OBJ/src_storage_data_mount.cpp.o $OBJ/src_power_power.cpp.o $OBJ/sim_power_board.cpp.o \
  $OBJ/src_store_record.cpp.o $OBJ/src_store_collection.cpp.o $OBJ/src_store_card_copy.cpp.o $OBJ/src_store_bench.cpp.o \
  $OBJ/src_store_snapshot.cpp.o $OBJ/src_store_import.cpp.o $OBJ/src_store_backups.cpp.o $OBJ/src_store_categories.cpp.o \
  $OBJ/src_store_card_records.cpp.o $OBJ/src_store_sync.cpp.o $OBJ/src_store_outside.cpp.o $OBJ/src_log_serial_log.cpp.o"
$CXX -o "$OUT/x4sim-wx" src/wx/wx_main.cpp $SHARED $WX $LIBS
$CXX -DX4_UI_ASYNC_REFRESH=0 -o "$OUT/x4sim-wx-blocking" src/wx/wx_main.cpp $SHARED $WX $LIBS
echo "built $OUT/x4sim $OUT/x4sim-gray $OUT/x4sim-blocking $OUT/x4sim-window $OUT/x4sim-probe $OUT/x4sim-wx $OUT/x4sim-wx-blocking"
