#!/usr/bin/env bash
# Builds the C interface, then runs the Swift tests. Opens no window. The end-to-end test
# with the simulator runs too when PXOS_SIM names its runner (scripts/e2e.sh sets it).
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app ]]; then
  export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
fi
scripts/build-rust.sh
swift build --quiet
swift test --quiet "$@"
