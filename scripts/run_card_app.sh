#!/bin/sh
# Run a card app (docs/card-apps.md) in the simulator and save its screen:
#   ./scripts/run_card_app.sh FOLDER [STEPS]
# FOLDER is the app's, apps/counter say; STEPS, a file of simulator steps
# (docs/simulator.md) that go on from the app being open, in Developer
# mode, so that `0:SERIAL:dev press bottom` and the like work. Writes
# launcher.png, app.png, end.png and log.txt to dist/card-app/. The app's
# card and what it keeps are new each time. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
APP=$(cd "$1" && pwd)
KEY=$(basename "$APP")
[ -x .pio/sim/x4sim ] || ./scripts/sim_build.sh
OUT=dist/card-app
rm -rf "$OUT"
mkdir -p "$OUT/card/pxos/apps"
cp -R "$APP" "$OUT/card/pxos/apps/$KEY"
{
  # Into Developer mode, as that scenario gets there.
  sed '/^@COUNTER@$/,$d' sim/scenarios/ui-card-apps.txt
  echo "0:SERIAL:dev home"
  echo "0:WAIT:^ui: shown screen=launcher page=1/1 overlay=none"
  echo "0:SHOT:launcher.png"
  echo "0:SERIAL:dev open $KEY"
  echo "0:WAIT:^ui: shown screen=(card:|launcher .*overlay=alert)"
  echo "0:SHOT:app.png"
  [ $# -lt 2 ] || cat "$2"
  echo "2000:SHOT:end.png"
  echo "0:QUIT"
} > "$OUT/steps.txt"
status=0
(cd "$OUT" && "$ROOT/.pio/sim/x4sim" --script-file steps.txt --card-dir card > log.txt 2> errors.txt) || status=$?
grep -E "^ui: card (app|icon app)=" "$OUT/log.txt" || true
[ "$status" -eq 0 ] || cat "$OUT/errors.txt" >&2
echo "$OUT/launcher.png $OUT/app.png $OUT/end.png $OUT/log.txt"
exit "$status"
