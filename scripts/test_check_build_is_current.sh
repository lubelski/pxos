#!/bin/sh
# Offline test of check_build_is_current.sh: a header with the tree's build
# id passes, an older id and a missing header fail with the command to run.
# Run by scripts/sim_test.sh. Reads git; writes only a temporary folder.
set -eu
cd "$(dirname "$0")/.."

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
failures=0
header() { printf '#pragma once\n#define X4_BUILD_ID "%s"\n' "$1" > "$tmp/x4_build_id.h"; }
check() {  # check NAME EXPECTED_EXIT MESSAGE
  set +e
  ./scripts/check_build_is_current.sh "$tmp/x4_build_id.h" 2> "$tmp/err"
  got=$?
  set -e
  if [ "$got" -eq "$2" ] && { [ -z "$3" ] || grep -q -F "$3" "$tmp/err"; }; then
    echo "pass  check_build_is_current: $1"
  else
    echo "FAIL  check_build_is_current: $1 exited $got, expected $2 with \"$3\""
    sed 's/^/      /' "$tmp/err"
    failures=$((failures + 1))
  fi
}

header "$(./scripts/build_id.sh)"
check "current build" 0 ""
header "b1 0000000"
check "older build" 1 'built as "b1 0000000"'
check "older build names the command" 1 "Run: ./scripts/build.sh"
rm "$tmp/x4_build_id.h"
check "no build" 1 "Run: ./scripts/build.sh"
[ "$failures" -eq 0 ]
