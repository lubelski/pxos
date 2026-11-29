#!/bin/sh
# Regenerate src/ui/fonts.h and src/ui/fonts.cpp from Inter 4.1. Downloads the
# pinned Inter and FreeType releases once into .pio/fonts/ (ignored by git),
# checks their SHA-256, builds FreeType and tools/fontgen.cpp with the system
# compilers, and runs fontgen. FreeType is used here only, under the FreeType
# License; nothing of it goes into the firmware. The generated files are
# committed; the firmware and the simulator build without running this.
# Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

DIR=.pio/fonts
mkdir -p "$DIR"

# fetch FILE URL SHA256: download once, then check the hash every run.
fetch() {
  if [ ! -f "$DIR/$1" ]; then
    curl -fL -o "$DIR/$1.part" "$2"
    mv "$DIR/$1.part" "$DIR/$1"
  fi
  echo "$3  $DIR/$1" | shasum -a 256 -c -
}

fetch Inter-4.1.zip https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip \
  9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e
for face in Regular Medium SemiBold Bold; do
  unzip -o -j -q "$DIR/Inter-4.1.zip" "extras/ttf/Inter-$face.ttf" -d "$DIR"
done

FT_VERSION=2.13.3
fetch freetype-$FT_VERSION.tar.xz https://download.savannah.gnu.org/releases/freetype/freetype-$FT_VERSION.tar.xz \
  0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289
FT=$DIR/freetype-$FT_VERSION
rm -rf "$FT" "$DIR/ftobj"
tar -xJf "$DIR/freetype-$FT_VERSION.tar.xz" -C "$DIR"
mkdir -p "$DIR/ftobj"
# Only what the modules in tools/fontgen-ftmodule.h need: TrueType and its
# tables, the auto-hinter, and the 1-bit and anti-aliased rasterizers.
for src in base/ftsystem.c base/ftinit.c base/ftdebug.c base/ftbase.c base/ftbitmap.c base/ftmm.c gzip/ftgzip.c \
           truetype/truetype.c sfnt/sfnt.c autofit/autofit.c psnames/psnames.c raster/raster.c smooth/smooth.c; do
  cc -O2 -w -DFT2_BUILD_LIBRARY '-DFT_CONFIG_MODULES_H="fontgen-ftmodule.h"' -Itools -I"$FT/include" \
    -c "$FT/src/$src" -o "$DIR/ftobj/$(basename "$src" .c).o"
done

c++ -std=c++20 -O2 -w -I"$FT/include" -o "$DIR/fontgen" tools/fontgen.cpp "$DIR"/ftobj/*.o
"$DIR/fontgen" "$DIR" src/ui
