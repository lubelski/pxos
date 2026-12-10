# Refresh and tap probe

A measurement firmware for the on-screen keyboard. It answers two questions
on the device, with numbers in the serial log:

1. **Partial refresh.** How long does a windowed refresh of the cursor line
   (480 x 56 px at y 336) take, against a whole-screen fast refresh? Does it
   stay clean over many updates, and after how many does a full refresh
   become necessary?
2. **Lost taps.** Are taps lost while the panel refreshes? Does reading
   touch during the refresh, from FreeInk's busy-wait hook or with its async
   refresh, keep every tap?

It is its own PlatformIO env, `x4pro-refresh-probe`, built from
`src/refresh_probe/` and the probe font in `src/probe/render.cpp`. The
organizer build does not include it. On the organizer's layout
(`partitions.csv`) it runs from `app1`, beside the organizer in `app0`.

![Menu](screens/refresh-probe-menu.png)

## Build and flash

```sh
./scripts/build.sh                 # sets up the toolchain; replaces dist/
./scripts/build_refresh_probe.sh   # writes dist/refresh-probe/
```

`dist/refresh-probe/` holds `firmware.bin`, `firmware.elf`, `MANIFEST.txt`
and `SHA256SUMS`. On the organizer's layout, flash it into `app1` with the
otadata sector that boots `app1`:

```sh
.pio-core/penv/bin/esptool --chip esp32s3 image-info dist/refresh-probe/firmware.bin
.pio-core/penv/bin/esptool --chip esp32s3 --port PORT --no-stub write-flash \
  0x310000 dist/refresh-probe/firmware.bin 0xF000 dist/otadata-ota1-sector1.bin
```

To go back to the organizer, which is still in `app0`, write both otadata
sectors: `write-flash 0xE000 dist/otadata-ota0.bin`. Do not write 0x0,
0x8000 or 0x10000 for a probe, and never run `erase-flash`. (Before the
move to the organizer's layout the probe went to 0x7F0000, the OEM
layout's `app1`. That address is now inside the data partition. Until
2026-12-09 it went to 0x210000, which is now inside `app0`.)

Keep a serial log open at 115200 from boot to the end. Every line the probe
writes starts with `rprobe:`.

## Running the tests

The menu has six buttons. The bottom button (the pad under the screen) goes
back to the menu from any test. Nothing needs a reflash.

1. **Time refreshes.** Tap it and put the device down. For about a minute
   the probe inverts a strip 46 times on its own: each of the nine cases
   below, 2 to 6 times. Watch which part of the screen flashes each time. A
   table of median times shows at the end. Tap to go back.

   | Case | Portrait rectangle | Refresh |
   |---|---|---|
   | line | 480 x 56 at y 336 | window |
   | half line | 240 x 56 at y 336 | window |
   | cell | 24 x 56 at x 8, y 336 (one character) | window |
   | column | 24 x 400 at x 8, y 56 | window |
   | text area | 480 x 400 at y 56 | window |
   | fast | the line changes, whole screen refreshed | fast |
   | line y+4 | 480 x 56 at y 340: top off the 8 px grid | window, expected to fall back |
   | line h60 | 480 x 60 at y 336: height off the 8 px grid | window, expected to fall back |
   | full | the line changes, whole screen refreshed | full |

   The column and the half line separate the panel's two axes (see "What
   the SDK does"). The two off-grid cases should take as long as `fast` and
   flash the whole screen; if they don't, the fallback is not what the code
   says.
2. **Typing by eye.** Type on the keyboard, one key at a time. Each key
   redraws only the cursor line with a window refresh. The number at the
   right of the line counts redraws since the last clean. Keep typing and
   watch the line and the text around it for grey ghosts. When the line
   looks dirty, tap **Clean**: the log records how many redraws it took. Do
   that two or three times. **Mode** switches between Window and Fast (the
   whole screen redraws on each key), to compare speed and look.
3. **Lost taps: plain.** Count your taps out loud. Tap the box 20 times,
   as fast as you can, one finger. Stop and wait. Three seconds after the
   last tap the result shows. Write down the number you tapped next to the
   screen's `HANDLED`. Tap to run again; run each mode two or three times.
4. **Lost taps: polled.** The same, with touch read during each refresh.
5. **Lost taps: full.** The same, with a whole-screen fast refresh per tap.
6. **Lost taps: async.** The same, with FreeInk's async refresh and touch
   read while the panel is busy.

What the four lost-tap modes do:

| Mode | Refresh per tap | Touch read during the refresh | A touch that began during a refresh |
|---|---|---|---|
| plain | window, the line | no | rejected, as the organizer does today |
| polled | window, the line | yes, from FreeInk's busy-wait slice hook, every 5 ms | queued and counted; one more refresh shows them all |
| full | whole-screen fast | no | rejected |
| async | whole-screen fast, `displayBufferAsync` | yes, the loop keeps running | counted at once; the next refresh shows them all |

The result screen shows:

