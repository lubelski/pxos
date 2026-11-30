#!/bin/sh
# Fail unless the build id compiled into a firmware build is the id the tree
# has now (scripts/build_id.sh). package.sh runs it first, so a build left
# over from an older commit, or from before an edit, is never packaged under
# the new commit. Usage: check_build_is_current.sh [header]; the header
# defaults to the organizer's, .pio/build/x4pro/generated/x4_build_id.h.
# Reads files and git only.
set -eu
cd "$(dirname "$0")/.."

HEADER=${1:-.pio/build/x4pro/generated/x4_build_id.h}
if [ ! -f "$HEADER" ]; then
  echo "No build to package: $HEADER is missing. Run: ./scripts/build.sh" >&2
  exit 1
fi
built=$(sed -n 's/^#define X4_BUILD_ID "\(.*\)"$/\1/p' "$HEADER")
now=$(./scripts/build_id.sh)
if [ "$built" != "$now" ]; then
  echo "The build is stale: it was built as \"$built\", and the tree is now \"$now\"." >&2
  echo "Packaging it would label its images with source they were not built from. Run: ./scripts/build.sh" >&2
  exit 1
fi
