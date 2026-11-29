#!/bin/sh
# Build the headless host simulator: the firmware's own sources, compiled with
# the system C++ compiler against the host stand-ins in sim/include/ and
# FreeInk's real BoardConfig.h and GrayscaleCapabilities.h. Writes three
# runners to .pio/sim/:
#   x4sim         the organizer (src/main.cpp, src/ui/) in the default Mono mode
#   x4sim-gray    the same, built with -DX4_UI_RENDER_GRAY=1 (Gray4)
#   x4sim-probe   the portrait touch probe (src/probe/probe_main.cpp)
# Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/sim
OBJ=$OUT/obj
mkdir -p "$OBJ"
CXX="c++ -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -DFREEINK_DEVICE_X4PRO=1 -DBOARD_HAS_PSRAM -DEINK_DISPLAY_SINGLE_BUFFER_MODE=1 \
  -Isim/include -Isrc -Ithird_party/freeink-sdk/libs/hardware/BoardConfig/include \
  -Ithird_party/freeink-sdk/libs/display/FreeInkDisplay/include"

# Objects shared by the runners. fonts.cpp is large; rebuild it only when it
# changes.
for f in sim/sim.cpp src/probe/render.cpp src/ui/app.cpp src/ui/chrome.cpp src/ui/fonts.cpp src/ui/gfx.cpp \
         src/ui/icons.cpp src/ui/settings.cpp; do
  o=$OBJ/$(echo "$f" | tr / _).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$0" -nt "$o" ] || [ -n "$(find sim/include src -name '*.h' -newer "$o")" ]; then
    $CXX -c -o "$o" "$f"
  fi
done
SHARED="$OBJ/sim_sim.cpp.o $OBJ/src_probe_render.cpp.o"
UI="$OBJ/src_ui_app.cpp.o $OBJ/src_ui_chrome.cpp.o $OBJ/src_ui_fonts.cpp.o $OBJ/src_ui_gfx.cpp.o \
  $OBJ/src_ui_icons.cpp.o $OBJ/src_ui_settings.cpp.o"

$CXX -o "$OUT/x4sim" src/main.cpp $SHARED $UI
$CXX -DX4_UI_RENDER_GRAY=1 -o "$OUT/x4sim-gray" src/main.cpp $SHARED $UI
$CXX -o "$OUT/x4sim-probe" src/probe/probe_main.cpp $SHARED
echo "built $OUT/x4sim $OUT/x4sim-gray $OUT/x4sim-probe"
