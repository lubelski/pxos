#!/bin/sh
# Replace the vendored FreeInk SDK code in third_party/freeink-sdk/ with the
# upstream files at COMMIT, and rewrite the record in VENDORED.md.
#
#   ./scripts/update-vendored-freeink-sdk.sh COMMIT
#
# COMMIT is a full 40-character commit hash, a branch, or a tag upstream
# (GitHub does not serve abbreviated hashes).
# Fetches upstream into a temporary folder that is deleted on exit. Changes
# nothing outside third_party/freeink-sdk/. Review the result with git diff,
# then build and test before committing.
#
# The vendored copy holds pristine upstream files. If VENDORED.md lists local
# patches, this script stops: reapply them by hand after the update and list
# them again, or remove them from the list first.
set -eu
cd "$(dirname "$0")/.."

UPSTREAM=https://github.com/Free-Ink/freeink-sdk.git
DEST=third_party/freeink-sdk
RECORD=$DEST/VENDORED.md
# What the firmware and simulator use, plus the license files. Each library's
# own test/ folder is left out (host tests for the SDK, not built here).
PATHS="LICENSE NOTICE
libs/hardware/BoardConfig
libs/hardware/XteinkDetect
libs/hardware/InputManager
libs/display/FreeInkDisplay"

if [ $# -ne 1 ]; then
  echo "usage: $0 COMMIT" >&2
  exit 2
fi
WANT=$1

if [ -f "$RECORD" ]; then
  patches=$(sed -n '/^## Local patches$/,/^## /p' "$RECORD" | sed '1d;/^## /d;/^$/d')
  if [ "$patches" != "None." ]; then
    echo "$RECORD lists local patches. Reapply them by hand after updating;" >&2
    echo "see the \"Local patches\" section there. Nothing was changed." >&2
    exit 1
  fi
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM
git -C "$TMP" init -q
git -C "$TMP" fetch -q --depth 1 "$UPSTREAM" "$WANT"
git -C "$TMP" -c advice.detachedHead=false checkout -q FETCH_HEAD
COMMIT=$(git -C "$TMP" rev-parse HEAD)
DATE=$(git -C "$TMP" log -1 --format=%cs)

for p in $PATHS; do
  if [ ! -e "$TMP/$p" ]; then
    echo "upstream $COMMIT has no $p. Nothing was changed." >&2
    exit 1
  fi
done

rm -rf "$DEST"
mkdir -p "$DEST"
for p in $PATHS; do
  mkdir -p "$DEST/$(dirname "$p")"
  cp -R "$TMP/$p" "$DEST/$p"
  rm -rf "$DEST/$p/test"
done

{
  echo "# Vendored FreeInk SDK"
  echo
  echo "These files are copied unchanged from the FreeInk SDK. They are not a"
  echo "git submodule. Do not edit them in place without listing the change"
  echo "under \"Local patches\" below."
  echo
  echo "- Upstream: https://github.com/Free-Ink/freeink-sdk"
  echo "- Commit: \`$COMMIT\` ($DATE)"
  echo "- License: MIT. See \`LICENSE\` and \`NOTICE\` in this folder."
  echo "- Updated with: \`./scripts/update-vendored-freeink-sdk.sh <commit>\`"
  echo
  echo "## Paths copied"
  echo
  echo "Each path is copied from the upstream repository root to the same path"
  echo "here. Each library's own \`test/\` folder is left out."
  echo
  for p in $PATHS; do echo "- \`$p\`"; done
  echo
  echo "## Local patches"
  echo
  echo "None."
  echo
  echo "## Rule"
  echo
  echo "Any change to a file in this folder, other than this record, is a local"
  echo "patch. List each one above with the file, what changed, and why. The"
  echo "update script refuses to run while patches are listed, so that an update"
  echo "never drops one silently."
} > "$RECORD"

echo "vendored FreeInk SDK $COMMIT ($DATE) into $DEST"
