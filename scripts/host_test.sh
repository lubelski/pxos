#!/bin/sh
# Build and run the host tests with the system C++ compiler: the touch probe's
# (test_probe), the refresh probe's (test_refresh_probe), the organizer
# shell's (test_ui) and the microSD card checks' (test_storage). With an argument, also writes their screens as portrait
# PNGs into that folder. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/host
mkdir -p "$OUT"
FLAGS="-std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined"
c++ $FLAGS -o "$OUT/test_probe" test/host/test_probe.cpp src/probe/render.cpp
c++ $FLAGS -o "$OUT/test_refresh_probe" test/host/test_refresh_probe.cpp src/refresh_probe/refresh_probe.cpp \
  src/probe/render.cpp
c++ $FLAGS -o "$OUT/test_ui" test/host/test_ui.cpp src/probe/render.cpp src/ui/app.cpp src/ui/chrome.cpp \
  src/ui/fonts.cpp src/ui/gfx.cpp src/ui/icons.cpp src/ui/settings.cpp src/ui/records.cpp src/ui/memos.cpp \
  src/ui/text.cpp src/ui/keyboard.cpp src/storage/card.cpp
c++ $FLAGS -o "$OUT/test_storage" test/host/test_storage.cpp src/storage/card.cpp
if [ $# -gt 0 ]; then mkdir -p "$1"; fi
echo "test_probe:"
"$OUT/test_probe" "$@"
echo "test_refresh_probe:"
"$OUT/test_refresh_probe" "$@"
echo "test_ui:"
"$OUT/test_ui" "$@"
echo "test_storage:"
"$OUT/test_storage"
