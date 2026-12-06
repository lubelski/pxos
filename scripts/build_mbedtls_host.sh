#!/bin/sh
# Build the vendored mbedTLS files (third_party/mbedtls/, VENDORED.md) into a
# static library for the builds that run on this computer: the host tests
# and the simulator, which run the firmware's sync pairing and session code.
# The firmware links ESP-IDF's own mbedTLS of the same version instead.
# Writes .pio/mbedtls/libpxos_mbedtls.a; rebuilds only what changed.
# Prints the flags a C++ file that includes mbedTLS headers needs, when
# given --cflags.
set -eu
cd "$(dirname "$0")/.."

M=third_party/mbedtls
CFLAGS_M="-I$M/include -I$M -DMBEDTLS_CONFIG_FILE=\"pxos_mbedtls_config.h\""
if [ "${1:-}" = "--cflags" ]; then
  echo "$CFLAGS_M"
  exit 0
fi
OUT=.pio/mbedtls
mkdir -p "$OUT/obj"
OBJS=""
for f in "$M"/library/*.c; do
  o=$OUT/obj/$(basename "$f" .c).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$M/pxos_mbedtls_config.h" -nt "$o" ]; then
    cc -std=c99 -O2 -c -I"$M/include" -I"$M" -DMBEDTLS_CONFIG_FILE='"pxos_mbedtls_config.h"' -o "$o" "$f"
  fi
  OBJS="$OBJS $o"
done
rm -f "$OUT/libpxos_mbedtls.a"
ar rcs "$OUT/libpxos_mbedtls.a" $OBJS
