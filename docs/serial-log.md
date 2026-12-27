# The serial log

Every `ui: ...` line the organizer prints goes through `serial_log::print()`
(`src/log/serial_log.h`), never straight to `Serial`. A write that the USB
port cannot take at once is dropped, never waited on, and a later line says
how much was lost. The `log` serial command reads back how long the loop
spent inside log writes, so a stall can be measured after the fact.

## Why

The owner found touch much slower whenever the device was on its USB cable,
and fine on battery. The suspect was the log: the device's `Serial` is the
ESP32-S3's USB Serial/JTAG port (`ARDUINO_USB_MODE=1`,
`ARDUINO_USB_CDC_ON_BOOT=1`), and the Arduino core's driver for it can wait
inside a write. Whether that is what slowed touch is not yet measured on the
device; the steps are below.

## What the core does

Read in the toolchain's Arduino core, `framework-arduinoespressif32` 3.3.11,
`cores/esp32/HWCDC.cpp` (and `HWCDC.h`, `Print.cpp`):

- **Buffers.** `begin()` makes a 256-byte transmit ring buffer
  (HWCDC.cpp 420-425); the ISR moves it to the 64-byte USB FIFO in packets
  whenever the host picks one up (137-224).
- **The timeout.** `tx_timeout_ms` is 100 ms by default (105), set with
  `setTxTimeoutMs()` (504-506).
- **"Connected".** `isCDC_Connected()` (268-291) is false when
  `isPlugged()` is false, otherwise the `connected` flag. `isPlugged()` is
  ESP-IDF's `usb_serial_jtag_is_connected()` (HWCDC.h 73-77), which counts
  the port as connected "so long as it is receiving SOF packets from the
  host, even if ... the serial port is not opened" (its header,
  `usb_serial_jtag.h`). `connected` is set when the ISR sees the host read a
  packet or send data (148, 239), and cleared only by a bus reset (248), by
  `isPlugged()` going false, or by a `flush()` that gives up (656-659).
- **A write while connected** (`write()`, 540-623): takes the driver's
  lock with the timeout, then puts the bytes in the ring buffer with
  `xRingbufferSend(..., tx_timeout_ms)` (590). When there is no room it
  tries again, up to 20 times in a row (582), before returning a short
  write. The comment at 570-580 names this case: the host app stopped
  reading, `isPlugged()` stays true, and the write returns what it queued.
  The counter is per call, so **each** write can wait about 20 x 100 ms =
  2 s once the ring buffer is full. `Serial.printf()` is one `write()` per
  call (Print.cpp 46-70).
- **A write while not connected** (547-555): `flushTXBuffer()` (293-343)
  throws away the oldest bytes to make room and never waits. This is the
  battery case: no SOF, so `isPlugged()` is false.
- **The core's own debug output** (`cdc0_write_char`, 345-362) waits the
  same timeout per character when connected.
- **`flush()`** (629-662) waits while the ring buffer drains, giving up
  after `tx_timeout_ms` 1 ms steps with no progress; giving up clears
  `connected` and throws the ring buffer away. With the timeout at 0 it
  gives up at once.

So the code supports the suspect in this shape: on the cable, once
`connected` is true, a host that stops reading (a terminal closed, or none
open) leaves `isPlugged()` true, the ring buffer fills, and every further
log write on the UI loop waits up to about 2 s. What the code does not
settle: whether `connected` turns true with no program ever having opened
the port (it needs an IN_EMPTY interrupt, which depends on the chip and on
whether the computer polls the port's IN endpoint while no program has it
open), and whether the computer stops polling when a program closes the
port. The measurement below answers both for this device and computer.

## What the firmware does

- `power::board::setSerialBlocking(false)`, at boot and by default, sets the
  core's transmit timeout to 0. A write that finds no room now returns at
  once: the core's 20 retries each wait 0 ticks. A line that does not fit
  whole is dropped whole, since the ring buffer takes a write as one item
  (a line longer than 256 bytes can go out in part).
- `serial_log::Log` counts what the sink did not take. Before the next line,
  it sends `ui: log dropped bytes=N lines=N` for everything lost since the
  last such line, starting on a new line if a write stopped partway. When
  that note does not fit, the next line is dropped too and counted, so the
  note always comes first after a gap.
