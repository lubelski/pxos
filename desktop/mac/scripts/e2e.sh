#!/usr/bin/env bash
# The end-to-end check: the firmware's record store in the headless simulator syncs with the
# listener run through the Swift core (ListenerRunner), over TCP on this Mac, with no window.
# Builds the simulator and the C interface, then runs the Swift tests with PXOS_SIM set.
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$(cd ../.. && pwd)"
"$REPO/scripts/sim_build.sh" >/dev/null
PXOS_SIM="$REPO/.pio/sim/x4sim" scripts/test.sh --filter EndToEndTests
