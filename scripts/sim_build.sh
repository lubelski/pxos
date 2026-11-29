#!/bin/sh
# Build the headless host simulator: the firmware's own src/main.cpp and
# src/probe/render.cpp, compiled with the system C++ compiler against the
# host stand-ins in sim/include/ and FreeInk's real BoardConfig.h.
# Writes .pio/sim/x4sim. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

git submodule update --init third_party/freeink-sdk
OUT=.pio/sim
mkdir -p "$OUT"
c++ -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -DFREEINK_DEVICE_X4PRO=1 -DBOARD_HAS_PSRAM -DEINK_DISPLAY_SINGLE_BUFFER_MODE=1 \
  -Isim/include -Ithird_party/freeink-sdk/libs/hardware/BoardConfig/include \
  -o "$OUT/x4sim" sim/sim.cpp src/main.cpp src/probe/render.cpp
echo "built $OUT/x4sim"
