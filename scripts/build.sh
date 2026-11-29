#!/bin/sh
# Build the firmware with the project-local toolchain. Writes nothing outside
# the repository: Python lives in .venv/, PlatformIO in .pio-core/.
# Never flashes or opens a serial port.
set -eu
cd "$(dirname "$0")/.."

PYTHON="${PYTHON:-python3.11}"
if [ ! -x .venv/bin/pio ]; then
  "$PYTHON" -m venv .venv
  .venv/bin/pip install --disable-pip-version-check -r requirements.txt
fi
git submodule update --init third_party/freeink-sdk

.venv/bin/pio run -e x4pro
./scripts/package.sh
