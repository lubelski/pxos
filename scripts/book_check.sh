#!/bin/sh
# Builds tools/books/book_check.cpp with the sanitizers and runs it over
# the EPUB files or folders given (docs/reader.md, "Checking real books").
# Reads the books only; writes nothing but the binary.
#   ./scripts/book_check.sh [--quiet-names] DIR-OR-FILE...
set -eu
cd "$(dirname "$0")/.."
OUT=.pio/host
mkdir -p "$OUT"
# A picture's size is read as a chapter loads (src/picture/picture.h).
./scripts/build_picture_codecs_host.sh
c++ -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -o "$OUT/book_check" tools/books/book_check.cpp \
  src/book/inflate.cpp src/book/zip.cpp src/book/xml.cpp src/book/epub.cpp \
  src/picture/picture.cpp src/picture/codec_gif.cpp \
  src/ui/reader_layout.cpp src/ui/text.cpp src/ui/fonts.cpp src/ui/gfx.cpp \
  src/ui/font_data_classic.cpp src/ui/font_data_thin.cpp src/ui/font_data_compact.cpp src/ui/font_data_block.cpp \
  src/ui/font_data_digits.cpp src/ui/font_data_drafts.cpp .pio/picture_codecs/libpxos_picture_codecs.a
exec "$OUT/book_check" "$@"
