#!/usr/bin/env bash
# Draws PxOS Desktop's window, PxOS Sync's panel and menu bar icon, and the Versions window
# to PNG files with sample memos, without
# opening a window or taking focus: build/renders/ (and the sample store in
# build/render-data/, made fresh each run). Never reads the real data folder.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app ]]; then
  export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
fi
scripts/build-rust.sh
OUT="${1:-build/renders}"
swift build --quiet --product PxOSRender
BIN="$(swift build --show-bin-path)/PxOSRender"
# Stamp the real SDK, as bundle.sh does, so SwiftUI draws with the current look.
STAMPED=build/PxOSRender
xcrun vtool -set-build-version macos 27.0 "$(xcrun --sdk macosx --show-sdk-version)" -replace -output "$STAMPED" "$BIN"
codesign --force --sign - "$STAMPED" 2>/dev/null
"$STAMPED" "$OUT" build/render-data
