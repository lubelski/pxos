# X4 Pro bring-up

What the firmware assumes about the device, and how to get it onto one.
The coordinator has read one unit's chip, security state, flash, and
otadata, and booted the hello-world build from `app1` on it (2026-11-29).

Until 2026-11-29 the firmware went into the OEM partition layout, beside
the stock firmware. From then on it has its own layout (`partitions.csv`):
two app slots and an 11.83 MiB data partition for the organizer's
records, with the stock firmware gone. The move is in
[Moving to the organizer's layout](#moving-to-the-organizers-layout). The
slots were 2 MB each until 2026-12-09; a device with them moves by
[another way](#from-2-mb-app-slots-to-3-mb-and-1-mb), which keeps its
records. The
earlier procedure, for the OEM layout, is kept below as history.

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

What `./scripts/build.sh` leaves in `dist/` (its `MANIFEST.txt` says the
same, with the build's hashes):

| Offset | File | Use on the X4 Pro |
|---|---|---|
| 0x8000 | `partitions.bin` | the organizer's partition table, written once by the move |
| 0xE000 | `otadata-ota0.bin` | both otadata sectors: seq 1 in the first (boots `app0`), the second erased. Written by the move, and to go back to `app0` after a probe |
| 0x10000 | `firmware.bin` | the organizer, in `app0` |
| 0x310000 | `drive/firmware.bin` | the Drive image, in `app1` ([drive.md](drive.md)) |
| 0x310000 | `erased-app1-and-data.bin` | 0xCD4000 bytes of 0xFF: erases `app1` and the data partition. Written once by the move from the stock layout; on a device in use it erases the records |
| 0xF000 | `otadata-ota1-sector1.bin` | the second otadata sector alone, seq 2: boots `app1`, for a probe build flashed there |
| 0x8000 | `partitions-2mb-slots.bin` | do not flash, but to [go back](#going-back). The layout before 2026-12-09, which `flash.sh --repartition` looks for |
| 0x0 | `bootloader.bin` | do not flash. ESP-IDF 5.5.5 bootloader. The stock one stays (see the move) |
| 0xE000 | `boot_app0.bin` | do not flash. Arduino's otadata that selects `app0`, with state undefined; `otadata-ota0.bin` replaces it |
| 0x0 | `firmware.factory.bin` | do not flash. Merged image with the bootloader |

### The organizer's layout

`partitions.csv`, since 2026-11-29, with the app slots as they are since
2026-12-09 (2 MB each before, over the same 4 MB). `nvs`, `otadata` and `coredump` keep
the OEM offsets and sizes, so NVS (the organizer's settings and the OEM
`hw_calib` values) and the core dump area stay where they are.

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 0x5000 |
| otadata | data/ota | 0xE000 | 0x2000 |
| app0 | app/ota_0 | 0x10000 | 0x300000 (3 MB) |
| app1 | app/ota_1 | 0x310000 | 0x100000 (1 MB) |
| data | data/littlefs | 0x410000 | 0xBD4000 (11.83 MiB) |
| coredump | data/coredump | 0xFE4000 | 0x1C000 |

Since 2026-12-08 `app1` holds the Drive image, which PxOS restarts into to
share the card with a computer ([drive.md](drive.md)): PxOS sets the boot
partition to `app1` (`esp_ota_set_boot_partition()`, which writes the next
otadata sector), and the Drive image sets it back to `app0` first thing.
Nothing in PxOS does OTA updates. `scripts/flash.sh` writes both images
and `otadata-ota0.bin`.

What it has to satisfy, and how each is checked:

- **App slots on 64 KB boundaries** (the bootloader maps them through the
  cache MMU in 64 KB pages): 0x10000 and 0x310000. `gen_esp32part.py`
  refuses a table that breaks this, and the build runs it.
- **Data partitions on 4 KB boundaries**, the flash's erase size:
  0x410000 and 0xFE4000.
- **Nothing past 16 MB:** coredump ends at 0x1000000, as before.
- **The app fits its slot:** about 1.8 MB of 3 MB, and the Drive image
  about 0.6 MB of 1 MB. PlatformIO checks each against its own slot in the
  table (the `Flash:` lines of the build; `board_build.app_partition_name`
  in `platformio.ini` names `app1` for Drive), and `package.sh` checks both
  files again.
- **Nothing needs the slots to be one size.** PxOS and the Drive image find
  each other's slot, and the data partition, in the device's table, and
  PxOS reads Drive's id at an offset into `app1`. ESP-IDF's bootloader reads
  each slot's place and size from the table too (the stock one is believed
  to).
- **The table at 0x8000 and otadata at 0xE000,** where the stock
  bootloader reads them: it already read both there to boot this firmware
  from the OEM `app1`. The framework's own setting is the same
  (`CONFIG_PARTITION_TABLE_OFFSET 0x8000` in its `sdkconfig.h`).
- **Nothing in the build assumed `app1` at 0x7F0000 or the old littlefs
  offset** except the scripts and docs changed with this table, and the
  storage probe, which now refuses its scratch area
  ([storage-probe.md](storage-probe.md)). The organizer finds its data
  partition by label (`data`) and logs where it is.

### The OEM layout

Read from the device backup. It matches the SDK doc except that the
partition at 0xFD0000 is `littlefs`, where the doc says `spiffs`:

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
looked empty. So on the OEM layout this app went to `app1`, and `app0` was
never written by flashing.

## The otadata sector

On the organizer's layout, `otadata-ota0.bin` sets both sectors at once:
seq 1, state valid, in the first (boots `app0`), the second erased. That
is the state the stock device was found in. A probe then goes to `app1`
with `otadata-ota1-sector1.bin` at 0xF000, exactly as below, and writing
`otadata-ota0.bin` again goes back to `app0`. `make_otadata.py --target
ota_0 --assume-erased --full` makes it; `scripts/verify_otadata_idf.sh`
reports, with ESP-IDF v5.5.1's and v5.5.5's own code, that it boots
`ota_0`, and that with the 0xF000 sector added it boots `ota_1`.

The rest of this section is how the 0xF000 sector was worked out on the
OEM layout.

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

## Moving to the organizer's layout

**This erases the data partition.** It is for a device on the stock
layout, never for one with the organizer's records on it. From the layout
with two 2 MB app slots, use
[the section below](#from-2-mb-app-slots-to-3-mb-and-1-mb).

For whoever has the device. Not executed yet. The move writes the new
partition table, the otadata, the organizer into `app0`, and 0xFF over
`app1` and the data partition. It keeps the bootloader at 0x0, NVS and
coredump. The stock firmware, the OEM layout's `app1` (the organizer as it
runs today) and the memos in the OEM `littlefs` partition are overwritten;
the owner approved discarding them. The full backup in step 2 is what
makes every step reversible.

`ESPTOOL` below is `.pio-core/penv/bin/esptool` (5.3.0), and `GEN` is
`.pio-core/penv/bin/python .pio-core/packages/framework-arduinoespressif32/tools/gen_esp32part.py`.
Every command passes `--no-stub`: the flasher stub fails on this unit and
the ROM loader works (see the historical section). The ROM loader lives in
the chip's mask ROM, not in flash, so whatever a step leaves in flash, the
chip can still be put into download mode over USB and written again.

**Why the bootloader at 0x0 is not written.** It is not needed. The stock
bootloader reads the partition table at 0x8000 and otadata at 0xE000,
where the new layout keeps them, and it has booted this firmware from the
OEM `app1` on this unit. Booting `app0` at 0x10000 is the same mechanism.
Writing it would swap a working bootloader for one never run on this
unit, for nothing in return, and rolling back to stock would then need it
restored too.

0. **Build from a clean tree** and check the images offline:
   ```sh
   rm -rf .pio/build && ./scripts/build.sh
   cat dist/MANIFEST.txt dist/SHA256SUMS
   $ESPTOOL --chip esp32s3 image-info dist/firmware.bin
   ```
   `MANIFEST.txt` lists the four writes below with the table they are for.
   `package.sh` has already refused to package if the table's offsets
   differ from these, or if the app is larger than 3 MB.

1. **Reach download mode over USB, and confirm the chip.** Each command
   resets the chip into the ROM loader through USB Serial/JTAG and reads
   only:
   ```sh
   $ESPTOOL --chip esp32s3 --port PORT --no-stub chip-id
   $ESPTOOL --chip esp32s3 --port PORT --no-stub flash-id           # 16MB
   $ESPTOOL --chip esp32s3 --port PORT --no-stub get-security-info  # flash encryption and secure boot off
   ```
   If none connects, try another cable or port, and then holding the Left
   button (GPIO0, the boot strap) while resetting or powering on; that
   last one is inferred from the strap pin, not tested. If download mode
   cannot be reached, stop. If security is on, stop: these images are
   unsigned and unencrypted.

2. **Back up all 16 MB, twice, and compare.** The first read leaves the
   chip in the ROM loader, so the organizer does not run between the two:
   ```sh
   $ESPTOOL --chip esp32s3 --port PORT --no-stub --after no-reset \
     read-flash 0 0x1000000 before-move-a.bin
   $ESPTOOL --chip esp32s3 --port PORT --no-stub read-flash 0 0x1000000 before-move-b.bin
   shasum -a 256 before-move-a.bin before-move-b.bin   # must match
   ```
   Keep both outside this repository, with the stock backup from the first
   bring-up. They hold device-specific data. Do not go on without two
   matching reads.

3. **Check the backup offline.** The table it holds is the OEM one, and
   the bootloader is the stock backup's:
   ```sh
   dd if=before-move-a.bin of=before-table.bin bs=4096 skip=8 count=1
   $GEN before-table.bin                                   # the OEM table above
   dd if=before-move-a.bin bs=4096 count=8 2>/dev/null | cmp - STOCK_BACKUP_FIRST_32K && echo "bootloader as stock"
   xxd before-table.bin | grep -m1 'ebeb'; xxd dist/partitions.bin | grep -m1 'ebeb'
   ```
   (`STOCK_BACKUP_FIRST_32K` is the first 0x8000 bytes of the stock
   backup, cut the same way.) If the table is not the OEM one, stop: the
   rollback below assumes it. The last line shows the MD5 row both tables
   end with; if the OEM table has none, note it. The stock bootloader is
   then believed to skip the row, not checked.

4. **Write the table, the otadata and the organizer.**
   ```sh
   $ESPTOOL --chip esp32s3 --port PORT --no-stub write-flash \
     0x8000 dist/partitions.bin 0xE000 dist/otadata-ota0.bin 0x10000 dist/firmware.bin
   ```
   esptool checks each region's MD5 after writing ("Hash of data
   verified.") and resets the chip. The organizer boots from `app0`. With a
   serial log at 115200, expect:
   ```
   ui: storage blank_check blank=0 read_ok=1 scanned=... first_data=0x... ms=...
   ui: storage not_formatted reason=not_blank
   ui: storage mount=failed formatted=0 ... reason=not_blank partition=data offset=0x410000 size=0xbd4000
   ui: boot board=xteink_x4_pro ...
   ui: flash app=app0 app_offset=0x10000
   ```
   and the alert "Storage can't be read. Nothing was erased." on the
   screen. That is right at this point: the data partition still holds the
   OEM layout's bytes, and the firmware does not format a partition that
   is not blank. It is the mount policy working on the device. Tap Done.

5. **Erase `app1` and the data partition.**
   ```sh
   $ESPTOOL --chip esp32s3 --port PORT --no-stub write-flash 0x310000 dist/erased-app1-and-data.bin
   ```
   13.5 MB of 0xFF. It compresses to almost nothing over USB, but the ROM
   loader erases the whole region before writing, so expect a minute or a
   few. esptool's erase commands need the stub, which is why this is a
   write. It verifies the MD5 and resets.

6. **Verify.** The serial log of the boot after step 5:
   ```
   ui: storage blank_check blank=1 read_ok=1 scanned=12402688 size=12402688 first_data=0x0 ms=...
   ui: storage formatted reason=blank
   ui: storage mount=ok formatted=1 store_dir=1 total=12402688 used=... reason=formatted_blank partition=data offset=0x410000 size=0xbd4000
   ui: store load app=memos records=0 deleted=0 damaged=0 torn=0 pending=0 bytes=0 ms=... reason=new
   ui: memos loaded=0 damaged=0 seeded=1 store=ok count=9
   ui: flash app=app0 app_offset=0x10000
   ui: sd present=... gave_up=...
   ```
   (Builds before the record store logged `memo_dir=1` and no `store load`
   line.) Then Preferences > Storage shows "Internal: ... of 11 MB". Edit a memo,
   then Preferences > Storage > Restart… > Restart: the next boot logs
   `formatted=0 ... reason=none`, no `blank_check` line, and the edit is
   there. Then read back what was written and compare:
   ```sh
   $ESPTOOL --chip esp32s3 --port PORT --no-stub read-flash 0x8000 0xC00 after-table.bin
   cmp after-table.bin dist/partitions.bin && $GEN after-table.bin
   $ESPTOOL --chip esp32s3 --port PORT --no-stub read-flash 0xE000 0x2000 after-otadata.bin
   cmp after-otadata.bin dist/otadata-ota0.bin
   $ESPTOOL --chip esp32s3 --port PORT --no-stub verify-flash 0x10000 dist/firmware.bin
   $ESPTOOL --chip esp32s3 --port PORT --no-stub read-flash 0 0x8000 after-boot.bin
   dd if=before-move-a.bin bs=4096 count=8 2>/dev/null | cmp - after-boot.bin && echo "bootloader unchanged"
   ```
   The organizer does not write otadata: Arduino's start-up marks the app
   valid only when its entry is pending (`esp32-hal-misc.c`, line 319 in
   the framework), and this one is valid. So it should still match. NVS matches the backup unless a setting was
   changed since.

7. **Roll back,** if anything above goes wrong or the owner wants it.
   - **To the state before the move** (the organizer on the OEM layout,
     with its memos). The bootloader was never written, so everything from
     0x8000 is enough; the whole backup at 0x0 also works:
     ```sh
     dd if=before-move-a.bin of=before-from-8000.bin bs=4096 skip=8
     $ESPTOOL --chip esp32s3 --port PORT --no-stub write-flash 0x8000 before-from-8000.bin
     ```
     If step 5 has not run, two small writes are enough: the OEM table and
     otadata boot the OEM `app1` at 0x7F0000, which still holds the
     organizer (only the stock `app0` was written over):
     ```sh
     dd if=before-move-a.bin of=before-table-page.bin bs=4096 skip=8 count=1
     dd if=before-move-a.bin of=before-otadata.bin bs=4096 skip=14 count=2
     $ESPTOOL --chip esp32s3 --port PORT --no-stub write-flash 0x8000 before-table-page.bin 0xE000 before-otadata.bin
     ```
   - **To the stock firmware.** The stock backup's first 0x10000 bytes
     (bootloader, OEM table, NVS, otadata selecting `app0`) and its `app0`:
     ```sh
     dd if=STOCK_BACKUP of=stock-head.bin bs=4096 count=16
     dd if=STOCK_BACKUP of=stock-app0.bin bs=4096 skip=16 count=$((0x7E0000 / 4096))
     $ESPTOOL --chip esp32s3 --port PORT --no-stub write-flash 0x0 stock-head.bin 0x10000 stock-app0.bin
     ```
     That boots the stock app; `app1` and the OEM `littlefs` area still
     hold what the organizer left. For flash exactly as found, write the
     whole stock backup at 0x0. Each is slow over the ROM loader.

### What can go wrong, step by step

| Step | What can go wrong | What to do |
|---|---|---|
| 1 | No port appears, or esptool cannot connect | Another cable or port; the Left button held through a reset (untested). If it still fails, stop: nothing has been written. |
| 2 | The two reads differ, or a read stops | Read again. Do not go on without two matching reads. |
| 3 | The table is not the OEM one, or the bootloader differs from the stock backup | Stop and find out what changed. Nothing has been written. |
| 4 | The write stops part way (USB drops, timeout) | Run step 4 again; it writes the same bytes. The bootloader is untouched, so download mode still works. |
| 4 | It writes and verifies, but no `ui:` lines appear, or the device restarts in a loop | The stock bootloader did not take the new table or the app. Roll back with the two small writes in step 7 (the OEM table and otadata), which boot the organizer from the OEM `app1`. Keep the serial log. |
| 4 | The alert does not appear and the data partition mounted or was formatted | Not expected: the area held the OEM layout's bytes. Stop and keep the log; something read differently from what this plan believes. |
| 5 | The write stops part way | The organizer still boots from step 4, and the half-erased partition is not blank, so it is left alone with the alert. Run step 5 again. |
| 6 | `blank=0` after step 5 | The erase did not finish or something wrote there. Run step 5 again. |
| 6 | A `cmp` differs | Write that region again from `dist/` and compare again. If otadata differs, keep the read-back and find out who wrote it before going on. |
| 6 | `formatted=1` again after a restart | The filesystem did not survive a restart. Keep the log; roll back if the owner wants. |
| 7 | A rollback write stops part way | Run it again. Download mode does not depend on flash. |

Nothing in the procedure writes eFuses, security settings or the
bootloader, the only things whose damage download mode could not undo.
A crash of the new app writes `coredump` (0xFE4000), as before.

## From 2 MB app slots to 3 MB and 1 MB

For a device on the layout from before 2026-12-09
(`scripts/partitions-2mb-slots.csv`), once. The two app slots change size
inside the 4 MB they already covered, so the records, NVS and coredump
stay where they are and are not written:

| Partition | Before | Now |
|---|---|---|
| app0 (PxOS) | 0x10000, 2 MB | 0x10000, 3 MB |
| app1 (Drive) | 0x210000, 2 MB | 0x310000, 1 MB |
| everything else | | unchanged |

```
./scripts/flash.sh --repartition --backup-dir ~/somewhere-outside-the-repo --dry-run   # the commands only
./scripts/flash.sh --repartition --backup-dir ~/somewhere-outside-the-repo
```

It is `flash.sh` as below, with these differences:

- It goes ahead only when the device's table is `dist/partitions-2mb-slots.bin`
  byte for byte. When it is already the new one, it says so and flashes as
  usual. Any other table is refused, and so is an old-layout device by plain
  `flash.sh`, which names this option. A checkout from before this change
  refuses a moved device, by the same comparison.
- It always backs up the data partition, and NVS
  (`pxos-nvs-<UTC time>.bin`: the settings, the Wi-Fi password).
  `--no-backup` is refused. It stops when either is the wrong size, or the
  data backup does not start as littlefs does.
- Step 4 writes four files in one esptool call, in this order. esptool
  writes them in the order given, and checks each one's MD5 before the next:

| Written, whole 4 KB sectors | What |
|---|---|
| 0x00E000 to 0x00FFFF | `otadata-ota0.bin`: start app0 |
| 0x310000, to the end of the Drive image (0x3A3FFF at 605,536 bytes; at most 0x40FFFF) | the Drive image |
| 0x010000, to the end of PxOS (0x1C4FFF at 1,787,000 bytes; at most 0x30FFFF) | PxOS |
| 0x008000 to 0x008FFF | the partition table |

Left alone: the bootloader (0x000000 to 0x007FFF), NVS (0x009000 to
0x00DFFF), the records (0x410000 to 0xFE3FFF) and coredump (0xFE4000 to
0xFFFFFF). `scripts/flash_layout.py` checks both lists against the table,
and that the two tables differ only in app0's size and app1's offset and
size, and the script prints the ranges before it writes.

### If it is cut off

The table is written last, so a device is on its old layout until
everything else is in place, and on the new one only when nothing is left
to do. Whatever happens, reconnect and run the same command again: it
starts over from the backup. What each cut leaves, in order:

| Cut off during | What the device does meanwhile | Run again |
|---|---|---|
| the build, the table read, the backups | nothing was written; PxOS as before | the same command |
| otadata | the older PxOS: with no good entry the bootloader starts app0 | the same command |
| the Drive image | the older PxOS, and its Drive: the new image goes past the older one, in the part of the old app1 it does not use | the same command |
| PxOS | PxOS is not whole, so the bootloader starts the older Drive image, which says it can't start PxOS and stays, with the port there | the same command |
| the partition table, after its erase (a few tenths of a second) | nothing starts: the bootloader finds no table and restarts over and over | the same command with `--table-erased` |
| the restart or the boot lines | everything was written; PxOS | nothing is needed |

The row for PxOS held while PxOS was under 2 MB. Since 2026-12-26 it is
larger (the Reader's picture decoders, then the web fetch's TLS client and
root certificates, [web.md](web.md)), so writing it runs over the start of
the older Drive image. A cut there leaves nothing that starts: the bootloader finds
neither app whole. Holding the Left button through a reset should still
give the ROM loader (untried), and then the same command finishes.

A cable that comes out does not restart the chip, which stays in the ROM
loader with the screen as it was until something resets it: the next
esptool call does.

`--table-erased` goes on although the table reads as all 0xFF, which is
how that cut leaves it. It is not the default because the script cannot
tell what such a device held. Plain `--repartition` stops there and names
it. Should the port come and go, as a chip that keeps restarting may make
it, hold the Left button through a reset (untried, above).

What the device does meanwhile is read from ESP-IDF's bootloader source
and this project's, not seen on a device; what each cut leaves in flash,
and that the next run finishes it, is tested over a model of the flash
(`scripts/test_flash.py`).

### Going back

The new build's images fit the old layout while PxOS is under 2 MB, and
`dist/` has its table. After `flash.sh` has made a backup, write the same
four files with the old Drive address and the old table, table last:

```sh
.pio-core/penv/bin/esptool --chip esp32s3 --port PORT --no-stub write-flash \
  0xE000 dist/otadata-ota0.bin 0x210000 dist/drive/firmware.bin \
  0x10000 dist/firmware.bin 0x8000 dist/partitions-2mb-slots.bin
```

The records are not written then either. `flash.sh` from a checkout before
the change works on that device again, and this one's refuses it. Check
that PxOS is under 2 MB first (`MANIFEST.txt`): larger, it would be cut
short by Drive.

## Updating the organizer

On a device already on the organizer's layout, an update writes PxOS at
`app0`, the Drive image at `app1` and otadata; `dist/MANIFEST.txt` says the
same. `scripts/flash.sh` does it with checks around the write:

```
./scripts/flash.sh --backup-dir ~/somewhere-outside-the-repo
./scripts/flash.sh --dry-run --port PORT --no-backup   # the commands only
```

1. `./scripts/build.sh`, which packages `dist/` and runs the host tests.
2. Reads the device's partition table (0x8000, 0xC00 bytes) and stops
   unless it is `dist/partitions.bin` byte for byte, so a device still on
   the OEM layout, or a layout change not yet moved to, is refused before
   anything is written. Then checks what step 4 writes against the table
   (`scripts/flash_layout.py`) and prints the ranges.
3. Backs up the data partition (0x410000, 0xBD4000 bytes) to
   `pxos-data-<UTC time>.bin` in the folder given by `--backup-dir` or
   `PXOS_BACKUP_DIR`, which must exist and be outside the repository (and
   outside the main checkout, for a worktree), and checks its size. It
   holds the owner's memos and tasks: never commit or publish it.
   `--no-backup` skips it.
4. `esptool --no-stub write-flash 0x10000 dist/firmware.bin 0x310000
   dist/drive/firmware.bin 0xe000 dist/otadata-ota0.bin`; esptool's reset
   afterwards starts the new build.
5. Opens the port without a reset ([serial-log.md](serial-log.md)) and
   reads the boot until its `ui: power reset=` line, then prints the
   build id, slot, reset reason, memo and task counts and damaged records,
   beside the build id `dist/MANIFEST.txt` expects.

Each esptool step resets the chip into the ROM loader and back, so the
device restarts three times. The boot's first lines can be gone before the
port opens (believed: the core keeps only the last 256 bytes while no
program reads), which the summary shows as "not seen"; the `log`
command's `boot=` still counts the restarts.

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

## Flashing into the OEM layout (historical)

**Do not use this on a device that has made the move.** On the
organizer's layout 0x7F0000 is inside the data partition, and writing an
app there damages the organizer's records. This section is how the
firmware was flashed beside the stock firmware until 2026-11-29.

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