- Each call into the sink is timed with the chip's microsecond clock: the
  total, the longest, and the count of calls of 10 ms or more.
- The log is locked, so the card and Wi-Fi workers' lines do not interleave
  with the UI's.
- `power::board::flushLog()` (before sleep, and now before a restart) is the
  one deliberate wait. It sets the timeout to 100 ms for its `flush()` and
  back to the log's setting after, since at 0 the core's `flush()` would give
  up at once and throw the pending text away. It still waits at most about
  200 ms (`docs/power.md`).
- The simulator's port takes every line, so the simulator logs exactly as
  before.

## What is not in it

What the owner wrote or has is not logged: a memo's, a task's or an event's
text, a contact's fields, a category's name, a book's title, a file's name.
A log is copied into a report or read by someone helping, and the line before
a sleep is kept in RTC memory besides. A line says which by its number and
how much by its size:

```
ui: memo saved id=0000000a index=10 bytes=15 ok=1
ui: category show app=memos category=2
ui: reader open book=1e75ef4a spine=3/3 place=0 why=reopen
ui: kb key=*
ui: tap seq=41 kb=1 t=183220
ui: up seq=41 held_ms=70 kb=1
```

Until 2026-12-10 memos', tasks' and events' first words, every key typed but a
password's, and those names were. The host tests fail if one is logged
(`kOwnersWords` in `test_ui.cpp`).

Nor is a secret: the Wi-Fi password, or Instapaper's token
([instapaper.md](instapaper.md)), however it came (typed, from the card's
file, or in a fetch's header, which logs only `auth=`), nor the
Instapaper account's name. An Instapaper article's title, author and
address are the owner's too: its lines give the host and the file name
(`instapaper_<id>.html`) only. The host tests and `sim_test.sh` fail if
the placeholder token, account, or an article's title is in a line.

A touch on the on-screen keyboard is logged without its place: on the
keyboard a place is a key, so the places of the taps that typed a Wi-Fi
password would spell it. Its sequence number and time stay, so a touch
problem can still be followed, with `kb=1` for `x=X y=Y` (the release's
`last=X,Y` too, and developer mode's `dev tap` and the rest, see
[developer-mode.md](developer-mode.md)). That is any touch while the
keyboard is open that comes down in its place, or lifts there: upright from
its rule down across the whole width, turned the strip's keys out to the
screen's edge, for every field typed into, not only a password
(`App::touchOnKeyboard()`, `test_touch_on_keyboard` in `test_ui.cpp`).
Every other touch keeps its place. Until 2026-12-26 every tap's place was
logged.

Some lines still say something of the owner's, for a reason:

- **The answers to a command that asks for it:** `memo list`, `category
  list`, and developer mode's screenshot. And a command that is not
  understood is said back.
- **Calc's numbers** (`ui: calc key=7 display="7"`), which are how its
  simulator case reads its display.
- **When, and not what:** the days Datebook shows, an event's hours, a task's
  due date.
- **Where a tap was,** but on the keyboard (above). It is the only record
  of what the touch controller saw.
- **A card app's own words,** from its files: its name, and what is wrong
  with it. A script's error is Lua's message, and could quote what it was
  given.

## The `log` serial command

| Command | Does |
|---|---|
| `log` | prints the counters |
| `log reset` | zeroes them, then prints them |
| `log blocking` | the core's own behaviour (timeout 100 ms), counters zeroed |
| `log nonblocking` | the default (timeout 0), counters zeroed |

It answers, and every boot prints the same line with `at_boot`:

```
ui: log mode=nonblocking lines=812 dropped_lines=40 dropped_bytes=2950 notes=1 write_ms=3 write_max_us=410 slow_writes=0 boot=3 since=2
```

- `lines`: log writes offered; `dropped_lines`, `dropped_bytes`: what the
  port did not take; `notes`: `ui: log dropped` lines sent.
- `write_ms`: total time inside log writes; `write_max_us`: the longest
  one; `slow_writes`: writes of 10 ms or more.
- `boot`: this boot's number since the last power-on (1 after a power-on);
  `since`: the boot the counters started in. `since` lower than `boot`
  means the counters came through one or more resets.

The counters, the mode and any drops not yet reported are kept in RTC
memory that no boot sets (`RTC_NOINIT_ATTR`, `power::board::logRecord()`),
with a check value and the build id's hash. They survive a reset from the
USB port, a software restart, a panic and deep sleep, and start afresh on
a power-on, a new build, or a record that fails its check. They start in a
new boot (`since`) on `log reset` or when a mode is chosen. The boot line
prints them before this boot adds to them, so after a reset it says what
the last boot left.

## Developer mode's commands

With Preferences > Developer > Dev Mode on, `dev ...` commands tap,
press the buttons, open apps, wait for the screen to settle and send a
screenshot ([developer-mode.md](developer-mode.md)); `scripts/device.py`
sends them from the Mac. The screenshot is the one time the log waits on
the port by design besides `flushLog()`: while its frame goes out the core's
timeout is set to 100 ms, as `log blocking` sets it, so the computer reading
paces it, and it goes back after. The frame stops at the first line the
port still does not take, so a computer that stopped reading costs the
loop a few seconds at most (the core's 20 tries of 100 ms for each of the
first two lines). The counters count its lines as any others.

## Opening the port resets the chip

On this Mac, opening the port from pyserial with `dtr=False` and
`rts=False` reset the device each time (a fresh `ui: boot`). That is the
USB Serial/JTAG controller's own reset, worked by the port's DTR and RTS
lines, not anything the firmware does:

- esptool resets an ESP32-S3 on this port by setting RTS with DTR clear
  (`USBJTAGSerialReset` in the toolchain's `esptool/reset.py`: "Reset" at
  RTS=1, DTR=0, then both clear to run). DTR set with RTS clear is the
  boot-mode strap, which does not reset by itself.
- The reset should show in the boot's `ui: power reset=usb` line:
  ESP-IDF's `ESP_RST_USB` ("Reset by USB peripheral"), believed to come from
  the chip's `RESET_REASON_CORE_USB_UART` (0x15, "USB UART resets the
  digital core") or `..._USB_JTAG` (0x16) in `soc/reset_reasons.h`. Being a
  reset of the digital core, it should keep RTC memory, which is what lets
  the log's record through (believed; the device's `since` shows it).