- `HANDLED`: taps the test counted. Compare it with the number you tapped.
- `SEEN`: touch-down edges the firmware read from the GT911.
- `SEEN MID-REFRESH`: of those, how many it read while a refresh ran (polled
  and async only).
- `REJECTED`: seen, but the finger was already down when a refresh ended.
- `PULSE GROUPS`: bursts on the GT911's INT line (GPIO 10), counted by an
  interrupt handler, so taps made while the firmware was stuck in a
  refresh still count here. It is an independent second count. Whether one
  burst equals one tap is a belief until the device shows it: compare it
  with the number you tapped. 0 means the line showed nothing.

## The log

One line per event, `key=value`, times in ms since boot (`t=`). FreeInk
also prints its own `Wait complete: <tag> (N ms)` lines from inside each
refresh; ` 8279x4_DRF` is the waveform's BUSY wait, timed by the driver.

| Line | When | Main fields |
|---|---|---|
| `boot` | once | `controller`, `driver` (expect `UC8279`), `async_supported`, `int_pin`, `build` |
| `screen` | each screen change | `name`, `why`, `mode` |
| `refresh` | each blocking refresh | `screen`, `why`, `kind` (full, fast, window), for a window `window=` (portrait) `panel=` (what the driver got) `takes_window=` (whether the driver's alignment rule takes it), `case=` `rep=` in the timing test, `call_ms`, `done_ms`, `wait_ms`, `waits`, `polls` |
| `refresh` with `kind=fast_async` | each async refresh, when it ends | `start_ms`, `busy_ms`, `finish_ms` |
| `summary test=timing case=...` | after each case | `call_ms_min`, `call_ms_med`, `call_ms_max`, `wait_ms_med`, `done_ms_med` |
| `key` | each key in the typing test | `key`, `updates_since_full`, `mode` |
| `clean` | the Clean key | `updates_since_full` before the clean |
| `press` | each touch-down | `screen`, `mode`, `x`, `y`, `during_refresh`, `result` (handled, queued, ignored_..., menu, no_key) |
| `summary test=taps` | 3 s after a run's last tap | `handled`, `seen`, `during_refresh`, `ignored`, `refreshes`, `int_groups`, `int_edges`, `span_ms` |
| `alive` | every 10 s | `screen`, `int_edges`, `int_groups` |

Timing fields of a blocking `refresh` line:

- `call_ms`: how long the driver call blocked.
- `done_ms`: from the call's start to the end of its last BUSY wait longer
  than 20 ms, from FreeInk's busy-wait end hook. What follows it in
  `call_ms` is the post-refresh upload of the old plane.
- `wait_ms`: total time in such waits. FreeInk's begin hook fires about
  21 ms into a wait, so this adds 21 ms per wait and is good to about 2 ms.
  The driver's own `Wait complete:  8279x4_DRF` line is exact.
- `waits`: how many waits passed 20 ms (normally 1, the waveform).
- `polls`: touch reads made from inside the waits (polled mode only).

For an async refresh: `start_ms` is how long `displayBufferAsync` blocked,
`busy_ms` the time from its return until `refreshBusy()` was false (to the
5 ms loop), and `finish_ms` how long `waitRefreshComplete()` blocked.

None of these is the time until the change is visible on the glass.

Example of the format (made-up values, not from a device):

```
rprobe: refresh n=12 screen=timing why=timing kind=window window=0,336,480,56 panel=336,0,56,480 takes_window=1 case=line rep=3 call_ms=300 done_ms=250 wait_ms=200 waits=1 polls=0 t=61234
```

## What the SDK does

From reading FreeInk at the vendored commit (`third_party/freeink-sdk/`,
paths below under `libs/display/FreeInkDisplay/`). Not checked on the
device; the probe exists to check it.

**Windowed refresh.**

- `include/FreeInkDisplay.h:283-284`: `displayWindow(x, y, w, h)` is marked
  EXPERIMENTAL. Coordinates are the panel's native 800 x 480 frame.
- `src/FreeInkDisplay.cpp:900-919`: the facade finishes any pending async
  refresh, then calls the driver's `displayWindow` with the framebuffer and
  no previous frame (single-buffer build). With the output inverted it does
  a whole-screen fast refresh instead. It blocks until done.
- `src/driver/Uc8279X4Driver.cpp:532-554`: the X4 Pro's UC8279 driver takes
  the window only if `x` and `w` are multiples of 8, the rectangle is on the
  panel, and the old plane is valid (a refresh has completed since boot and
  no grayscale pass is pending). Otherwise it does a whole-panel fast
  refresh. Panel x is portrait y, so a portrait strip needs its top and its
  height on the 8 px grid; its left edge and width are free.
- `src/driver/Uc8279X4Driver.cpp:400-464`: either way it uploads the whole
  framebuffer as the new plane (DTM2, 600 gate rows of 100 bytes, with the
  120-gate offset), then starts the DU waveform.
- `src/driver/Uc8279X4Driver.cpp:466-523`: the window is the partial window
  command (PTL, 0x90): x start rounded down and x end rounded up to the byte,
  gate rows offset by 120. It then waits up to 50 ms for BUSY to drop.
- `src/driver/Uc8279X4Driver.cpp:556-574`: after the BUSY wait it leaves
  partial mode and uploads the whole framebuffer again as the old plane
  (DTM1), the baseline for the next refresh.
- The SPI clock for the X4 Pro is 10 MHz
  (`libs/hardware/BoardConfig/include/BoardConfig.h:1031`), so the two plane
  uploads are about 2 x 48 ms whatever the window. A window shortens only
  the waveform.

Two consequences, both beliefs until the timing test shows them:

- **Change nothing outside the window before a window refresh.** The
  driver drives only the window, then records the whole framebuffer as
  shown. A change outside the window is never drawn, and later refreshes
  will not see it as a change either, until a full refresh. The host tests
  check that this probe keeps the rule.
- **The cursor line may not be much faster than a fast refresh.** The
  driver's comment says the waveform scans gate lines and the window narrows
  the scan. On this panel the gates run along the panel's 480 px axis, which
  is portrait x. A full-width portrait line covers every gate, so if the
  waveform time follows the gates, the line saves little and a narrow
  portrait column saves a lot. The half line, cell and column cases test
  this.

**Async refresh.**

- `include/FreeInkDisplay.h:172-202`: `displayBufferAsync` pushes the frame,
  starts the waveform and returns; `refreshBusy()` reports whether the panel
  is still busy; `waitRefreshComplete()` finishes it; `supportsAsyncRefresh()`
  says whether the driver really returns early. Any blocking display call
  first finishes a pending async refresh.
- `src/driver/Uc8279X4Driver.h:89`: the UC8279 X4 driver reports async
  support (`supportsAsyncDisplay() = true`).
- `src/FreeInkDisplay.cpp:742-806`: in a single-buffer build the async call
  allocates a second 48 KB buffer once (a shadow of the frame being shown),
  so the framebuffer may be redrawn as soon as the call returns. It falls
  back to a blocking refresh if the output is inverted, the driver has no
  async path, or the allocation fails.
- `src/FreeInkDisplay.cpp:692-699`: `refreshBusy()` reads the BUSY pin; it
  does not finish the refresh. `waitRefreshComplete()` runs the driver's
  `displayFinish`, which uploads the old plane (about 48 ms of SPI).
- There is no async windowed refresh: `displayWindow` always blocks. So the
  async mode refreshes the whole screen.

**Busy waits and touch during a blocking refresh.**

- `src/bus/EpdBus.cpp:346-360` and `392-398`: on this panel (BUSY polarity
  `UcIdleHigh`) every wait, including the waveform's, is a 1 ms polling loop.
  After 20 ms it calls the begin hook once and then the slice hook on every
  step; the end hook when the wait ends (`EpdBus.h:183-194`).
- The probe's slice hook reads the GT911 every 5 ms during the wait and
  returns false, so FreeInk's own 1 ms delay and the wait are unchanged.
  Touch is on I2C, the panel on SPI. Nothing is read during the two plane
  uploads (about 48 ms each), so a tap shorter than that, inside one of
  them, can still be missed.
- `libs/hardware/InputManager/src/InputManager.cpp:2571-2583`: after the
  GT911 reset and address dance the driver leaves INT (GPIO 10) as a plain
  input, and this build has no INT wake, so the probe's interrupt handler on
  that pin does not change how touch is read.

## Verified and believed

Verified, offline:

- The env builds with no warnings; `esptool image-info` reports a valid
  ESP32-S3 image. The organizer build is unchanged in size.
- Host tests (`scripts/host_test.sh`, `test_refresh_probe`): the portrait to
  panel rectangles and the driver's alignment rule for every case; the menu
  and keyboard layout; each test's flow and log lines against a fake panel
  with a virtual clock; that before every window refresh nothing changed
  outside the window, and that the framebuffer never changes while a
  blocking refresh runs, including when touches arrive from inside it; that
  no text runs off the screen. Two deliberate breakages were each caught.
- The screens in this doc come from the host tests, which run the same
  drawing code as the firmware.

Believed, needs the device:

- Every timing claim above, and whether the window is faster at all.
- That reading the GT911 from inside the BUSY wait is harmless to the
  refresh.
- That the GT911 pulses INT while touched and one burst is one tap.
- That `displayBufferAsync` returns early on this panel, as the code says.

## Limitations

- Single finger. The probe uses the first contact.
- The typing test reads touch only between refreshes, as the organizer
  does, so typing fast drops keys there. The lost-taps test measures that.
- A refresh's own SPI uploads and the async start and finish block the
  loop, so touch is not read during them in any mode.
- The timing test changes the same rectangle back and forth; how text
  ghosts after many different updates is what the typing test is for.
- The probe uses the probe's 5x7 font, not the organizer's, so the typing
  line only approximates the Memos text.
