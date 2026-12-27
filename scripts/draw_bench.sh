#!/bin/sh
# Time the organizer's screens, and WxOS's memo, as they draw on this host
# (test/host/bench_draw.cpp), optimized for size as the firmware is (-Os),
# without sanitizers. For comparing one version of the drawing code with
# another; host times are not device times. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/host
mkdir -p "$OUT"
./scripts/build_lua_host.sh
./scripts/build_picture_codecs_host.sh
c++ -std=c++20 -Os -Wall -Wextra -Werror -Ithird_party/lua -o "$OUT/bench_draw" test/host/bench_draw.cpp src/ui/app.cpp \
  src/ui/chrome.cpp src/ui/marks.cpp src/ui/fonts.cpp src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp src/ui/font_data_digits.cpp src/ui/font_data_glance.cpp src/ui/font_data_drafts.cpp src/ui/gfx.cpp src/ui/icons.cpp src/ui/settings.cpp src/ui/app_prefs.cpp src/ui/prefs_index.cpp src/ui/app_preferences.cpp src/ui/records.cpp \
  src/ui/memos.cpp src/ui/tasks.cpp src/ui/app_tasks.cpp src/ui/app_categories.cpp src/ui/calc.cpp src/ui/app_calc.cpp src/ui/app_clock.cpp src/ui/card_apps.cpp src/ui/card_state.cpp src/ui/script_vm.cpp src/ui/app_cards.cpp src/ui/app_script.cpp src/ui/card_fields.cpp src/ui/app_records.cpp src/ui/app_fonts.cpp src/ui/app_reader.cpp src/ui/app_reader_bars.cpp src/ui/app_reader_library.cpp src/ui/app_reader_web.cpp src/ui/app_browser.cpp src/ui/reader_links.cpp src/ui/reader_covers.cpp src/ui/reader_pictures.cpp src/ui/app_reader_pictures.cpp src/ui/app_sleep_screen.cpp src/ui/reader_layout.cpp src/ui/reader_files.cpp src/ui/datebook.cpp src/ui/app_datebook.cpp src/book/inflate.cpp src/book/zip.cpp src/book/xml.cpp src/book/epub.cpp src/book/card_books.cpp src/ui/app_sync.cpp src/ui/app_drive.cpp src/ui/files.cpp src/ui/app_files.cpp src/ui/app_scroll.cpp src/drive/drive_screens.cpp src/drive/drive_records.cpp src/drive/drive_session.cpp src/ui/app_dev.cpp src/ui/timer.cpp src/ui/app_timer.cpp src/ui/app_buttons.cpp src/ui/text.cpp src/ui/keyboard.cpp src/ui/wifi.cpp src/ui/app_wifi.cpp \
  src/storage/card.cpp src/store/record.cpp \
  src/store/collection.cpp src/store/card_copy.cpp src/store/bench.cpp src/store/snapshot.cpp src/store/import.cpp \
  src/store/backups.cpp src/store/categories.cpp src/store/card_records.cpp src/store/outside.cpp \
  src/wx/shell.cpp src/wx/menu.cpp src/wx/parts.cpp src/wx/keyboard.cpp src/wx/dialog.cpp src/wx/thumbnail.cpp \
  src/web/html_page.cpp src/web/web_pages.cpp src/web/web_lists.cpp src/net/web_fetch.cpp \
  src/picture/picture.cpp src/picture/codec_gif.cpp src/picture/draw.cpp src/picture/sleep_pictures.cpp src/picture/sleep/*.cpp src/ui/splash.cpp .pio/lua/libpxos_lua.a .pio/picture_codecs/libpxos_picture_codecs.a
"$OUT/bench_draw"