- Believed, not checked: macOS raises DTR and RTS together when a program
  opens the port. pyserial then applies `dtr` before `rts`, so `dtr=False`
  passes through DTR clear with RTS still set, which is the reset. Closing
  can do the same if DTR drops first while RTS is set.
- The chip can refuse this reset: `RTC_CNTL_USB_CONF_REG` has
  `USB_RESET_DISABLE` (bit 17, `soc/rtc_cntl_reg.h`). The firmware does not
  set it, because esptool flashes over this port by the same reset, and
  setting it would mean putting the device in download mode by hand.

To open the port without a reset, keep DTR set and clear only RTS, so the
lines never stand at RTS set with DTR clear:

```python
import serial
s = serial.Serial()
s.port = "/dev/cu.usbmodemXXXX"   # the device's port
s.baudrate = 115200
s.dtr = True    # applied first: stays set
s.rts = False   # then RTS clears: DTR=1, RTS=0, no reset
s.open()
```

Whether a reset happened shows anyway: `boot` goes up by one for each, and
the `ui: power` line at boot says `reset=usb`.

`scripts/serial_command.py` opens the port this way and sends commands, so
nothing needs typing in a terminal program. Run it with the toolchain's
Python, which has pyserial:

```
.pio-core/penv/bin/python scripts/serial_command.py log
.pio-core/penv/bin/python scripts/serial_command.py --grep '^ui: log' "log reset" log
.pio-core/penv/bin/python scripts/serial_command.py --wait 10   # listen only
```

