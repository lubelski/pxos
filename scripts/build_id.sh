#!/bin/sh
# Print the build id the firmware shows on the launcher and in its boot line:
# "b<commit count> <short hash>", with "+" after the hash when tracked files
# differ from HEAD (dist/ aside). For example "b58 0dde9f2" or "b58 0dde9f2+".
# Run by scripts/pio_build_id.py at each firmware build. Reads git only.
set -eu
cd "$(dirname "$0")/.."
count=$(git rev-list --count HEAD)
hash=$(git rev-parse --short=7 HEAD)
dirty=
if [ -n "$(git status --porcelain --untracked-files=no -- . ':!dist')" ]; then dirty=+; fi
echo "b$count $hash$dirty"
