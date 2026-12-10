#!/bin/sh
# Time script apps beside native ones on this host (test/host/bench_script.cpp).
# Never talks to a device.
set -eu
cd "$(dirname "$0")/.."
./scripts/build_lua_host.sh
OUT=.pio/host
mkdir -p "$OUT"
# The organizer's sources, as draw_bench.sh lists them.
SRCS=$(sed -n '/bench_draw.cpp src/,/^"\$OUT/p' scripts/draw_bench.sh | tr ' ' '\n' | grep '^src/.*\.cpp$')
# shellcheck disable=SC2086
c++ -std=c++20 -Os -Wall -Wextra -Werror -DX4_UI_SCRIPT_APPS=1 -Ithird_party/lua -o "$OUT/bench_script" \
  test/host/bench_script.cpp $SRCS src/ui/app_script.cpp src/ui/script_vm.cpp .pio/lua/libpxos_lua.a
"$OUT/bench_script"
