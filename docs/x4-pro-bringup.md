# X4 Pro bring-up

What the firmware assumes about the device, and how to get it onto one
without losing the stock firmware. The coordinator has read one unit's chip,
security state, flash, and otadata, and booted the hello-world build from
`app1` on it (2026-11-29).

## What the image does

`dist/firmware.bin` from `build.sh` is now the organizer, v0.1
([launcher.md](launcher.md)). The portrait touch probe builds as the
`x4pro-probe` env ([build.md](build.md#other-builds)), and the steps below
were written for it. [touch-probe.md](touch-probe.md) describes its screens,
its log lines, and the manual test. The probe, step by step (the organizer
shares steps 1 and 2, and uses the SDK's touch mapping as is):

1. Drives the power latch high (GPIO1) through `BoardConfig::holdPowerRails()`.
2. Probes the panel controller. X4 Pro batches carry an SSD1677, UC8179, or
   UC8279. The probe bit-bangs the display pins and reads the controller ID.
3. Brings up the GT911 through FreeInk's `InputManager`, with the touch
   mapping set to identity so the log gets raw controller coordinates.
4. Draws five numbered targets on a 480x800 portrait screen, then gives one
   fast refresh per accepted tap. It logs over USB CDC at 115200. The USB
   product string is `X4Pro_Organizer_Probe`.

It does not touch SD, NVS, frontlight, Wi-Fi, BLE, or the battery gauge.

The hello-world build (`05d2508`) drew "Hello world" in the native 800x480
frame and a square at framebuffer (0,0). With the device upright the square
showed in the upper-right corner.

## Hardware: assumed and observed

The assumed values come from the pinned FreeInk SDK,
`docs/xteink-x4pro-support.md` and the `XTEINK_X4_PRO` profile in
`libs/hardware/BoardConfig/include/BoardConfig.h`. The SDK marks them as
confirmed on hardware. The observed column is what the coordinator saw on one
unit with read-only `esptool` commands on 2026-11-29. "Not observed" means
nobody on this project has checked it.

| Item | Assumed | Observed |
|---|---|---|
| SoC | ESP32-S3 | ESP32-S3, revision v0.2 |
| Flash | 16 MB, DIO | 16 MB (mode not checked) |
| PSRAM | 8 MB octal (`dio_opi`) | 8 MB |
| Secure boot, flash encryption | off | both off |
| Partition table | SDK doc table | same offsets and sizes, but the last data partition is `littlefs`, not `spiffs` |
| Running app slot | `app1` (SDK doc) | `app0`: otadata sector 0 has seq 1, state valid (2). Sector 1 (0xF000) is erased |
| Stock app | not known | descriptor says `dragon_example`, ESP-IDF v6.1-dirty, in `app0` |
| `app1` (0x7F0000) | holds stock firmware (SDK doc) | starts with 0xFF and looks unused. The coordinator is checking that all of it is erased |
| `esptool` flasher stub | works | fails at once on `read-flash`; ROM loader (`--no-stub`) works |
| Panel | 800x480, SSD1677 (or UC8179 / UC8279 by batch) | draws the hello-world image. Controller value not reported to this project |
| Panel orientation | not stated | framebuffer (0,0) is the upper-right corner with the device upright |
| Boot from `app1` | | the hello-world build booted from `app1` via the 0xF000 sector |
| Display SPI | SCLK 12, MOSI 11, CS 13, DC 18, RST 14, BUSY 6 (active high) | not observed |
| Power latch | GPIO1 high | not observed |
| Touch | GT911 at 0x5D, INT 10, RST 4, power GPIO2 active low, swap + flipY | not observed. The probe checks it |
| USB | native, GPIO19 D-, GPIO20 D+ | not observed |
| Boot strap | GPIO0, which is also the Left button | not observed |

The generic X4 is an ESP32-C3 with a different pinout. Its firmware does not
run on the Pro, and this image does not run on the X4.

## Image layout

| Offset | File | Use on the X4 Pro |
|---|---|---|
| 0x7F0000 | `firmware.bin` | the app, written to `app1` |
| 0xF000 | `otadata-ota1-sector1.bin` | second otadata sector, selects `app1` |
| 0x0 | `bootloader.bin` | do not flash. ESP-IDF 5.5.5 bootloader. The stock one stays |
| 0x8000 | `partitions.bin` | do not flash. Same table as the device, kept for reference |
| 0xE000 | `boot_app0.bin` | do not flash. Arduino's otadata that selects `app0` |
| 0x0 | `firmware.factory.bin` | do not flash. Merged image that puts the app over the stock `app0` |

`partitions.csv` copies the OEM layout read from the device backup. It matches
the SDK doc except that the partition at 0xFD0000 is `littlefs`, where the doc
says `spiffs`:

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 0x5000 |
| otadata | data/ota | 0xE000 | 0x2000 |
| app0 | app/ota_0 | 0x10000 | 0x7E0000 |
| app1 | app/ota_1 | 0x7F0000 | 0x7E0000 |
| littlefs | data/littlefs | 0xFD0000 | 0x14000 |
| coredump | data/coredump | 0xFE4000 | 0x1C000 |

The SDK doc says the stock device boots `app1` and that `app0` holds an unused
image. The device says the opposite: the stock app runs from `app0`, and `app1`
looks empty. So this app goes to `app1`, and `app0` is never written.

## The otadata sector

The otadata partition has 2 sectors, 0xE000 and 0xF000. Each starts with one
32-byte entry: `ota_seq`, a 20-byte label, `ota_state`, and a CRC-32 of
`ota_seq`. The bootloader takes the valid entry with the highest `ota_seq` and
boots `ota_((seq - 1) % 2)`. On this device sector 0 holds seq 1 (`app0`) and
sector 1 is erased.

`scripts/make_otadata.py` does what `esp_ota_set_boot_partition()` and IDF's
`otatool.py` do: it takes the active entry, computes the next seq for the
target slot, and writes it to the other sector. For this device that is seq 2,
state valid (2), CRC `0x55f63774`, at 0xF000. The stock entry at 0xE000 is not
rewritten, and restoring means putting 0xF000 back to erased.

`package.sh` builds the sector from the observed state
(`--assume-active 0:1`). The coordinator can rebuild it from the backup instead
and should get the same bytes:

```sh
dd if=x4pro-full-a.bin of=oem-otadata.bin bs=4096 skip=14 count=2   # 0xE000, 8 KB
.pio-core/penv/bin/python -I scripts/make_otadata.py --target ota_1 \
  --current oem-otadata.bin -o otadata-from-backup.bin
cmp otadata-from-backup.bin dist/otadata-ota1-sector1.bin
```

It prints the slot before and after, the offset to write, and whether that
sector is erased in the backup. It refuses a file that is not 8 KB and any
result that would not boot `ota_1` or would overwrite the active sector.

State valid matches the stock entry and what IDF writes with rollback off.
With `--state new`, a rollback-enabled bootloader would mark the entry pending
and fall back to `app0` if the app crashed before Arduino confirms it. The
Arduino build has `CONFIG_APP_ROLLBACK_ENABLE`, so it confirms on every
successful boot. That needs the bootloader to have rollback on, which nobody
has checked, and it makes the bootloader and app write otadata. Valid is the
default for that reason.

How the CRC was checked:

- `scripts/test_make_otadata.py` (12 tests, run by every build) checks the CRC
  against a bitwise copy of `esp_rom_crc32_le`, against Espressif's shipped
  `boot_app0.bin`, and checks the slot choice for the device state, both-erased,
  higher sequences, and invalid or bad-CRC entries.
- `scripts/verify_otadata_idf.sh` downloads ESP-IDF's own
  `bootloader_common_ota_select_crc`, `_valid`, `_get_active_otadata`, and
  `_select_otadata`, plus the host build of `esp_rom_crc32_le`, compiles them,
  and reports what the bootloader would boot. On the device otadata with the
  new sector it reports sector 1, seq 2, CRC matches, boots `ota_1`, for both
  IDF v5.5.1 and master.

## Risk: Arduino can erase NVS on first boot

Arduino-ESP32's `initArduino()` erases the whole `nvs` partition if
`nvs_flash_init()` returns `ESP_ERR_NVS_NO_FREE_PAGES` or
`ESP_ERR_NVS_NEW_VERSION_FOUND`
(`framework-arduinoespressif32/cores/esp32/esp32-hal-misc.c:331`). No build
flag turns this off. The stock app was built with ESP-IDF v6.1 and ours with
5.5.5, so a newer NVS format is possible but not known. NVS holds the OEM
`hw_calib` namespace. The SDK uses `hw_calib/screenType` only for diagnostics,
but other OEM values may live there. A full backup made before flashing is
what makes this recoverable.

The same Arduino build also has core dump to flash on. If the app crashes, it
writes the `coredump` partition (0xFE4000). Step 7 restores it.

## Recommended procedure (not executed)

These steps are for whoever has the device. Every `esptool` command resets the
chip into download mode, even the read-only ones. `esptool` here is the pinned
copy at `.pio-core/penv/bin/esptool` (5.3.0), and `gen_esp32part.py` is in
`.pio-core/packages/framework-arduinoespressif32/tools/`.

On the unit tested so far, the `esptool` flasher stub fails as soon as it
starts a flash read, and the ROM loader works. So every command below passes
`--no-stub`. ROM transfers are slower than the stub, and a full 16 MB read
takes much longer. Do not drop `--no-stub` to speed things up unless the stub
has been shown to work on that unit.

The coordinator has done steps 1 to 3 on one unit. The chip, security state,
two matching backups, and the partition table all checked out.

1. **Confirm the chip and security state.**
   ```sh
   esptool --chip esp32s3 --port PORT --no-stub chip-id
   esptool --chip esp32s3 --port PORT --no-stub flash-id         # expect 16MB
   esptool --chip esp32s3 --port PORT --no-stub get-security-info
   ```
   If flash encryption or secure boot is on, stop. This image is unsigned and
   unencrypted and will not boot. If no `/dev/cu.usbmodem*` appears, the unit
   may be USB-locked (CrossPoint's README describes locked units). Stop there.
2. **Back up all 16 MB, twice, and compare.**
   ```sh
   esptool --chip esp32s3 --port PORT --no-stub read-flash 0 0x1000000 x4pro-full-a.bin
   esptool --chip esp32s3 --port PORT --no-stub read-flash 0 0x1000000 x4pro-full-b.bin
   shasum -a 256 x4pro-full-a.bin x4pro-full-b.bin
   ```
   Keep backups outside this repository. They hold device-specific data.
3. **Compare the partition table** in the backup with ours:
   ```sh
   dd if=x4pro-full-a.bin of=oem-partitions.bin bs=1 skip=$((0x8000)) count=$((0xC00))
   python gen_esp32part.py oem-partitions.bin
   ```
   If it differs from the table above, stop and update `partitions.csv` first.
4. **Check offline that `app1` and otadata sector 1 are erased**, and that the
   otadata sector rebuilt from the backup matches `dist/`:
   ```sh
   dd if=x4pro-full-a.bin bs=4096 skip=$((0x7F0000 / 4096)) count=$((0x7E0000 / 4096)) \
     | LC_ALL=C tr -d '\377' | wc -c                                   # expect 0
   dd if=x4pro-full-a.bin of=oem-otadata.bin bs=4096 skip=14 count=2
   .pio-core/penv/bin/python -I scripts/make_otadata.py --target ota_1 \
     --current oem-otadata.bin -o otadata-from-backup.bin              # expect "erased"
   cmp otadata-from-backup.bin dist/otadata-ota1-sector1.bin
   ```
   If `app1` is not all 0xFF, stop: something lives there that the plan
   would overwrite. If `cmp` differs, flash `otadata-from-backup.bin` only
   after reading why.
5. **Flash the app to `app1` and the second otadata sector.** This keeps the
   bootloader, partition table, NVS, the stock otadata entry, and the stock
   app in `app0`:
   ```sh
   esptool --chip esp32s3 --port PORT --no-stub write-flash \
     0x7F0000 dist/firmware.bin 0xF000 dist/otadata-ota1-sector1.bin
   ```
   Do not run `erase-flash`, and do not write anything at 0x0, 0x8000, 0xE000,
   or 0x10000.
6. **Check the result.** The probe shows its five targets (see
   `docs/touch-probe.md`) and logs `probe: boot board=xteink_x4_pro ...`.
   The organizer shows the launcher and logs `ui: boot board=xteink_x4_pro ...`.
   The organizer writes its settings to the NVS partition the first time
   one changes in Preferences, so after that its NVS no longer matches the
   backup. Then read
   back the regions the app could have changed and compare them with the
   backup:
   ```sh
   for r in "0x9000 0x5000 nvs" "0xE000 0x2000 otadata" "0xFE4000 0x1C000 coredump"; do
     set -- $r
     esptool --chip esp32s3 --port PORT --no-stub read-flash $1 $2 $3-after.bin
     dd if=x4pro-full-a.bin bs=4096 skip=$(($1 / 4096)) count=$(($2 / 4096)) 2>/dev/null \
       | cmp - $3-after.bin && echo "$3 unchanged"
   done
   ```
   Expect otadata to differ (that is the new sector) and NVS and coredump to
   match.
7. **Roll back** to the stock app by restoring the backup's otadata, which
   puts 0xF000 back to erased. Restore NVS and coredump too if step 6 showed a
   change:
   ```sh
   dd if=x4pro-full-a.bin of=oem-otadata.bin  bs=4096 skip=$((0xE000 / 4096))   count=2
   dd if=x4pro-full-a.bin of=oem-nvs.bin      bs=4096 skip=$((0x9000 / 4096))   count=5
   dd if=x4pro-full-a.bin of=oem-coredump.bin bs=4096 skip=$((0xFE4000 / 4096)) count=28
   esptool --chip esp32s3 --port PORT --no-stub write-flash 0xE000 oem-otadata.bin
   esptool --chip esp32s3 --port PORT --no-stub write-flash 0x9000 oem-nvs.bin       # if changed
   esptool --chip esp32s3 --port PORT --no-stub write-flash 0xFE4000 oem-coredump.bin # if changed
   ```
   With otadata restored the bootloader boots `app0` again and ignores `app1`.
   To also return `app1` to erased, write the backup's `app1` region (0x7F0000,
   0x7E0000 bytes), or restore the whole backup at 0x0. Both are slow over the
   ROM loader.

### Why step 5 is the low-risk path

Step 5 writes 2 regions: one 4 KB otadata sector at 0xF000 that is erased on
the device, and the app at the start of `app1`, which looks unused.
Nothing the stock firmware uses is written by the flashing itself. The
bootloader at 0x0, the partition table, NVS, the stock otadata entry at
0xE000, the stock app in `app0`, littlefs, and coredump all stay as the
backup has them until the organizer runs.

The organizer, once running, writes two of them: NVS when a setting
changes, and the littlefs partition (0xFD0000, 80 KB) for Memos. At its
first boot it mounts littlefs as it is; if that fails, it formats the
partition, erasing whatever the stock firmware kept there, and nothing
outside it. See "Storage" in [memos.md](memos.md#storage). After that,
step 6's comparison will show littlefs changed too, and step 7 restores
it from the backup (0xFD0000, 0x14000 bytes) like NVS.

- The app image is the same file whichever slot it is in. The bootloader maps
  the slot it boots into the app's address space, which is how OTA updates
  work.
- The running app reads the partition table from flash. It matches ours.
- Rolling back is one 8 KB write of the backup's otadata.

What this does not cover:

- The stock bootloader's ESP-IDF version is not known. The stock app is v6.1,
  and our app is 5.5.5. The image header format is the same across these
  versions, and chip revision v0.2 is inside the app's accepted range, but
  nobody has booted this pair. If the bootloader rejects the app in `app1`,
  an ESP-IDF bootloader should then try the other app slot, the stock `app0`.
- The stock bootloader sets up flash from its own header, so the app runs with
  the stock bootloader's flash mode and speed, not ours. `esptool image-info`
  on the backup's first 0x8000 bytes shows those settings offline. Check that
  it says DIO or a mode the app can live with.
- The NVS erase and coredump risks above.

Writing `firmware.factory.bin` or `boot_app0.bin` is no longer a fallback for
this device. Both select or overwrite `app0`, where the stock app lives.
Recovery from anything step 7 does not fix is the full backup at 0x0.

If the chip does not enter download mode on its own, hold the Left button
(GPIO0, the boot strap) while resetting or powering on. This is inferred from
the strap pin, not tested.
