# Headless simulator

A host build of the firmware that runs on the Mac with no device and no
window. It compiles the firmware's own `src/main.cpp` and
`src/probe/render.cpp`, unchanged, against small stand-ins for the Arduino
core and the FreeInk drivers. A script taps the screen and presses the Home
pad, waits for the firmware's own log lines, and saves what the simulated
panel shows as PNG.

It is a software simulator. It does not emulate the ESP32-S3, the GT911, or
the e-ink panel. Hardware is the authority on everything the
[hardware journal](hardware-journal.md) lists. A passing simulator run is
not hardware validation.

## Commands

```sh
./scripts/sim_build.sh   # builds .pio/sim/x4sim with the system C++ compiler
./scripts/sim_test.sh    # builds, runs every case in sim/scenarios/, checks them
```

`sim_test.sh` writes logs, screenshots, and the host test's reference renders
to `dist/sim/` (or the folder given as its argument), and exits non-zero on
any failure. The whole suite takes about 4 seconds, most of it compiling.
`./scripts/build.sh` replaces `dist/`, so run `sim_test.sh` after it.

Needs only Apple clang and the vendored FreeInk headers in
`third_party/freeink-sdk/`. No SDL, no PlatformIO, no network.

To run a script by hand:

```sh
.pio/sim/x4sim --script '0:WAIT:session n=1;200:TAP:96,96;0:WAIT:tap n=1;0:SHOT:out.png;0:QUIT'
.pio/sim/x4sim --script-file sim/scenarios/miss.txt
.pio/sim/x4sim --script-file sim/scenarios/mirrored.txt --touch-truth S--
```

Firmware log lines go to stdout exactly as the device prints them. The
simulator's own lines (`sim: ...`) go to stderr.

## Script

The grammar is the subset of crosspoint-simulator's
`CROSSPOINT_SIM_INPUT_SCRIPT` this firmware needs, so scripts read the same
in both. Steps are `<ms>:<action>`, separated by `;` or newlines. A line
starting with `#` is a comment.

| Action | Meaning |
|---|---|
| `TAP:x,y[,hold]` | A finger on portrait pixel (x, y) for `hold` ms, default 80 |
| `HOME[:hold]` | The Home pad held for `hold` ms, default 80 |
| `WAIT:regex` | Wait until a firmware log line matches (ECMAScript) |
| `SHOT:path` | Save the panel as a 480x800 portrait PNG |
| `QUIT` | Exit 0 |

- `<ms>` counts from the start of the run or from the last matched WAIT.
- A WAIT sees lines logged since the last TAP or HOME, and after a match
  the next WAIT searches only later lines.
- A WAIT that matches nothing within 30,000 ms exits 1
  (`--wait-timeout-ms`). A bad script exits 2. A run that passes
  `--max-ms` (600,000) without QUIT exits 3.
- Numbers are plain decimal digits that fit in 32 bits. A sign, a
  non-digit, or a value above 4,294,967,295 exits 2, as does a TAP outside
  0..479 by 0..799 and a `--max-ms` above 2,147,483,647 (which keeps the
  virtual clock from wrapping). A step whose due time or release time would
  pass 4,294,967,295 ms exits 2 when the run reaches it.

WAIT steps are the assertions. A scenario fails when the firmware does not
log what the script waits for.

Time is virtual. The clock moves only when the firmware calls `delay()` or
when a simulated refresh blocks. The same script gives the same log, to the
millisecond, on every run.

## How it fits together

| Piece | Where | What it is |
|---|---|---|
| Firmware | `src/main.cpp`, `src/probe/` | Unchanged production code. `setup()` and `loop()` run as on the device. |
| Board profile | `third_party/freeink-sdk/.../BoardConfig.h` | FreeInk's real header, so the touch profile the firmware reads is the SDK's `XTEINK_X4_PRO`. |
| Stand-ins | `sim/include/` | `Arduino.h`, `Wire.h`, `EInkDisplay.h`, `InputManager.h`, `XteinkDetect.h`, plus 2 headers only `BoardConfig.h` needs. Each declares only what the firmware calls, with the SDK's signatures. |
| Runner | `sim/sim.cpp` | `main()`, the script, the virtual clock, the simulated touch panel, and screenshots. |
| PNG writer | `test/host/portrait_png.h` | Shared with the host tests, so both write identical files for the same framebuffer. |

## What is modeled

| Behavior | How | Based on |
|---|---|---|
| Panel framebuffer | 800x480, 1 bit per pixel, MSB first, 1 = white, the FreeInk layout. A refresh copies it to the "glass". SHOT saves the glass, upright. | `FreeInkDisplay.h`, `render.h` |
| Refresh time | `displayBuffer()` blocks the virtual clock 1612 ms (full) or 596 ms (fast) | Call durations logged on the one unit, 2026-11-29 |
| Panel controller | `applyXteinkDisplayController()` promotes the profile to UC8279 and returns true | The unit's boot log: `controller=6 promoted=1` |
| GT911 presence | ACK at 0x5D only | The unit's boot log: `gt911_ack=0x5d` |
| Touch mounting | A finger at portrait (x, y) reports raw (x, y), which is the `S-Y` profile. `--touch-truth` picks one of the 8 swap/flip codes instead, to simulate a unit mounted differently. | Two 5/5 passes on hardware, only `S-Y` fitting |
| Touch driver | Edge flags, the profile transform, release keeping the last x/y, held time, a Home tap on release under 700 ms | `InputManager::pollGt911` at `de19f15`, by reading |
| Polling | The driver is sampled only when the firmware calls `update()`, so contacts during a blocking refresh are seen only after it | Same |

