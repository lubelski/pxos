#!/bin/sh
# Build and run the probe's host tests with the system C++ compiler. With an
# argument, also writes the probe screens as portrait PNGs into that folder.
# Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

OUT=.pio/host
mkdir -p "$OUT"
c++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -o "$OUT/test_probe" test/host/test_probe.cpp src/probe/render.cpp
if [ $# -gt 0 ]; then mkdir -p "$1"; fi
"$OUT/test_probe" "$@"
