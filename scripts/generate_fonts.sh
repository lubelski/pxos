#!/bin/sh
# Regenerate src/ui/fonts.h and src/ui/fonts.cpp from Inter 4.1. Downloads the
# pinned release once into .pio/fonts/ (ignored by git), checks its SHA-256,
# builds tools/fontgen.cpp with the system C++ compiler, and runs it. The
# generated files are committed; the firmware and the simulator build without
# running this. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

URL=https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
SHA256=9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e
DIR=.pio/fonts
mkdir -p "$DIR"
if [ ! -f "$DIR/Inter-4.1.zip" ]; then
  curl -fL -o "$DIR/Inter-4.1.zip.part" "$URL"
  mv "$DIR/Inter-4.1.zip.part" "$DIR/Inter-4.1.zip"
fi
echo "$SHA256  $DIR/Inter-4.1.zip" | shasum -a 256 -c -
for face in Regular Medium SemiBold Bold; do
  unzip -o -j -q "$DIR/Inter-4.1.zip" "extras/ttf/Inter-$face.ttf" -d "$DIR"
done

c++ -std=c++20 -O2 -w -o "$DIR/fontgen" tools/fontgen.cpp
"$DIR/fontgen" "$DIR" src/ui
