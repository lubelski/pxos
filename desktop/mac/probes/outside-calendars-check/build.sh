#!/bin/zsh
# Builds the probe with its Info.plist embedded (the usage strings a privacy prompt needs),
# into build/ beside it. Running it without --request asks macOS for nothing.
set -euo pipefail
cd "${0:A:h}"
mkdir -p build
swiftc -O main.swift -o build/outside-calendars-check \
  -Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker Info.plist
codesign --force --sign - build/outside-calendars-check
echo "built build/outside-calendars-check"
