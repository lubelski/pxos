#!/bin/sh
# Compile the pixel fonts' glyph grids (fonts/<set>/*.txt: each family's four
# text styles, and the display digits) into src/ui/font_data.h and
# src/ui/font_data_<set>.cpp with tools/fonts/fontc.cpp, built here with the
# system C++ compiler. Nothing is downloaded. The generated files are
# committed; the firmware and the simulator build without running this. With
# --check, changes nothing and fails if the committed files are not what the
# grids compile to (the host tests run this). Never talks to a device. See
# docs/fonts.md.
set -eu
cd "$(dirname "$0")/.."
mkdir -p .pio/host
c++ -std=c++20 -O1 -Wall -Wextra -Werror -o .pio/host/fontc tools/fonts/fontc.cpp
if [ "${1:-}" = "--check" ]; then
  .pio/host/fontc --check fonts src/ui
else
  .pio/host/fontc fonts src/ui
fi
