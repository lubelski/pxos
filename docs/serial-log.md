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

## The `log` serial command

| Command | Does |
|---|---|
| `log` | prints the counters since boot or the last reset |
| `log reset` | zeroes them, then prints them |
| `log blocking` | the core's own behaviour (timeout 100 ms), counters zeroed |
| `log nonblocking` | the default (timeout 0), counters zeroed |

It answers:

```
ui: log mode=nonblocking lines=812 dropped_lines=40 dropped_bytes=2950 notes=1 write_ms=3 write_max_us=410 slow_writes=0
```

- `lines`: log writes offered; `dropped_lines`, `dropped_bytes`: what the
  port did not take; `notes`: `ui: log dropped` lines sent.
- `write_ms`: total time inside log writes; `write_max_us`: the longest
  one; `slow_writes`: writes of 10 ms or more.

The counters are in RAM. They are kept through light sleep and lost on a
restart or deep sleep, which also brings the mode back to nonblocking.
Reading them needs a program reading the port, but they count what happened
while none was.

## Checking on the device

To compare before and after on one build:

1. Flash, and open a serial terminal on the port.
2. Send `log blocking`. Close the terminal and leave the cable in.
3. Use the device for a minute: tap through the launcher and a few apps.
   Note how touch feels. Do not let it sleep.
4. Open the terminal again and send `log`. A stall shows as a large
   `write_ms`, `write_max_us` near 2,000,000 and `slow_writes` above 0.
5. Send `log nonblocking`. Close the terminal, and repeat 3 with the same
   taps.
6. Open the terminal and send `log`. Expect `write_max_us` in the hundreds
   at most, `slow_writes=0`, and, if the port was full, `dropped_lines`
   above 0 and a `ui: log dropped ...` line just before the answer.

If step 4 shows no slow writes either, the log was not the cause, and the
slowdown on the cable is elsewhere. A sleep between steps 2 and 4 can end
the stall on its own: the sleep's `flush()` gives up and clears the core's
`connected` flag, and the core then stops waiting until the host reads
again.
