#!/usr/bin/env bash
# Redraws both programs' icons, Resources/pxos-desktop.icon and Resources/pxos-sync.icon, from
# Sources/PxOSUI/AppIconDrawing.swift, and their pictures in docs/ with the system's glass
# (Icon Composer's ictool). bundle.sh compiles the icons itself. Writes files only.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app ]]; then
  export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
fi
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
xcrun swiftc -O -o "$WORK/render-icon" scripts/icon/main.swift Sources/PxOSUI/AppIconDrawing.swift
"$WORK/render-icon" Resources
ICTOOL="$DEVELOPER_DIR/../Applications/Icon Composer.app/Contents/Executables/ictool"
mkdir -p docs
for p in pxos-desktop pxos-sync; do
  if [[ -x "$ICTOOL" ]]; then
    "$ICTOOL" "Resources/$p.icon" --export-image --output-file "docs/$p-icon.png" \
      --platform macOS --rendition Default --width 256 --height 256 --scale 1 >/dev/null
    echo "Drew docs/$p-icon.png"
  fi
done
# The menu bar icon's states, drawn by the render tool, for the docs.
if [[ -f build/renders/menu-bar-icon.png ]]; then
  cp build/renders/menu-bar-icon.png docs/menu-bar-icon.png
  echo "Copied docs/menu-bar-icon.png"
else
  echo "note: run scripts/render.sh first to refresh docs/menu-bar-icon.png" >&2
fi
