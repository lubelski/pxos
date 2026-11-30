# Portrait touch probe

A diagnostic firmware that finds out how the X4 Pro's touch coordinates line
up with its screen when the device is held upright. It shows five numbered
targets in portrait, asks for them to be tapped in order, and then says on
screen whether FreeInk's touch mapping fits. It logs raw and mapped
coordinates with timing over USB, but the on-screen result is enough to tell
whether the mapping is right.

## What the screen shows

![Start screen](screens/probe-0-start.png)

- Five squares, 160 px each: the four corners clockwise from top-left (1 to
  4), then the center (5). The drawn square is the hit region.
- The target to tap next has a thick border. "TAP n" repeats its number.
- After a tap, that target turns solid black if the tap landed inside it, or
  striped if it landed elsewhere. A crosshair marks where the firmware thinks
  the finger was. Every tap counts for the current target, hit or miss, so a
  wrong mapping cannot trap the user on one target.
- After the fifth tap:
  - `HITS n/5`
  - `MAP OK` when all five hit with the FreeInk mapping, otherwise `MAP OFF`
  - `FIT ...`: which of the 8 swap/flip combinations put every tap within
    24 px of its target. Codes are `S` (swap axes), `X` (flip panel X), `Y`
    (flip panel Y), `-` for off. FreeInk's profile is `S-Y`. More than 2
    fits shows a count. No fit shows `FIT NONE`, which points at a range or
    scale problem rather than a rotation.
- Any tap on the done screen, or a tap on the Home pad at any time, starts a
  new pass with a full refresh.

The screens in this doc come from the host tests (`scripts/host_test.sh`),
which render the firmware's own drawing code. `package.sh` writes them to
`dist/screens/`. Copies are in `docs/screens/`.

| All five hit | Touch mirrored left-right (simulated) |
|---|---|
| ![](screens/probe-5-done-ok.png) | ![](screens/probe-5-done-mirrored.png) |

## Manual test

For whoever has the device. The hello-world build is already in `app1`, and
the 0xF000 otadata sector that boots it is already written. Only `app1`
changes.

1. Check the image offline:
   ```sh
   .pio-core/penv/bin/esptool --chip esp32s3 image-info dist/firmware.bin
   shasum -a 256 dist/firmware.bin   # compare with the report
   ```
2. Flash the app only. On the OEM layout, as this test was run:
   ```sh
   .pio-core/penv/bin/esptool --chip esp32s3 --port PORT --no-stub write-flash 0x7F0000 dist/firmware.bin
   ```
   Do not write 0xF000 again, and do not write 0x0, 0x8000, 0xE000, or
   0x10000. Never run `erase-flash`. On the organizer's layout
   (`partitions.csv`, since 2026-11-29) 0x7F0000 is inside the data
   partition: flash the probe to `app1` at 0x210000 with
   `dist/otadata-ota1-sector1.bin` at 0xF000 instead, as
   [refresh-probe.md](refresh-probe.md#build-and-flash) does.
3. Open a serial log at 115200 before or right after reset, and keep it
   for the report. Any terminal works, for example
   `.venv/bin/pio device monitor -b 115200 -p PORT`.
4. Hold the device upright, the way the hello-world square showed in the
   upper-right corner. Note:
   - whether the numbers read normally (not mirrored, not upside down), and
     whether 1 is top-left
   - whether the margins around the outer targets look even, or the bezel
     covers part of one side
5. **Pass 1, normal taps.** Tap 1 to 5 in order, near the middle of each
   square, one finger, lifting fully between taps. After each tap note
   whether the crosshair sits under the fingertip and roughly how long the
   change takes to show. Photograph the done screen.
6. **Pass 2, edges.** Tap anywhere to restart. This time tap each corner
   target as close to the glass corner as possible, and the center target
   on its center. This records the edge range in `raw_x` and `raw_y` of the
   summary line.
7. **Pass 3, Home pad.** Tap the Home pad mid-pass. The screen should reset
   to the start state and the log should show `probe: home`.
8. Optional, for real latency: film a few taps with a phone in slow motion,
   with finger and panel in frame. Frames from finger contact to the first
   visible change are the only measure of visible latency this probe
   supports.
9. Send back the photos, the notes from steps 4 and 5, and the serial log.

Restoring the stock firmware is unchanged: step 7 in
[x4-pro-bringup.md](x4-pro-bringup.md).

## How the mapping is checked

Three frames:

| Frame | Size | Meaning |
|---|---|---|
| raw | about 480x800 (FreeInk doc) | what the GT911 reports |
| panel | 800x480 | the display's native framebuffer frame |
| portrait | 480x800 | x right, y down, device upright |

**Panel to portrait.** The probe uses CrossPoint's `Portrait` orientation
(`lib/GfxRenderer/GfxRenderer.cpp`, `rotateCoordinates` and `tapToLogical`):
panel `(x, y)` is portrait `(479 - y, x)`. That puts panel (0,0) at the
portrait top-right, which is where the owner saw the hello-world square. A
mirror would also put (0,0) there, so the observation alone does not rule out
a mirror. The numbers on screen do: mirrored glyphs would show at once.

**Raw to panel.** FreeInk's X4 Pro profile at `de19f15` sets `swapXY` and
`flipY` over panel ranges 0..799 and 0..479. `InputManager::pollGt911`
applies it. With the Portrait rotation after it, the two reduce to
portrait = raw. In other words, the GT911's own frame would already be the
upright portrait frame. That is consistent, but it is not proof. The SDK's
evidence disagrees with itself:

- `BoardConfig.h` says "swapXY + flipY (confirmed by corner-tap)".
- The commit that set it (`0c795d5`) is titled "Fix mirrored X-axis on
  touchscreen by enabling flipX", yet it sets `flipY`, not `flipX`.
- `docs/xteink-x4pro-support.md` still says "`flipX`/`flipY` pending a
  corner-tap test", and later in the same file gives INT and RST swapped
  relative to the profile.

So the probe does not trust the profile. Before `InputManager::begin()` it
copies the live profile, then sets the touch mapping to identity (no swap, no
flip, range 0..65535, which `mapTouchAxis` passes through unchanged).
`getTouchPoint()` then returns raw controller values. The probe applies the
saved profile itself with `probe::rawToPanel`, a copy of the driver's
transform that the host tests check. Each tap also tests all 8 swap/flip
combinations against the target the user was asked to tap. One pass of five
taps leaves exactly one combination standing for each of the 8 possible true
mappings (host test `test_session_identifies_each_reachable_truth`).

The probe reuses FreeInk's GT911 driver (power rail, reset, address select,
polling, release). It adds no touch driver of its own. The only direct bus
access is a boot-time ACK probe at 0x5D and 0x14 for the log line.