The port is `--port` or else the one `/dev/cu.usbmodem*`; it stops if
there are none or several. Each command's answer is read for `--wait`
seconds (1.5 by default), or until a line matches `--until`. Whatever the
port held before the first command is read and dropped. A `wifi` command,
and any line read that starts with `wifi`, prints as `wifi ...`.
`scripts/flash.sh` uses it with `--boot-summary` to read the boot after a
flash ([x4-pro-bringup.md](x4-pro-bringup.md#updating-the-organizer)).

## Checking on the device

A reset of the chip also starts the core's USB driver afresh with its
`connected` flag clear, and a stall needs it set. So the check notes the
resets, and the counters say what happened between them.

1. Open the port as above and send `log blocking`. Note `boot`.
2. Close the port and leave the cable in. Use the device for a minute: tap
   through the launcher and a few apps, and note how touch feels. Do not
   let it sleep.
3. Open the port as above and send `log`. If the open reset the chip,
   read the `ui: log at_boot ...` line instead: it holds what the last boot
   left. A stall shows as a large `write_ms`, `write_max_us` near 2,000,000
   and `slow_writes` above 0. `mode=blocking` should still show.
4. Send `log nonblocking` and repeat 2 with the same taps.
5. Open the port and send `log` (or read the boot line). Expect
   `write_max_us` in the hundreds at most and `slow_writes=0`, and, if the
   port filled, `dropped_lines` above 0 and a `ui: log dropped ...` line
   before the answer.

If `boot` went up between 1 and 3, the closing or opening reset the chip;
the counters still hold, but a reset in the middle of the taps would have
cleared the stall's condition, so repeat with the lines handled as above.
If step 3 shows no slow writes either, the log was not the cause, and the
slowdown on the cable is elsewhere. A sleep between steps 1 and 3 can end
the stall on its own: the sleep's `flush()` gives up and clears the core's
`connected` flag, and the core then stops waiting until the host reads
again.

## After a crash

ESP-IDF writes a core dump to the `coredump` partition (112 KB at
`0xfe4000`, `partitions.csv`) at every panic, task watchdog and interrupt
watchdog: the framework's sdkconfig has `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH`
in ELF form, and the panic output itself goes to a USB port that is about
to reset, so it is usually lost. The boot after such a reset
(`ui: power reset=panic`, `task_wdt` or `int_wdt`) prints the dump's
summary once, the line after `ui: power`:

```
ui: coredump when=boot found=1 task=loopTask pc=0x4201a2b3 cause=29 vaddr=0x00000000 backtrace="0x4201a2b3 0x4201f00c 0x42008e11" depth=3 corrupted=0 elf=3f2a9c01b same_build=1 reason="StoreProhibited"
```

- `task`: the FreeRTOS task that crashed. A watchdog reset names the task
  the watchdog was waiting for when it was on the other core
  (`loopTask` for a hang of the loop, [power.md](power.md#the-watchdog)).
- `pc`, `backtrace`: where it stopped, and the return addresses of the
  calls that led there, innermost first; `depth` how many, `corrupted=1`
  when the walk met a frame it could not read.
- `cause`, `vaddr`: Xtensa's exception cause (EXCCAUSE: 28 a load from a
  bad address, 29 a store, 0 an illegal instruction) and the address it
  faulted on.
- `elf`: the start of the crashed image's ELF SHA-256, as ESP-IDF's boot
  banner prints it; `same_build=1` when it is the image running now, so
  the addresses can be read against this build's `firmware.elf`.
- `reason`: the panic's own words (`abort() was called at PC ...`,
  `task_wdt`), any quote or control character made `?`.

Only names and addresses are printed. The dump also holds copies of every
task's stack, which can hold whatever was being worked on; they stay in
flash and are never printed. `found=0` says there is no whole dump.

| Command | Does |
|---|---|
| `coredump` | prints the summary again, `when=command` |
| `coredump erase` | erases the dump: `ui: coredump erase ok=1`; the next `coredump` says `found=0` |

Neither needs developer mode. The dump stays until it is erased or the
next crash writes over it, so a `coredump` long after a crash can be of an
older build (`same_build=0`).

To turn the addresses into functions and lines, use the `firmware.elf` of
the build that crashed (`dist/firmware.elf`, kept by `build.sh`; check
`same_build=1`, or the `elf=` prefix against that build's boot banner):

```sh
.pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line \
  -pfiaC -e dist/firmware.elf 0x4201a2b3 0x4201f00c 0x42008e11
```

The whole dump, with every task's backtrace (useful after a watchdog
reset, where the loop is not the only task of interest), can be read off
the device with esptool and decoded with ESP-IDF's `esp-coredump`, if it
is installed (it is not part of this repository's toolchain):

```sh
.pio-core/penv/bin/esptool --chip esp32s3 read-flash 0xfe4000 0x1c000 coredump.bin
esp-coredump info_corefile --core coredump.bin --core-format raw dist/firmware.elf
```

That file holds the tasks' stacks: keep it off anything public.