The touch-mounting inverse in `sim/sim.cpp` is written out on its own and
does not call `src/probe/geometry.h`. A bug in the firmware's transforms
therefore shows up as a failed case and is not masked by sharing code.

## What only hardware can tell

- How the panel looks: waveforms, ghosting, contrast, partial-refresh
  artifacts, and whether the hatch and crosshair read on glass.
- Finger-to-visible latency. The 596 ms is how long a driver call blocked,
  not when the change showed.
- Real touch noise, jitter, multi-touch, edge range, and GT911 report timing.
  Simulated taps are exact pixels, one contact at a time.
- I2C, SPI, power rails, sleep, RTC, frontlight, battery, USB CDC stalls.
- Rendering time. Drawing costs no virtual time, so `down_to_refresh_ms` is
  always 0 here.
- The panel-controller probe, the ESP32 itself, flash layout, and boot.

## Test cases

`sim_test.sh` runs these and also checks refresh counts and the boot lines.

| Case | Checks |
|---|---|
| `five-hits` | 5/5, `sdk_fits=1`, `fits=S-Y`. Start, two-hits, and done screens equal the host test's renders byte for byte. |
| `miss` | A tap in the gap between targets 1 and 2 counts for target 2 as a miss, and the pass moves on. Summary `hits=4/5 sdk_fits=0 fits=none`. |
| `home-reset` | Home mid-pass logs `probe: home` and starts pass 2 with a full refresh. The screen equals the start screen. |
| `done-reset` | A tap on the done screen starts pass 2 and is not scored. |
| `tap-during-refresh` | A contact that starts during a refresh is not accepted (see below). |
| `mirrored` | With `--touch-truth S--`, the firmware reports `fits=S--` and `hits=1/5`. The done screen equals the host test's mirrored render. |

| Miss, done | Second finger during a refresh |
|---|---|
| ![](screens/sim-miss-done.png) | ![](screens/sim-tap-during-refresh.png) |

### A contact during a refresh

The firmware does not accept a contact that starts while the panel is
refreshing. The simulator shows this takes two forms, because the driver is
polled only between refreshes:

- A finger that lands during the boot full refresh and stays down is a new
  press at the first poll, so the firmware logs `ignored`.
- A second finger that lands during a fast refresh, after the first finger
  has lifted, merges with the first contact. The first poll after the
  refresh still sees a finger down, so the driver reports no release and no
  new press. The firmware logs no `tap` or `ignored` line for it. Only the
  `up` line's `last_raw` shows the second finger's position.

The second form follows from reading `pollGt911` and is reproduced here. It
has not been seen on the device. It matters for a fast tapper: a tap that
lands inside the 596 ms window after the previous one is dropped silently.

## Why not crosspoint-simulator

[crosspoint-simulator](https://github.com/crosspoint-reader/crosspoint-simulator)
at `74a116d` already
models the X4 Pro and has the script grammar used here. It was read in full
(`README.md`, `FORKING.md`, `CLAUDE.md`) and not linked, for three reasons.

- **It replaces CrossPoint's HAL, not FreeInk's drivers.** Its touch, Home
  key, script, and screenshot code lives in `HalGPIO.cpp` and
  `HalDisplay.cpp`, which implement CrossPoint's `HalGPIO` and `HalDisplay`.
  This firmware calls FreeInk's `EInkDisplay` and `InputManager` directly.
  The simulator's own `EInkDisplay.h` and `InputManager.h` are empty stubs
  (`InputManager` has only `begin`, `update`, `isPressed`, `getHeldTime`),
  and they would shadow the real headers.
- **It needs CrossPoint's application code to compile.** `HalGPIO.cpp` and
  `HalDisplay.cpp` include `GfxRenderer.h`, and `HalGPIO.cpp` declares
  `extern GfxRenderer renderer`. Other files include `Logging.h`,
  `AppVersion.h`, `LcpLicense.h`, `Crypto.h`, `ContentProtection.h`, and
  `network/*.h`. As a PlatformIO library all 24 `.cpp` files build, so it
  would pull in CrossPoint's renderer, network, and DRM headers, or need a
  fork that strips them.
- **It needs SDL2, which is not installed** (`sdl2-config` not found). Its
  headless mode is SDL's dummy video driver, still an SDL build.

What was taken instead: the script grammar (`TAP`, `HOME`, `WAIT`, `SHOT`,
`QUIT`, times from the last WAIT, a WAIT timeout of 30 s that exits 1) and
the coordinate convention (portrait logical pixels). Screenshots are PNG,
not BMP, and come straight from the framebuffer, not an SDL renderer.

Linking it would make sense again if this firmware adopts CrossPoint's
`GfxRenderer` and HAL. For a FreeInk-direct firmware, the stand-in headers are 176 lines and the
runner about 400, and together they cover every call `main.cpp` makes.

## Adding to the firmware

When the firmware calls an SDK or Arduino function the stand-ins lack, the
simulator fails to compile with the missing name. Add it to the matching
header in `sim/include/` with the SDK's signature, and model it from the SDK
source, not from what the firmware expects. When the firmware moves past the
probe, scenarios move with it. Keep them as scripts whose WAIT lines are the
checks.

An interactive window is not built. If one is wanted later, it belongs in
the runner, drawing the same glass buffer, and must not change the headless
path.
