# Storage and clock probe

A measurement firmware for the storage design: internal flash (littlefs)
as the one authoritative store, one small plain-text file per record, and
a plain-text copy of each record on the card. It answers three questions
on the device, with numbers in the serial log:

1. **Scan and write timing.** How long does it take to create, and to
   cold-scan (list, then read each file's header lines), 100, 500 and
   1,000 record files of about 300 bytes to 2 KB, on littlefs and on the
   card's FAT?
2. **Crash safety.** When a save is cut off by a reset, is every littlefs
   record still either its old or its new version? What does the card's
   FAT look like afterwards: a torn file, a temp left over, a missing
   file, lost clusters?
3. **The clock chip.** Is there one on the I2C bus, can it be set and read,
   and does it keep time across a software reset?

It is its own PlatformIO env, `x4pro-storage-probe`, built from
`src/storage_probe/`, the organizer's card driver in `src/storage/` and the
probe font in `src/probe/render.cpp`. The organizer's build does not
include it.

**On the organizer's layout (`partitions.csv`, since 2026-11-29) its
littlefs tests do not run.** Its scratch area below was in the OEM
layout's 7.875 MB `app0`; in the new table that range is `app1` and the
data partition. The probe checks the table and refuses it
(`scratch=refused reason=app0_not_as_expected`), so it cannot write over
the organizer's data. The card and clock tests still run. It ran on the
OEM layout; measuring littlefs again on the data partition would be a
change to this probe, not made here.

| First boot | After the timing tests | After a reset in the crash test |
|---|---|---|
| ![](screens/storage-probe-boot.png) | ![](screens/storage-probe-timing.png) | ![](screens/storage-probe-crash.png) |

These are the host tests' renders over model volumes, so their numbers
are made up.

## What it writes

| Where | What | When |
|---|---|---|
| Flash 0x1F0000 to 0x7EFFFF (0x600000 bytes, 6 MiB) | A littlefs scratch area: the last 6 MiB of `app0`, the stock app's slot. 1536 blocks of 4 KB. | Formatted (erased) the first time a test needs it and finds no littlefs there; then the timing and crash tests' files. |
| NVS (0x9000, the `nvs` partition) | Namespace `sprobe`: `seq`, `armed`, `boots` (crash test), `clk_set`, `clk_rst` (clock). | Each crash-test save writes `seq`. |
| microSD, `/x4-pro-organizer/probe/` | `t100/`, `t500/`, `t1000/` during a timing run, deleted at its end; `crash/c0.txt` to `c7.txt` and their `.tmp` files. Creates `/x4-pro-organizer/` if it is missing. | Timing and crash tests only. |
| The clock chip at I2C 0x51 | The seven time registers; control/status 1 only to clear STOP or TEST if set. | Set clock only. |

Never written: the bootloader (0x0), the partition table (0x8000),
otadata (0xE000 to 0xFFFF), `app1` (0x7F0000, where the probe itself
runs), the organizer's `littlefs` partition (0xFD0000, the memos), and the
first 0x1E0000 bytes of `app0` (0x10000 to 0x1EFFFF). The card is never
formatted, and nothing outside `/x4-pro-organizer/probe/` is written; the
FAT check reads the whole volume but writes nothing. As in any Arduino
build, a crash writes a core dump to `coredump` (0xFE4000).

The scratch area is mounted by offset and size, not through the partition
table: the probe copies `app0`'s partition record, changes its address,
size and type, and hands it to esp_littlefs (`storage_probe_main.cpp`,
`LfsVolume::prepare`). It refuses to touch it, and says so on screen and
in the boot line (`scratch=refused`), unless it is running from `app1` at
0x7F0000 and the table's `app0` is at 0x10000, 0x7E0000 bytes, not
encrypted. `probe_app.h` fixes the range with `static_assert`s.

**The stock app will not boot once the scratch area is used.** Its image's
hash covers the whole image, and the stock image runs past 0x1F0000 if it
is larger than about 1.9 MB (not checked). Rolling back to stock (step 7 of
[x4-pro-bringup.md](x4-pro-bringup.md)) then needs `app0` restored from the
backup as well:

```sh
dd if=x4pro-full-a.bin of=oem-app0.bin bs=4096 skip=$((0x10000 / 4096)) count=$((0x7E0000 / 4096))
.pio-core/penv/bin/esptool --chip esp32s3 --port PORT --no-stub write-flash 0x10000 oem-app0.bin
```

## Build and flash

```sh
./scripts/build.sh                 # sets up the toolchain; replaces dist/
./scripts/build_storage_probe.sh   # writes dist/storage-probe/
```

`dist/storage-probe/` holds `firmware.bin`, `firmware.elf`, `MANIFEST.txt`
and `SHA256SUMS`. On the organizer's layout, flash it into `app1` with the
otadata sector that boots `app1`:

```sh
.pio-core/penv/bin/esptool --chip esp32s3 image-info dist/storage-probe/firmware.bin
.pio-core/penv/bin/esptool --chip esp32s3 --port PORT --no-stub write-flash \
  0x210000 dist/storage-probe/firmware.bin 0xF000 dist/otadata-ota1-sector1.bin
```

To go back to the organizer, still in `app0`, write both otadata sectors:
`write-flash 0xE000 dist/otadata-ota0.bin`. Do not write 0x0, 0x8000 or
0x10000 for the probe, and never run `erase-flash`. On the OEM layout, as
it was run, the probe went to 0x7F0000; that address is now inside the
data partition.

Keep a serial log open at 115200. Every line the probe writes starts with
`sprobe:`. The USB product string is `X4Pro_Storage_Probe`.

## Running the tests

Each test starts from a button or from a line typed on the serial port.
The serial log is the real output; the screen shows a summary.

| Button | Serial | What it does |
|---|---|---|
| Time littlefs | `timing lfs [100\|500\|1000]` | The timing test on the scratch area: 100, 500, then 1,000 files, or one size. |
| Time the card | `timing card [N]` | The same in `/x4-pro-organizer/probe/` on the card. `timing all` runs both. |
| Crash test: start / stop | `crash start`, `crash stop` | Start clears the crash test's records on both volumes and saves in a loop until stopped. |
| Check saves now | `crash check` | Runs the same check a boot runs, without a reset. |
| Set clock | `clock set build`, `clock set 2026-11-29 15:04:05` | Sets the clock chip, to the build's time or the time given. |
| Restart, check clock | `clock restart` or `restart` | Notes the clock's time in NVS, then a software reset (`esp_restart`). |
| | `crash report` | Logs the last boot's check again, for a host that connected late. |
| | `crash clear` | Stops the crash test and deletes its records and counters. |
| | `clock read`, `status`, `help`, `lfs format` | |

The pad under the screen redraws it with a full refresh. Touch and serial
are not read while a test runs; the timing test blocks until it is done.

### 1. Timing

Tap **Time littlefs**, then **Time the card**, and put the device down.
The first littlefs run formats the scratch area first, which erases 6 MiB
and takes a while (logged as `sprobe: lfs format ... ms=`). Each size, in
its own folder `t<N>`:

1. **create:** N files `r0001.txt` ... , each opened, written in one call,
   synced and closed. Logs the total and each file's median, 95th
   percentile and maximum time, and the volume's use afterwards.
2. **remount:** unmount and mount again, so the scan starts cold. On the
   card this is the whole card check: power cycle, init, mount.
3. **scan:** list the folder, then open each file and read its first 128
   bytes, enough for the header lines, and parse them. This is what a
   store would do at boot or to list records.
4. **read:** read each file whole and check its hash.
5. **delete:** remove each file, then the folder.

Then a `summary` line. Run it two or three times; the second littlefs run
shows the cost without the format.

### 2. Crash test

The test saves eight records, `c0` to `c7`, in turn, as fast as it can.
Save n is record n mod 8 at revision n, made from (id, n) alone, so any
revision can be checked and made again. Each save writes littlefs first,
then the card, then records n as committed in NVS (`seq`):

- **littlefs:** write `crash/c3.tmp`, sync and close it, then rename it
  over `crash/c3.txt`. littlefs's rename replaces the old file in one
  commit.
- **card:** FatFs's `f_rename` cannot replace an existing file; it returns
  `FR_EXIST`. So the code writes and syncs `c3.tmp`, then removes
  `c3.txt`, then renames `c3.tmp` to `c3.txt` (`saveRecord` in
  `store_tests.cpp`). Between the remove and the rename the record exists
  only as the temp, and a reset there leaves it missing with a complete
  temp. That is the expected FAT result, and the design's answer is to
  rewrite the card copy from internal flash.

Every boot while a crash test exists, before anything is written:

1. **FAT check** of the card (read-only, `fat_check.cpp`): reads the
   whole first FAT, compares it with the second, walks every folder and
   follows each entry's cluster chain.
2. **Record check** of both volumes against the committed count C: the
   record being saved at the reset was (C + 1) mod 8; every other record
   should hold its last committed revision.
3. **Repair:** every record is put back to revision C's state and temps
   are removed, and the loop goes on from C + 1.

#### Driving it

The coordinator runs it with the host script, which owns the serial port,
resets the chip at random moments, and tallies the boots' checks:

```sh
.pio-core/penv/bin/python -I scripts/storage_probe_crash.py --port PORT \
  --start --resets 40 --log ../crash-run.log
```

It sends `crash start`, waits for saves, then 40 times: waits 0.3 to 6 s
(random, `--min-delay`, `--max-delay`), resets the chip, waits for the USB
port to come back, sends `crash report` until the last boot's check comes
back, prints one line, and waits for saves to resume. At the end it prints
the tally. `--stop` sends `crash stop` at the end; `--seed` repeats a run's
delays; `--replay LOG` tallies a saved log without a device;
`--self-test` checks its parser.

The default reset is the one esptool's hard reset uses on the USB
Serial/JTAG port: RTS high with DTR low for 200 ms. If that does not reset
this unit, `--method esptool` runs `esptool --no-stub chip-id` instead,
whose connect resets the chip into download mode (that reset is the
interruption) and resets it again into the app. Every boot line and every
`crash report` line carries the reset reason, `reset=usb/21` for example
(ESP-IDF's name and the ROM's code), so the log shows which kind it was.

By hand instead: start the test from the screen, press the reset button
or pull USB a few dozen times, and after each boot send `crash report`
(or read the boot lines).

#### What each result means

`sprobe: crash check vol=lfs verdict=... committed=C in_flight=c3 ...`
counts the records in each state, and a `sprobe: crash record` line
follows for each record that is not intact, or has a temp.

| State | Meaning |
|---|---|
| `intact` | Not the record being saved, and holds its last committed revision. |
| `old` | The record being saved, still at its previous revision. The reset came before the save took effect. |
| `new` | The record being saved, already at revision C + 1. The save took effect; the reset came before the commit to NVS. |
| `unwritten` | Never saved yet, and absent, as it should be. |
| `missing` | Should exist and does not. |
| `torn` | Exists but fails its check: `check=empty`, `bad_header` (cut short in the header, or another record's id) or `bad_hash` (cut short, or half old and half new). |
| `stale` | Valid, but older than a revision that was committed: a completed save was lost. |
| `future` | Valid, but newer than any save that was started. Should be impossible. |

A `tmp=1` on a record line is a temp left over; `tmp_usable=1` means it is
complete and holds a revision that may stand (the old or the new one).

| Verdict | Meaning |
|---|---|
| `ok` | Every record intact, old, new or unwritten. A temp may be left over. |
| `recoverable` | Some record missing or torn, but its temp is complete and holds the old or new revision, so a store could promote it. Expected on the card, in the remove-then-rename gap. |
| `damaged` | A record lost, stale or impossible, with no usable temp. |
| `not_mounted` | The volume did not mount. On littlefs after a reset, that is itself a finding: the boot never formats it. |

What to expect, if littlefs holds to its design: littlefs always `ok`,
with `old` or `new` for the record being saved. The card `ok` or
`recoverable`.

`sprobe: fat check` fields, for the card's whole volume:

| Field | Meaning |
|---|---|
| `lost`, `lost_chains` | Clusters marked in use in the FAT but in no file or folder, and how many chains they form. What a write cut between allocating and recording the file leaves. Harmless to the files, but the space is gone until a computer's disk check frees it. |
| `cross_linked` | Clusters in two chains at once. Should be 0. |
| `bad_chains` | A chain that runs into a free, reserved or out-of-range entry before its end. |
| `size_mismatch` | A file whose chain is not the length its size needs. |
| `fat_copy_diff_sectors` | Sectors of the first FAT that differ in the second. FatFs writes both; a reset between the two writes leaves them different. |
| `fsinfo_free` | FAT32 only: the free count the FSINFO sector claims, -1 otherwise. |
| `used`, `free`, `referenced`, `files`, `dirs`, `ms` | For context. With nothing lost, `used` equals `referenced`. |

Lost clusters accumulate: the check reports the volume as it is, so a
count that grows from one boot to the next is new. The probe never frees
them.

### 3. Clock

At every boot the probe scans the I2C bus (SDA 39, SCL 38, the touch
bus), logs which addresses answer and what the SDK says lives there, and
checks that the clock's address is not also the touch controller's or the
gauge's. If 0x51 answers it reads registers 0x00 to 0x0F and logs them raw
and decoded, with the chip's own flags: `vl=1` means its supply dropped
and the time may be wrong, `stop=1` that the clock is stopped.

1. Tap **Set clock** once (the build's time), or send
   `clock set 2026-11-29 15:04:05` with the real time. The log reads it
   back.
2. Tap **Restart, check clock**. The probe notes the time, restarts, and
   after the boot logs `sprobe: clock reset_check before=... after=...
   gap_s=N kept=1` when the clock moved forward by 0 to 30 s and has no VL
   or STOP flag.
3. The `alive` line every 10 s carries the clock's time, so its drift
   against the log's own timestamps can be read off a long run.

A power-off test (does the chip keep time with the device off?) is the
owner's, later: set it, power off, wait, power on and read the boot line.

## The log

One line per event, `key=value`. Times are ms unless the key says `_us`.

| Line | When | Main fields |
|---|---|---|
| `firmware` | first | `board`, `controller`, `rtc_type`, `build`, `built` |
| `boot` | once | `reset`, `scratch_offset`, `scratch_size`, `scratch` (allowed or refused), `reason` |
| `sd` | each card check | the organizer's card line (see [sd-card.md](sd-card.md)) |
| `volume` | boot | `vol`, `mounted`, `used_kb`, `total_kb`, `err` |
| `lfs format` | when the scratch area is formatted | `offset`, `size`, `ok`, `err`, `ms` |
| `i2c scan` | boot | `count`, `found` (address:name, ...) |
| `i2c addresses` | boot | `rtc`, `touch`, `touch_alt`, `gauge`, `conflict` |
| `clock read` | boot, `clock read` | `found`, `valid`, `time`, `vl`, `stop`, `century`, `weekday`, `regs` (0x00 to 0x0F in hex), `t` |
| `clock set` | Set clock | `ok`, `source`, `to`, `readback` |
| `clock restart` / `clock reset_check` | Restart, check clock, and the boot after | `before`, `after`, `gap_s`, `kept`, `reset` |
| `timing ... step=` | each step | `vol`, `n`, `ok`, `ms`, and per step: create `file_us_med`, `file_us_p95`, `file_us_max`, `bytes`, `used_kb`; scan `list_ms`, `headers_ok`; read `valid` |
| `summary` | after each size | `create_ms`, `remount_ms`, `scan_ms`, `list_ms`, `read_ms`, `delete_ms`, `bad` |
| `crash start` / `stop` / `clear` | | `ok`, `committed`, `saves` |
| `crash save` | each save | `n`, `id`, `lfs_us`, `card_us`, `commit_us` |
| `crash boot` | each boot with a crash test | `boot` (count since start), `committed`, `armed`, `reset` |
| `fat check` | each check | see above |
| `crash check` / `crash record` | each check | see above |
| `crash repair` | after each check | `rewritten`, `removed`, `tmp_removed`, `extras_removed` |
| `crash report` ... `crash report end` | `crash report` | the last check again |
| `alive` | every 10 s | `rtc`, `crash`, `committed`, `saves` |
| `refresh` | each screen refresh | `kind`, `call_ms` |

Example of the format (made-up values, not from a device):

```
sprobe: summary vol=lfs n=500 ok=1 create_ms=6200 remount_ms=40 scan_ms=900 list_ms=60 read_ms=1500 delete_ms=4100 bad=0 bytes=561234
```

## What the SDK says about the clock chip

From `third_party/freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h`
at the vendored commit `de19f15`. Not checked on the device; the probe
exists to check it.

- Line 785: `RtcType` has `Pcf8563` among others; line 795, the
  `SensorsConfig` field `rtcAddr` ("PCF8563 = 0x51").
- Lines 372-376: `FREEINK_CAP_RTC` is on for `FREEINK_DEVICE_X4PRO`, so
  the SDK's Rtc library (not vendored here) compiles its driver for it.
- Lines 1933-1935, the X4 Pro profile's header: "Hardware-confirmed
  profile: ... 1-bit SDMMC with GPIO5 enable, BM8563 RTC, and CW2017
  gauge."
- Line 1977: "GT911 touch on the SHARED I2C bus SDA39/SCL38 (with RTC 0x51
  + CW2017 gauge 0x63), addr 0x5D (alt 0x14), 400 kHz."
- Lines 2034-2038, the profile's `sensors` field: "BM8563 RTC (PCF8563
  register-compatible, class XTEink::BM8563Driver in the dump) at I2C
  0x51, sharing the GT911 touch bus SDA39/SCL38 at 400 kHz (recovered:
  driver init at IROM 0x420a2834 adds device 0x51 ...). Bus 0 (Wire),
  matching the touch driver", then
  `{39, 38, 400000, 0x51, 0, 0, 0, RtcType::Pcf8563, ImuType::None}`.
- Line 2028: the CW2017 fuel gauge at 0x63 on the same bus.
- Around line 1535 is the M5Paper S3's profile, not the X4 Pro's: its
  comment at lines 1551-1555 calls its BM8563 at 0x51 "shared with the
  GT911 ... like the X4 Pro's shared touch/RTC bus".

So by the SDK, three devices share one bus: GT911 at 0x5D or 0x14, the
clock at 0x51, the gauge at 0x63. No two addresses are the same. The SDK's
evidence for the clock is a reverse-engineered driver in the stock
firmware, which the profile calls hardware-confirmed; nothing in the SDK
says whether the chip has a backup supply.

## Verified and believed

Verified, offline:

- The env builds with no warnings from this project's code. The
  organizer's build is unchanged (see [dev-journal.md](dev-journal.md)).
- Host tests (`scripts/host_test.sh`, `test_storage_probe`): the record
  format catches every cut of a record and a half-old, half-new file; the
  timing test's steps, log lines and failure paths; the crash check
  against model volumes that lose power at every call of a save, in a
  littlefs style and a FAT style, followed by the repair; detection of
  stale, torn, missing, impossible and foreign records; the FAT check
  against FAT12, FAT16 and FAT32 images built in the test, with and
  without an MBR, clean and with lost chains, a cross-link, a bad chain,
  a size mismatch and FAT copies that differ; the clock's register
  decoding, dates from 2000 to 2099, and its set and reset check; the
  probe's boot, buttons, commands and screens; 60 random resets in a row.
  Three deliberate breakages (no remove before a FAT rename, a stale
  record taken for an old one, lost clusters not counted) were each caught.
- `scripts/storage_probe_crash.py --self-test` parses sample lines in the
  probe's format.

Believed, needs the device:

- Every timing, and every crash result.
- That esptool's RTS reset resets this unit over USB Serial/JTAG, and that
  the port comes back under the same name.
- That esp_littlefs accepts the copied partition record: it calls only
  `esp_partition_read`, `_write` and `_erase_range` on it (from the
  library's symbols), which use the record's address and size.
- That a clock chip answers at 0x51, and whether it keeps time.

## Limits

- **A reset is not a power cut.** A chip reset stops the ESP32-S3 between
  or during its flash commands, but the flash chip keeps its power, so a
  page program or erase it has already started finishes. Pulling power
  can leave a half-programmed page, which littlefs is also designed to
  survive, but this test does not show that. The card is the same: on a
  reset GPIO5 floats, and whether the card loses power then depends on
  the board, which is not known.
- The littlefs area is 6 MiB, not the several MB data partition the
  design plans; littlefs slows as it fills, and 1,000 files of up to 2 KB
  use about 4 MB of it (each file over 512 bytes takes its own 4 KB
  block).
- All files of a size are in one folder, as the design has them.
- The card's timing depends on the card; the coordinator's is a 2 GB FAT16
  card.
- The crash test's saves follow each other with no pause, which is harsher
  than real use, and makes the record being saved the most likely place
  for a reset.