## Refresh and debounce

- One full refresh at boot and at each new pass.
- One fast refresh per accepted tap, nothing else. The loop polls every 5 ms
  and draws only on an accepted press.
- A press is accepted only if the finger was up at some poll after the last
  refresh finished. One contact gives at most one refresh, and a contact that
  starts while the panel is refreshing is not accepted.
- The probe reacts on touch-down, not on release, to keep feedback latency
  low. The tap position is the first sample of the contact.
- The refresh happens before the log line is printed. A USB host that is
  attached but not reading can stall a print for up to 100 ms
  (`HWCDC` `tx_timeout_ms`), and that must not delay the feedback.

## Log lines

All lines start with `probe:` and use `key=value`. Times are `millis()` since
boot.

| Line | When | Main fields |
|---|---|---|
| `boot` | once | board, panel controller, panel and portrait size |
| `touch` | once | `gt911_ack` (address that answered, 0x00 if none), `sdk_map` code, the profile's swap/flip/ranges, `matches_de19f15` |
| `session` | each pass | `why` (boot, tap_after_done, home_key), `refresh_call_ms` |
| `tap` | each accepted tap | `expect`, `raw`, `panel`, `portrait`, `hit`, `result`, `contacts`, `fits`, `down_ms`, `down_to_refresh_ms`, `refresh_call_ms` |
| `up` | each release | `held_ms`, `last_raw` |
| `ignored` | press not accepted | `reason`, `raw` |
| `summary` | after the fifth tap | `hits`, `sdk_fits`, `fits`, `raw_x` and `raw_y` ranges seen |
| `home` | Home pad tap | |
| `alive` | every 10 s | press and refresh counts, next target |

Example of the format (made-up values, not from a device):

```
probe: tap n=1 seq=3 expect=2 raw=391,95 panel=95,88 portrait=391,95 hit=2 result=hit contacts=1 fits=S-Y down_ms=8123 down_to_refresh_ms=41 refresh_call_ms=512
```

**What the timing fields mean.** `down_ms` is when the firmware first saw the
contact. That is after the finger landed, by up to one GT911 report period
plus one 5 ms poll. `down_to_refresh_ms` covers drawing the frame.
`refresh_call_ms` is how long `displayBuffer()` blocked, which ends when the
controller reports done. None of these is the time until the change is
visible on the glass, and host-side serial timestamps are not either. Visible
latency needs the slow-motion video in step 8.

## Verified and believed

Verified, offline:

- The firmware builds with 0 warnings. 412,936 bytes flash, 26,456 bytes
  static RAM.
- Host tests pass (`scripts/host_test.sh`, about 432,000 checks with ASan
  and UBSan): portrait/panel round trip for every pixel, the corner
  mapping, rotation is not a mirror, `mapAxis` matches the SDK including
  clamping, identity mapping passes raw through, SDK profile plus Portrait
  equals raw for every in-range point, target layout and order, inference
  zones do not overlap, each of the 8 true mappings is identified by one
  pass, and drawing at and past every edge stays inside the framebuffer
  (guard bytes on both sides).
- The rendered screens above come from the same `render.cpp` the firmware
  links.
- `probe::rawToPanel` is a line-by-line copy of the transform in
  `InputManager::pollGt911` at `de19f15`, by reading both.

Believed, needs the device:

- The GT911 comes up with this driver and profile (FreeInk says confirmed on
  hardware). `gt911_ack` in the log checks it.
- The raw range is about 0..479 by 0..799. Pass 2 checks it.
- The FreeInk mapping (`S-Y`) is correct. Pass 1 checks it.
- The panel is not mirrored. Step 4 checks it.
- The fast refresh is clean enough on this panel for the hatch and crosshair
  to read. Not seen on a device yet.

## Limitations

- Single contact. With more than one finger down the first contact is used,
  and `contacts` in the log shows the count.
- The 16 px margin is a guess. The FreeInk profile has bezel insets of
  9/7/3/7 px but does not say which edge is which in portrait, so the probe
  stays clear of all of them rather than rely on it.
- The panel is not put to sleep between taps.
- The probe keeps the touch profile at identity for its whole run. Any other
  `InputManager` feature that reads normalized coordinates (`wasTouchTap`,
  swipes) would be wrong in this build. The probe uses none of them.
