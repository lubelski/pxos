#!/bin/sh
# Calls the library from outside Rust: builds the static library, then a C
# program (check.c) and a Swift package (../swift-check, through an
# XCFramework when xcodebuild is there) that link it and call it. Run by
# scripts/sync_test.sh. Writes only under desktop/target/.
set -eu
cd "$(dirname "$0")/../.."
if ! command -v cargo >/dev/null 2>&1 && [ -d /opt/homebrew/opt/rustup/bin ]; then
  PATH="/opt/homebrew/opt/rustup/bin:$PATH"
fi
cargo build --quiet --release -p pxos-desktop-c
OUT=target/c-check
rm -rf "$OUT"
mkdir -p "$OUT"
# Linked by the .a's path, so the program needs no library at run time.
cc -std=c11 -Wall -Wextra -Werror -o "$OUT/check" pxos-desktop-c/check/check.c \
  -Ipxos-desktop-c/include target/release/libpxos_desktop_c.a -lpthread
"$OUT/check" "$OUT/store"

if command -v swift >/dev/null 2>&1 && command -v xcodebuild >/dev/null 2>&1; then
  # The route a Mac app takes: an XCFramework of the static library and
  # its header, as a binary target of a Swift package.
  rm -rf swift-check/PxOSDesktopC.xcframework
  xcodebuild -create-xcframework -library target/release/libpxos_desktop_c.a \
    -headers pxos-desktop-c/include -output swift-check/PxOSDesktopC.xcframework >/dev/null
  (cd swift-check && swift build --quiet --scratch-path ../target/swift-check)
  target/swift-check/debug/pxos-desktop-swift-check "$OUT/swift-store"
else
  echo "swift check skipped: no swift or xcodebuild"
fi
