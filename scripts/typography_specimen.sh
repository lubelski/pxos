#!/bin/sh
# Typography experiment (branch opus/typography-experiment, not merged):
# renders the organizer's text roles in 1-bit with several candidate fonts
# into dist/typography/. Downloads the pinned fonts and FreeType once into
# .pio/typography/ (ignored by git) and checks their SHA-256. No font file is
# committed. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."

DIR=.pio/typography
OUT=dist/typography
mkdir -p "$DIR" "$OUT"

fetch() {
  if [ ! -f "$DIR/$1" ]; then
    curl -fL -o "$DIR/$1.part" "$2"
    mv "$DIR/$1.part" "$DIR/$1"
  fi
  echo "$3  $DIR/$1" | shasum -a 256 -c -
}

# Inter 4.1 (SIL OFL 1.1), as scripts/generate_fonts.sh.
fetch Inter-4.1.zip https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip \
  9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e
for face in Regular Medium SemiBold Bold; do
  unzip -o -j -q "$DIR/Inter-4.1.zip" "extras/ttf/Inter-$face.ttf" -d "$DIR"
done

# DejaVu 2.37 (Bitstream Vera licence, and public domain changes).
fetch dejavu-fonts-ttf-2.37.tar.bz2 \
  https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2 \
  fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7
tar -xjf "$DIR/dejavu-fonts-ttf-2.37.tar.bz2" -C "$DIR"
cp "$DIR/dejavu-fonts-ttf-2.37/ttf/DejaVuSans.ttf" "$DIR/dejavu-fonts-ttf-2.37/ttf/DejaVuSans-Bold.ttf" "$DIR"

# Ubuntu font family 0.83 (Ubuntu Font Licence 1.0).
fetch ubuntu-font-family-0.83.zip https://assets.ubuntu.com/v1/0cef8205-ubuntu-font-family-0.83.zip \
  61a2b342526fd552f19fef438bb9211a8212de19ad96e32a1209c039f1d68ecf
for face in R M B; do
  unzip -o -j -q "$DIR/ubuntu-font-family-0.83.zip" "ubuntu-font-family-0.83/Ubuntu-$face.ttf" -d "$DIR"
done

# X.Org's Adobe 75 and 100 dpi bitmap fonts 1.0.4 (Adobe/DEC permissive
# notice, in each tarball's COPYING).
fetch font-adobe-75dpi-1.0.4.tar.xz https://www.x.org/releases/individual/font/font-adobe-75dpi-1.0.4.tar.xz \
  1281a62dbeded169e495cae1a5b487e1f336f2b4d971d92911c59c103999b911
fetch font-adobe-100dpi-1.0.4.tar.xz https://www.x.org/releases/individual/font/font-adobe-100dpi-1.0.4.tar.xz \
  b67aff445e056328d53f9732d39884f55dd8d303fc25af3dbba33a8ba35a9ccf
for dpi in 75 100; do
  rm -rf "$DIR/${dpi}dpi"
  mkdir -p "$DIR/${dpi}dpi"
  tar -xJf "$DIR/font-adobe-${dpi}dpi-1.0.4.tar.xz" -C "$DIR"
  cp "$DIR/font-adobe-${dpi}dpi-1.0.4/"helv*.bdf "$DIR/${dpi}dpi/"
done

# FreeType 2.13.3 (FTL), built as scripts/generate_fonts.sh builds it.
FT_VERSION=2.13.3
fetch freetype-$FT_VERSION.tar.xz https://download.savannah.gnu.org/releases/freetype/freetype-$FT_VERSION.tar.xz \
  0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289
FT=$DIR/freetype-$FT_VERSION
if [ ! -f "$DIR/ftobj/smooth.o" ]; then
  rm -rf "$FT" "$DIR/ftobj"
  tar -xJf "$DIR/freetype-$FT_VERSION.tar.xz" -C "$DIR"
  mkdir -p "$DIR/ftobj"
  for src in base/ftsystem.c base/ftinit.c base/ftdebug.c base/ftbase.c base/ftbitmap.c base/ftmm.c gzip/ftgzip.c \
             truetype/truetype.c sfnt/sfnt.c autofit/autofit.c psnames/psnames.c raster/raster.c smooth/smooth.c; do
    cc -O2 -w -DFT2_BUILD_LIBRARY '-DFT_CONFIG_MODULES_H="fontgen-ftmodule.h"' -Itools -I"$FT/include" \
      -c "$FT/src/$src" -o "$DIR/ftobj/$(basename "$src" .c).o"
  done
fi

c++ -std=c++20 -O2 -Wall -I"$FT/include" -o "$DIR/specimen" tools/typography/specimen.cpp "$DIR"/ftobj/*.o
"$DIR/specimen" "$DIR" tools/typography/pixel-skeleton.txt "$OUT"
