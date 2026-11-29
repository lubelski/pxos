#!/bin/sh
# Run the simulator's scripted cases and check them. Each case is a script in
# sim/scenarios/ whose WAIT steps are the assertions: a WAIT that never
# matches fails the run. Screenshots, logs, and the host test's reference
# renders go to dist/sim/ (or the folder given as the argument). Screens that
# have a host-test counterpart must match it byte for byte.
# Headless: no window, no SDL. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=${1:-dist/sim}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

./scripts/sim_build.sh
./scripts/host_test.sh "$OUT/host" >"$OUT/host-tests.txt"

failures=0
run() {  # run NAME [x4sim options]
  name=$1
  shift
  if (cd "$OUT" && "$ROOT/.pio/sim/x4sim" --script-file "$ROOT/sim/scenarios/$name.txt" "$@" \
        >"$name.log" 2>"$name.err"); then
    echo "pass  $name"
  else
    echo "FAIL  $name (exit $?)"
    sed 's/^/      /' "$OUT/$name.err"
    failures=$((failures + 1))
  fi
}
same() {  # same SIM_PNG HOST_PNG
  if cmp -s "$OUT/$1" "$OUT/host/$2"; then
    echo "pass  $1 = host $2"
  else
    echo "FAIL  $1 differs from host $2"
    failures=$((failures + 1))
  fi
}
count() {  # count FILE PATTERN EXPECTED
  n=$(grep -c -E "$2" "$OUT/$1" || true)
  if [ "$n" -eq "$3" ]; then
    echo "pass  $1 has $3 line(s) matching $2"
  else
    echo "FAIL  $1 has $n line(s) matching $2, expected $3"
    failures=$((failures + 1))
  fi
}

# expect NAME CODE MESSAGE SCRIPT [x4sim options]: the run must exit CODE and
# print a stderr line matching MESSAGE. Covers rejected input and the
# non-zero exits documented in sim/sim.cpp.
expect() {
  name=$1 code=$2 msg=$3 steps=$4
  shift 4
  set +e
  (cd "$OUT" && "$ROOT/.pio/sim/x4sim" --script "$steps" "$@" >"cli-$name.log" 2>"cli-$name.err")
  got=$?
  set -e
  if [ "$got" -eq "$code" ] && grep -q -E "$msg" "$OUT/cli-$name.err"; then
    echo "pass  cli-$name exits $code"
  else
    echo "FAIL  cli-$name exited $got, expected $code with stderr matching $msg"
    sed 's/^/      /' "$OUT/cli-$name.err"
    failures=$((failures + 1))
  fi
}

run five-hits
run miss
run home-reset
run done-reset
run tap-during-refresh
run mirrored --touch-truth S--

same five-hits-0-start.png probe-0-start.png
same five-hits-2-two-hits.png probe-2-two-hits.png
same five-hits-5-done.png probe-5-done-ok.png
same home-reset-after-home.png probe-0-start.png
same mirrored-5-done.png probe-5-done-mirrored.png

# One full refresh per pass and one fast refresh per accepted tap, nothing else.
count five-hits.err 'quit full_refreshes=1 fast_refreshes=5$' 1
count home-reset.err 'quit full_refreshes=2 fast_refreshes=3$' 1
count done-reset.err 'quit full_refreshes=2 fast_refreshes=6$' 1
count tap-during-refresh.err 'quit full_refreshes=1 fast_refreshes=2$' 1
count tap-during-refresh.log '^probe: (tap|ignored) ' 3
count five-hits.log '^probe: boot board=xteink_x4_pro controller=6 promoted=1 panel=800x480 portrait=480x800$' 1
count five-hits.log '^probe: touch gt911_ack=0x5d sdk_map=S-Y .*matches_de19f15=1 ' 1

BOOT='0:WAIT:^probe: session n=1 why=boot'
expect tap-not-a-number 2 'bad TAP' '0:TAP:1x,2'
expect tap-negative 2 'bad TAP' '0:TAP:-1,5'
expect tap-u32-max 2 'TAP off the screen' '0:TAP:4294967295,5'
expect tap-past-u32 2 'bad TAP' '0:TAP:4294967296,5'
expect tap-hold-past-u32 2 'bad TAP' '0:TAP:5,5,99999999999999999999'
expect tap-x-off 2 'TAP off the screen' '0:TAP:480,0'
expect tap-y-off 2 'TAP off the screen' '0:TAP:0,800'
expect time-past-u32 2 'bad step' '99999999999999999999:QUIT'
expect home-not-a-number 2 'bad HOME' '0:HOME:+80'
expect max-ms-too-big 2 'bad --max-ms' '0:QUIT' --max-ms 2147483648
expect wait-timeout-not-a-number 2 'bad --wait-timeout-ms' '0:QUIT' --wait-timeout-ms 12a
expect due-overflow 2 'step 2 due time passes' "$BOOT;4294967295:QUIT"
expect release-overflow 2 'step 2 release time passes' "$BOOT;0:TAP:10,10,4294967295"
expect invalid-regex 2 'bad WAIT pattern' '0:WAIT:('
expect wait-timeout 1 'WAIT timed out' "$BOOT;0:WAIT:^never$" --wait-timeout-ms 1000
expect no-quit 3 'no QUIT before --max-ms' "$BOOT" --max-ms 5000

if [ "$failures" -ne 0 ]; then
  echo "$failures failure(s). Output in $OUT"
  exit 1
fi
echo "all simulator checks passed. Output in $OUT"
