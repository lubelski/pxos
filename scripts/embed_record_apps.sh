#!/bin/sh
# Writes src/ui/record_apps_data.cpp from apps/*.txt, the record apps'
# files (src/ui/record_schema.h), so the firmware holds them as text. Run
# it after changing one; the host tests check the two agree.
set -eu
cd "$(dirname "$0")/.."
{
  echo '// Made by scripts/embed_record_apps.sh from apps/*.txt. Do not edit.'
  echo '#include "record_schema.h"'
  echo 'namespace ui {'
  echo 'const char* const kRecordAppFiles[] = {'
  for f in apps/*.txt; do printf 'R"APP('; cat "$f"; echo ')APP",'; done
  echo '};'
  echo 'const int kRecordAppFileCount = sizeof(kRecordAppFiles) / sizeof(kRecordAppFiles[0]);'
  echo '}  // namespace ui'
} > src/ui/record_apps_data.cpp
