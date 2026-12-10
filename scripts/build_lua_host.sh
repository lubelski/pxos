#!/bin/sh
# Build the vendored Lua (third_party/lua/, VENDORED.md) into a static
# library for the host tests and the simulator: .pio/lua/libpxos_lua.a,
# rebuilding only what changed. The firmware compiles Lua itself (platformio.ini).
set -eu
cd "$(dirname "$0")/.."

L=third_party/lua
OUT=.pio/lua
mkdir -p "$OUT/obj"
OBJS=""
for f in "$L"/*.c; do
  o=$OUT/obj/$(basename "$f" .c).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ -n "$(find "$L" -name '*.h' -newer "$o")" ]; then
    cc -std=c99 -Os -c -I"$L" -o "$o" "$f"
  fi
  OBJS="$OBJS $o"
done
rm -f "$OUT/libpxos_lua.a"
# shellcheck disable=SC2086
ar rcs "$OUT/libpxos_lua.a" $OBJS
