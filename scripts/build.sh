#!/bin/sh
# Build the firmware, PxOS, the Drive image and WxOS, with the project-local toolchain. Writes nothing outside
# the repository: Python lives in .venv/, PlatformIO in .pio-core/.
# A git worktree shares the main checkout's .pio-core/ (see docs/build.md).
# Never flashes or opens a serial port.
set -eu
cd "$(dirname "$0")/.."

PYTHON="${PYTHON:-python3.11}"
if [ ! -x .venv/bin/pio ]; then
  "$PYTHON" -m venv .venv
  .venv/bin/pip install --disable-pip-version-check -r requirements.txt
fi

# Worktrees share one PlatformIO toolchain (about 5 GB) in the main checkout,
# found through git's common directory, and link it here as .pio-core so
# every .pio-core/ path in the scripts and docs still works. A worktree that
# already has its own .pio-core/ folder keeps using it.
COMMON=$(cd "$(git rev-parse --git-common-dir)" && pwd -P)
MAIN=$(dirname "$COMMON")
if [ "$(basename "$COMMON")" = .git ] && [ "$MAIN" != "$(pwd -P)" ] &&
   { [ -L .pio-core ] || [ ! -e .pio-core ]; }; then
  mkdir -p "$MAIN/.pio-core"
  ln -sfn "$MAIN/.pio-core" .pio-core
  # Point PlatformIO at the real path, so nothing it installs records this
  # worktree's path.
  export PLATFORMIO_CORE_DIR="$MAIN/.pio-core"
fi

# The images: the organizer (app0), the Drive image (app1,
# docs/drive.md), and WxOS, the second shell, which flash.sh --wxos writes
# to app0 in PxOS's place (docs/wxos.md). package.sh checks and packages
# them all.
.venv/bin/pio run -e x4pro -e x4pro-drive -e x4pro-wx
./scripts/package.sh
