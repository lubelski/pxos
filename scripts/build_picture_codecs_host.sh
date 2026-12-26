#!/bin/sh
# Build the vendored picture decoders (third_party/jpegdec/,
# third_party/pngdec/, each with a VENDORED.md) into a static library for the
# host tests and the simulator: .pio/picture_codecs/libpxos_picture_codecs.a,
# rebuilding only what changed. Like the other vendored code, it is built
# without the sanitizers. The decoders compile through the two files of
# src/picture/ that include them (codec_jpeg.cpp, codec_png.cpp), so their
# settings are those files'. The firmware compiles them itself
# (platformio.ini).
set -eu
cd "$(dirname "$0")/.."

Z=third_party/pngdec/src
OUT=.pio/picture_codecs
mkdir -p "$OUT/obj"
NEWEST_HEADER=$(ls -t third_party/jpegdec/src/* $Z/*.h $Z/*.inl src/picture/codecs.h src/store/memory.h | head -1)
OBJS=""
build() {  # build SOURCE COMPILER FLAGS...
  src=$1
  shift
  o=$OUT/obj/$(echo "$src" | tr / _).o
  if [ ! -f "$o" ] || [ "$src" -nt "$o" ] || [ "$NEWEST_HEADER" -nt "$o" ]; then
    "$@" -c -o "$o" "$src"
  fi
  OBJS="$OBJS $o"
}
for f in "$Z"/*.c; do build "$f" cc -std=c99 -O2 -w -I"$Z"; done
for f in src/picture/codec_jpeg.cpp src/picture/codec_png.cpp; do build "$f" c++ -std=c++20 -O2 -w -I"$Z"; done
rm -f "$OUT/libpxos_picture_codecs.a"
# shellcheck disable=SC2086
ar rcs "$OUT/libpxos_picture_codecs.a" $OBJS
