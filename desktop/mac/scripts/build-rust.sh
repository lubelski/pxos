#!/usr/bin/env bash
# Builds the Rust library's C interface (../pxos-desktop-c) as a static library and wraps it
# with its header in build/PxOSDesktopC.xcframework, the binary target Package.swift names.
# Every other script runs it first. Writes only under build/ and ../target/.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app ]]; then
  export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
fi
if ! command -v cargo >/dev/null 2>&1 && [[ -d /opt/homebrew/opt/rustup/bin ]]; then
  PATH="/opt/homebrew/opt/rustup/bin:$PATH"
fi
(cd .. && cargo build --quiet --release -p pxos-desktop-c)
LIB=../target/release/libpxos_desktop_c.a
OUT=build/PxOSDesktopC.xcframework
# Rebuilt only when the library or the header changed.
if [[ -d "$OUT" && "$OUT" -nt "$LIB" && "$OUT" -nt ../pxos-desktop-c/include/pxos_desktop.h ]]; then
  exit 0
fi
rm -rf "$OUT"
mkdir -p build
xcodebuild -create-xcframework -library "$LIB" -headers ../pxos-desktop-c/include -output "$OUT" >/dev/null
