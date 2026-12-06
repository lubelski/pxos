#!/usr/bin/env bash
# Builds and signs the Mac programs into build/: build/PxOS Desktop.app and build/PxOS Sync.app.
# Installs nothing and launches nothing. Releases are by hand from the repo for now: no updater, no notarization.
#
# Environment, all optional:
#   PXOS_MAC_VERSION           The version to show. Defaults to 0.1.
#   PXOS_MAC_SIGNING_IDENTITY  The signing identity. See "Sign" below for the default.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app ]]; then
  export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
fi
scripts/build-rust.sh
swift build -c release --arch arm64
BIN_DIR="$(swift build -c release --arch arm64 --show-bin-path)"

MIN_OS=27.0
SDK_VERSION="$(xcrun --sdk macosx --show-sdk-version)"
VERSION="${PXOS_MAC_VERSION:-0.1}"
BUILD_NUMBER="$(git rev-list --count HEAD 2>/dev/null || echo 1)"
GIT_COMMIT="$(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
if [[ -n "$(git status --porcelain 2>/dev/null)" ]]; then GIT_COMMIT="$GIT_COMMIT-dirty"; fi

# Sign with the first of: PXOS_MAC_SIGNING_IDENTITY, a Developer ID Application certificate,
# ad hoc.
DEVELOPER_ID="$(security find-identity -v -p codesigning 2>/dev/null | awk -F'"' '/Developer ID Application/ { print $2; exit }')"
IDENTITY="${PXOS_MAC_SIGNING_IDENTITY:-${DEVELOPER_ID:--}}"
SIGN=(codesign --force --sign "$IDENTITY")
if [[ "$IDENTITY" != "-" ]]; then SIGN+=(--options runtime --timestamp); fi

# bundle <executable> <display name> <bundle id> <icon> <LSUIElement true|false> [extra plist keys] [entitlements]
bundle() {
  local exe="$1" name="$2" id="$3" icon="$4" agent="$5" extra="${6:-}" entitlements="${7:-}"
  local app="build/$name.app"
  rm -rf "$app"
  mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
  cp "$BIN_DIR/$exe" "$app/Contents/MacOS/$exe"
  # SwiftPM writes the deployment target into the binary's SDK field, which turns on the
  # compatibility look for older apps: stamp the SDK it was built with.
  xcrun vtool -set-build-version macos "$MIN_OS" "$SDK_VERSION" -replace \
    -output "$app/Contents/MacOS/$exe" "$app/Contents/MacOS/$exe"
  local stamped
  stamped="$(xcrun vtool -show-build "$app/Contents/MacOS/$exe" | awk '$1 == "sdk" { print $2 }')"
  [[ "$stamped" == "$SDK_VERSION" ]] || { echo "error: $exe is stamped with SDK '$stamped'" >&2; exit 1; }
  # The icon, compiled with absolute paths (actool's daemon resolves relative ones against
  # whatever folder it was started in).
  local tmp
  tmp="$(mktemp -d)"
  if ! xcrun actool "$PWD/Resources/$icon.icon" --compile "$PWD/$app/Contents/Resources" \
    --platform macosx --minimum-deployment-target "$MIN_OS" --app-icon "$icon" \
    --output-partial-info-plist "$tmp/icon.plist" --errors --warnings \
    --output-format human-readable-text >"$tmp/actool.log" 2>&1; then
    cat "$tmp/actool.log" >&2
    exit 1
  fi
  rm -rf "$tmp"
  cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>$name</string>
  <key>CFBundleDisplayName</key><string>$name</string>
  <key>CFBundleIdentifier</key><string>$id</string>
  <key>CFBundleExecutable</key><string>$exe</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleIconFile</key><string>$icon</string>
  <key>CFBundleIconName</key><string>$icon</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$BUILD_NUMBER</string>
  <key>PxOSGitCommit</key><string>$GIT_COMMIT</string>
  <key>LSMinimumSystemVersion</key><string>$MIN_OS</string>
  <key>LSUIElement</key><$agent/>
  <key>NSHighResolutionCapable</key><true/>
  $extra
</dict>
</plist>
PLIST
  if [[ -n "$entitlements" ]]; then
    "${SIGN[@]}" --entitlements "$PWD/Resources/$entitlements" "$app"
  else
    "${SIGN[@]}" "$app"
  fi
  codesign --verify --deep --strict "$app"
  echo "built $app ($VERSION, build $BUILD_NUMBER, signed ${IDENTITY:0:20})"
}

bundle pxos-desktop "PxOS Desktop" dev.lubelski.pxos-desktop pxos-desktop false
# PxOS Sync: in the menu bar only, and it listens on the local network for the device and
# advertises itself there (Bonjour, _pxos-sync._tcp) so the device finds it. It reads the
# calendars the person chooses, for Datebook on the device (the usage string macOS's prompt
# shows, and the entitlement the hardened runtime needs).
bundle pxos-sync "PxOS Sync" dev.lubelski.pxos-sync pxos-sync true \
  "<key>NSLocalNetworkUsageDescription</key><string>PxOS Sync listens on your local network for your PxOS device, and announces itself there, so the device can find this Mac and sync its memos with it.</string><key>NSBonjourServices</key><array><string>_pxos-sync._tcp</string></array><key>NSCalendarsFullAccessUsageDescription</key><string>PxOS Sync reads the calendars you choose and shows them in Datebook on your PxOS device. It never changes them.</string>" \
  pxos-sync.entitlements
