#!/bin/sh
# Compile the Palm-like 3x fonts' glyph grids (fonts/palm3x/*.txt) into
# src/ui/palm3x_fonts.h and src/ui/palm3x_fonts.cpp with tools/palm3x/fontc.cpp,
# built here with the system C++ compiler. Nothing is downloaded. The
# generated files are committed; the firmware and the simulator build
# without running this. With --check, changes nothing and fails if the
# committed files are not what the grids compile to (the host tests run
# this). Never talks to a device. See docs/fonts.md.
set -eu
cd "$(dirname "$0")/.."
mkdir -p .pio/host
c++ -std=c++20 -O1 -Wall -Wextra -Werror -o .pio/host/palm3x_fontc tools/palm3x/fontc.cpp
if [ "${1:-}" = "--check" ]; then
  .pio/host/palm3x_fontc --check fonts/palm3x src/ui
else
  .pio/host/palm3x_fontc fonts/palm3x src/ui
fi
