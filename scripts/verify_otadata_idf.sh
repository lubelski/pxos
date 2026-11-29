#!/bin/sh
# Check otadata images with ESP-IDF's own C code, compiled for the host.
#
# Downloads, from a pinned ESP-IDF tag, the bootloader's otadata functions
# (bootloader_common_ota_select_crc/_valid/_get_active_otadata/_select_otadata),
# the otadata struct and state enum, and the host build of esp_rom_crc32_le.
# Compiles them with a small driver and prints, for each 8 KB otadata file,
# what the bootloader would boot.
#
# Usage: scripts/verify_otadata_idf.sh OTADATA.bin [...]
# Needs network (raw.githubusercontent.com) and cc. Never talks to a device.
set -eu
IDF_REF="${IDF_REF:-v5.5.1}"
BASE="https://raw.githubusercontent.com/espressif/esp-idf/$IDF_REF/components"
[ $# -ge 1 ] || { echo "usage: $0 OTADATA.bin [...]" >&2; exit 2; }

SRC=$(mktemp -d)   # downloaded IDF files
WORK=$(mktemp -d)  # generated driver and binary
trap 'rm -rf "$SRC" "$WORK"' EXIT

curl -sfL -o "$SRC/loader.c" "$BASE/bootloader_support/src/bootloader_common_loader.c"
curl -sfL -o "$SRC/parts.h"  "$BASE/bootloader_support/include/esp_flash_partitions.h"
curl -sfL -o "$SRC/crc.c"    "$BASE/esp_rom/linux/esp_rom_crc.c"

{
  cat <<'EOF'
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define ESP_LOGD(...) ((void)0)
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
uint32_t esp_rom_crc32_le(uint32_t crc, uint8_t const *buf, uint32_t len);
EOF
  # The state enum and the entry struct, verbatim from the IDF header.
  awk '/^typedef enum \{/{buf=""; grab=1} grab{buf=buf $0 "\n"} /esp_ota_img_states_t;/{print buf; grab=0}' "$SRC/parts.h"
  awk '/OTA selection structure/{grab=1} grab{print} /esp_ota_select_entry_t;/{grab=0}' "$SRC/parts.h"
  echo 'int bootloader_common_select_otadata(const esp_ota_select_entry_t *two_otadata, bool *valid_two_otadata, bool max);'
  # The bootloader functions, verbatim from the IDF source.
  awk '/^(uint32_t|bool|int) bootloader_common_(ota_select_crc|ota_select_invalid|ota_select_valid|select_otadata|get_active_otadata)\(/{grab=1} grab{print} grab&&/^\}/{grab=0; print ""}' "$SRC/loader.c"
  cat <<'EOF'
int main(int argc, char **argv) {
    int rc = 0;
    for (int f = 1; f < argc; f++) {
        FILE *fp = fopen(argv[f], "rb");
        static uint8_t buf[0x2000];
        if (!fp || fread(buf, 1, sizeof buf, fp) != sizeof buf) { printf("%s: cannot read 8 KB\n", argv[f]); rc = 1; continue; }
        fclose(fp);
        esp_ota_select_entry_t two[2];
        memcpy(&two[0], buf, sizeof two[0]);
        memcpy(&two[1], buf + 0x1000, sizeof two[1]);
        for (int i = 0; i < 2; i++)
            printf("%s: sector %d seq 0x%08x state 0x%08x crc 0x%08x idf_crc 0x%08x valid %d\n", argv[f], i,
                   two[i].ota_seq, two[i].ota_state, two[i].crc, bootloader_common_ota_select_crc(&two[i]),
                   bootloader_common_ota_select_valid(&two[i]));
        int a = bootloader_common_get_active_otadata(two);
        if (a < 0) printf("%s: no valid entry, boots factory or ota_0\n", argv[f]);
        else printf("%s: active sector %d, boots ota_%u (2 OTA slots)\n", argv[f], a, (two[a].ota_seq - 1) % 2);
    }
    return rc;
}
EOF
} > "$WORK/check.c"

printf '#include <stdint.h>\n' > "$WORK/esp_rom_crc.h"
grep -q 'bootloader_common_get_active_otadata(esp_ota' "$WORK/check.c" || { echo "extraction failed" >&2; exit 1; }
cc -std=c11 -Wall -Werror -o "$WORK/check" "$WORK/check.c" "$SRC/crc.c" -I"$WORK"
echo "ESP-IDF $IDF_REF"
"$WORK/check" "$@"
