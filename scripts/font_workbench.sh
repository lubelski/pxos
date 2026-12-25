#!/bin/sh
# The font workbench: a local web page for trying small changes to the pixel
# fonts (kerning pairs, a glyph's pixels and advance) at the panel's pixels,
# and saving them into this checkout's fonts/<set>/<style>.txt as plain
# edits (docs/fonts.md, "The font workbench"). Serves on 127.0.0.1 only and
# prints the address; Python's standard library, nothing downloaded. It
# never commits and never talks to a device.
#
# Usage: font_workbench.sh [--port N]   (default 8765; 0 picks a free port)
set -eu
cd "$(dirname "$0")/.."
exec python3 -I tools/fonts/workbench/server.py "$@"
