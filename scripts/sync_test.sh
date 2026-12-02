#!/bin/sh
# The shared sync suite (sync-tests/, docs/sync.md): builds the simulator
# and the Rust desktop, runs the desktop's tests (which read the shared
# format files, as the firmware's host test test_sync does), then every
# session script in sync-tests/sessions/ with the firmware's record store in
# the simulator as the device and pxos-desktop as the desktop, over TCP on
# this computer, after checking that C and Swift can link and call the
# desktop library. Arguments: session scripts to run instead of all of them.
# Needs cargo: Homebrew's rustup is found if it is not on PATH. Never talks
# to a device, and listens on 127.0.0.1 only.
set -eu
cd "$(dirname "$0")/.."

if ! command -v cargo >/dev/null 2>&1 && [ -d /opt/homebrew/opt/rustup/bin ]; then
  PATH="/opt/homebrew/opt/rustup/bin:$PATH"
fi

./scripts/sim_build.sh
(cd desktop && cargo test --quiet && cargo build --quiet)
# The C interface called from C and from Swift (desktop/pxos-desktop-c).
./desktop/pxos-desktop-c/check/check.sh
# The Mac programs' Swift tests, and the simulator's device syncing through their core.
if command -v xcodebuild >/dev/null 2>&1; then
  ./desktop/mac/scripts/test.sh
  ./desktop/mac/scripts/e2e.sh
fi
python3 sync-tests/run_sessions.py .pio/sim/x4sim desktop/target/debug/pxos-desktop "$@"
# The Sync app on the device: sessions started by tapping Sync, the Mac
# found through the simulator's model of the DNS-SD lookup, every step and
# failure on screen (dist/sync-app/).
python3 sync-tests/run_sync_app.py .pio/sim/x4sim desktop/target/debug/pxos-desktop
