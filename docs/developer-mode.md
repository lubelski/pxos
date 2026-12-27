# Developer mode

Trying a change on the device used to need the owner's hands for every tap,
while a computer recorded the serial log, and the timing kept missing. The
owner, 2026-12-05: "what if we had a 'dev mode' we could enable on the
device and you could control it remotely?" Developer mode is that, over the
USB cable: while it is on, serial commands tap the screen, press the
buttons, open apps, wait for the screen to settle and take a screenshot, and
`scripts/device.py` sends them from the Mac, one step at a time or from a
file.

Checked in the host tests and the simulator; not yet on the device.

## Turning it on

**Preferences > Developer > Dev Mode**, a toggle, the last row of the
panel, under Battery. The label is "Dev Mode" on screen (owner,
2026-12-08: "let's rename this to 'Dev Mode'"). Off by default.

- **Stored** with the other settings: settings format 11 adds one byte at
  the end, 1 on and 0 off. A format 10 record (44 bytes) loads with it off.
- **Not in a snapshot's settings.txt,** so a restore never turns it on and
  never turns it off.
- **Logs:** `ui: toggle name=developer_mode on=1`, then
  `ui: developer_mode on why=preferences` (or `off`) when it is tapped, and
  `ui: developer_mode on why=boot` at every start while it is on.

Why a switch: anyone with the cable can already flash the device, so this
is not a lock. It is there so nothing drives the interface by accident, such
as a stray line from a terminal program, while the device is in use.

## The commands

Each is one line on the serial port, as the other commands are
([serial-log.md](serial-log.md)). With developer mode off, every one but
`dev status` answers `ui: dev refused reason=off command=NAME` and does
nothing. A line it cannot read answers `ui: dev refused reason=WHY
line="..."` (`unknown`, `bad_number`, `bad_button`, `too_long`, `no_name`).

| Command | Does | Answers |
|---|---|---|
| `dev status` | whether developer mode is on, and what is on screen. Works with it off. | `ui: dev status mode=on screen=... page=... overlay=... orientation=upright w=480 h=800 bits=1 floating_bar_slots=5 settled=1` |
| `dev screen` | what is on screen: the app and screen, page, overlay, keyboard, as the `ui: shown` lines say it | `ui: dev screen screen=sync:idle page=1/1 overlay=none orientation=upright w=480 h=800` |
| `dev tap X Y` | a touch at X, Y, lifted after 80 ms | `ui: dev tap x=X y=Y portrait=PX,PY ms=80` |
| `dev hold X Y MS` | the same, lifted after MS ms (1 to 10000) | `ui: dev hold x=X y=Y portrait=PX,PY ms=MS` |
| `dev flick X Y X2 Y2 [MS]` | a touch at X, Y lifted at X2, Y2 after MS ms (150 by default): a flick on a list's content ([scrolling.md](scrolling.md)). It moves there at an even speed | `ui: dev flick x=X y=Y to=X2,Y2 portrait=PX,PY to=PX2,PY2 ms=MS` |
| `dev down X Y` | a touch at X, Y that stays down, so that `dev settle` and `dev shot` show what is under it. With no `dev up` it lifts after 60 s | `ui: dev down x=X y=Y portrait=PX,PY ms=0` |
| `dev move X Y [MS]` | that touch moved to X, Y, at once or at an even speed over MS ms (at most 10000); `dev settle` waits for it. Refused (`reason=no_touch`) with none down | `ui: dev move x=X y=Y portrait=PX,PY ms=MS` |
| `dev up` | that touch lifted where it is | `ui: dev up portrait=PX,PY held_ms=N` |
| `dev press left`, `right`, `bottom` | a side button, or the pad below the screen | `ui: dev press button=left` |
| `dev press bottom-long` | the home button held: opens or closes the floating bar ([launcher.md](launcher.md#the-home-button-and-the-floating-bar)); then `dev tap` on a slot. `press slot N`, the device bar's, is refused since the bar went | `ui: dev press button=bottom-long` |
| `dev press power` | the power button's press: the device sleeps | `ui: dev press button=power` |
| `dev press power-long` | the power button held 2 s: the frontlight on or off | `ui: dev press button=power-long` |
| `dev open NAME` | an app by its launcher name or whole name, any case (`sync`, `Prefs`, `Preferences`), or a card app's folder, leaving the screen shown as Home does | `ui: dev open app=Sync` |
| `dev apps` | the card's apps ([card-apps.md](card-apps.md)), a line each | `ui: dev apps found=1 card=in`, then `ui: dev apps app=counter name="Counter" category="Utilities"` |
| `dev apps put KEY FILE start`, then `HEX`…, then `end` | one of an app's files (`app.txt`, `main.lua`, `icon.txt`) written to the card: begun, its bytes 80 a line, and written and read back. `scripts/card_apps_steps.py` writes these | `ui: dev apps put app=counter file=main.lua so_far=80 ok=1`; at the end `bytes=403 crc32=f078a80e written=1` |
| `dev apps remove KEY` | an app's files and folder deleted from the card | `ui: dev apps removed app=counter ok=1` |
| `dev apps forget KEY` | an app's state and preferences, deleted from the device; its records stay | `ui: dev apps forgot app=counter found=1` |
| `dev home` | back to the launcher, as Home does; nothing when it is there already with nothing open, where Home would change the category | `ui: dev home` |
| `dev settle [MS]` | waits until the screen has settled, at most MS ms (10000 by default, at most 120000) | `ui: dev settled ms=N refreshes=N`, or `ui: dev settle timeout ms=N` |
| `dev shot [MS]` | settles as above, then sends the screen | the frame below |
| `dev hang` | saves what is in memory as a restart does, then stops the loop: the [watchdog](power.md#the-watchdog) restarts the device 60 s later. Refused in the simulator (`reason=simulator`), which has no watchdog | `ui: dev hang saving=1 watchdog_s=60`; the next boot `ui: power reset=task_wdt` and `ui: coredump when=boot found=1 task=loopTask ...` |
| `dev crash` | the same save, then a deliberate panic, for the core dump ([serial-log.md](serial-log.md#after-a-crash)). Refused in the simulator | `ui: dev crash saving=1 watchdog_s=60`; the next boot `ui: power reset=panic` and `ui: coredump ... reason="abort() was called ..."` |

**Coordinates** are the screen's as held, x to the reader's right and y
down: 480 x 800 upright, 800 x 480 turned. That is the frame of the
screenshot, so a point read off a screenshot is the point to tap, held any
way. The answer gives the touch controller's portrait point too (`ui: tap`
lines, the simulator's `TAP`, the host tests' `tapPoint()` use it); upright
the two are the same. A point off the screen is refused (`reason=off_screen`).
A touch on the open keyboard answers without its places, as a finger's
`ui: tap` line does there ([serial-log.md](serial-log.md#what-is-not-in-it)):
`ui: dev tap kb=1 ms=80`, and so for `hold`, `down` and a `flick` that
starts or ends on it; a `dev move` onto it, and every line after for the
same touch, `ui: dev move kb=1 ms=MS` and `ui: dev up kb=1 held_ms=N`.

**The same path as a finger.** A tap or hold goes into the queue the touch
controller's contacts go into in `loop()` (`src/main.cpp`), as a contact
down and, after its time, up with how long it was held, so a flick slot, a
pressed launcher icon and a refresh under way all treat it as a finger.
Unlike a finger's, it is taken during a refresh in the blocking build too.
A second touch while one is down is refused (`reason=touch_down`). The
buttons go into the same queue as the real ones. Each counts as activity:
auto-sleep and idle compaction wait again.

**Auto-sleep.** While developer mode is on and a computer is on the USB
cable, auto-sleep is held off entirely, so a script never finds the device
asleep. "On the cable" is the port seeing the computer's start-of-frame
packets (`power::board::usbHost()`, the core's `HWCDC::isPlugged()`); a
charger with no computer does not count, and charging holds auto-sleep off
by itself anyway ([power.md](power.md)). On battery, developer mode's
commands only count as activity, as a touch does. The hold logs once as it
starts or ends: `ui: developer_mode sleep_hold on why=usb` (or
`why=switch` when developer mode was turned on with the cable in, `why=boot`
at a start with both), and `ui: developer_mode sleep_hold off why=battery`
(or `why=switch`). The power button still sleeps it. The simulator's
`USB:on|off` step and `--usb` option put its model computer on the cable.
`power::DevSleepHold` decides, tested in `test_power`.

**The power button.** `press power` sleeps as the button's press does,
once nothing is left to draw, and `device.py` warns that it will. Nothing
over the cable wakes the device: only
the power button, or a running timer at its end ([power.md](power.md)). A
sleeping device answers no command, and a deep sleep's wake is a boot.
`press power-long` turns the light on or off, as holding the button 2 s
does, and never sleeps.

**Settled** means nothing is left to draw or refresh: no input queued, no
touch down but one `dev down` is holding still, no refresh under way (the async refresh's end seen), no second
step waiting (an app opening after its icon showed pressed), no sleep
waiting. A command that acts, such as `dev tap`, answers at once, before
its screen changes; `dev settle` after it answers once the change is on the
panel. One settle or shot waits at a time (`reason=waiting`).

## The screenshot

What the App last drew into the tone buffer, which is what the panel shows
once settled: the screen as held, every pixel, any overlay too. As log lines, all with the same id:

```
ui: dev shot begin id=1 w=480 h=800 bits=1 orientation=upright bytes=48000 lines=334 crc32=3988b550 settled=1
ui: dev shot data id=1 i=0 ////////////...
...
ui: dev shot data id=1 i=333 ...
ui: dev shot end id=1 ms=410
```

- **The image** runs row by row from the top left, packed most significant
  bit first: one bit a pixel in the 1-bit build (1 white, the tone's top
  bit, as the panel is given it), two in the gray build (0 black to 3
  white, by the panel's thresholds, `ui::quantize4()`). That is a grayscale
  PNG's own packing, so `device.py` writes the rows as they come.
- **Each data line** holds 144 bytes of it in base64 (192 characters), and
  `i` counts the lines from 0. Other tasks' lines may come between them.
- **The CRC-32** (zlib's) is over the packed bytes. `device.py` checks it,
  the line count and the size, and saves nothing that fails.
- **Flow control.** The log never waits on the port
  ([serial-log.md](serial-log.md)), which would drop most of a frame, so
  while a frame goes out the port waits for the computer, as the core's own
  writes do, and goes back to its mode after. If a line is still dropped
  (the computer stopped reading), the frame stops at once with `ui: dev
  shot aborted id=N reason=port`, so the loop never waits long. The loop is
  busy for the frame's time: in the simulator no time passes, on the device
  not yet measured (expected well under a second for 48 KB).
- `settled=0` (after `ui: dev settle timeout`) says the frame may be one a
  refresh was still showing.
- **No memory:** `ui: dev shot refused id=N reason=memory`.

Screenshots hold what is on the device, the owner's records too. They never
go in the repository: `device.py` refuses a folder inside it, and a pull
request's renders come from the simulator or the host tests, never from the
device.

## From the Mac: scripts/device.py

Run it with the toolchain's Python, which has pyserial, with the device
claimed and nothing else holding its port. It opens the port with DTR set
and RTS clear, as `serial_command.py` does, so the chip does not reset.

```
.pio-core/penv/bin/python scripts/device.py status
.pio-core/penv/bin/python scripts/device.py "open Sync" settle "tap 240 128"
.pio-core/penv/bin/python scripts/device.py --out ~/pxos-shots "open Memos" "shot memos"
.pio-core/penv/bin/python scripts/device.py --out ~/pxos-shots --steps docs/developer-mode-sync.txt
```

Each step is one argument, or one line of a steps file (`#` starts a
comment). The steps are the commands without `dev`, and:

| Step | Does |
|---|---|
| `shot NAME` | `dev shot`, saved as `OUT/NAME.png` (1- or 2-bit grayscale) |
| `wait-line REGEX [S]` | reads until a line matches (S seconds, 60 by default): a session's outcome, a log line |
| `pause S` | reads for S seconds |
| `send TEXT` | any serial command, as a line of its own (`memo list`, `timer 60`) |

It prints each step and its answer, and stops at the first refusal or a
step with no answer in `--timeout` seconds (5): the device may be asleep,
in a Sync session (which reads no commands until it ends, so a steps file
waits for its outcome with `wait-line`), or on a build without developer
mode. `--verbose` prints every line sent and read; a line starting `wifi`
is shown as `wifi ...`, as `serial_command.py` shows it. `--out` is
required for `shot` and must be outside the repository.
`--from-log LOG --out DIR` saves the screenshots in a saved log, no port:
`sim_test.sh` checks the framing that way against the simulator.

The example, [developer-mode-sync.txt](developer-mode-sync.txt): open Sync,
a screenshot, press its button, wait for `ui: sync app outcome=`, settle,
another screenshot.

## In the simulator

The simulator runs the same `src/main.cpp`, so its `SERIAL:` steps take the
same commands: `SERIAL:dev tap 285 247`, `SERIAL:dev settle`. A scenario can
use them in place of `TAP` where coordinates as held read better.
`sim/scenarios/ui-developer-mode.txt` runs them all, upright and turned, in
both render modes; `sim_test.sh` checks that each screenshot sent over
serial, read back by `device.py`, is the simulator's own `SHOT` of the same
moment pixel for pixel, and that the panel's screens are the host tests'.

## Where the code is

| What | Where |
|---|---|
| The commands' parsing, the gating, the screenshot's packing, base64 and CRC | `src/dev/dev_command.h`, `.cpp`, pure C++, tested in `test/host/test_dev.cpp` |
| Carrying them out: the touch queue, settle, the frame | `devCommand()`, `serviceDev()`, `devSendShot()` in `src/main.cpp` |
| `dev hang`, `dev crash` | `devBreak()` in `src/main.cpp` |
| `dev open`, `dev home` | `App::devOpenApp()`, `App::devHome()` in `src/ui/app_dev.cpp` |
| The switch | `Settings::developerMode` (`src/ui/settings.h`), the Developer panel in `src/ui/app_preferences.cpp`, tested in `test_ui.cpp` (`test_settings_format`, the Auto-sleep picker's test) |
| The Mac's side | `scripts/device.py`, tested offline by `scripts/test_device.py` |

## Later: over Wi-Fi

The commands are lines of text with a one-line answer, and the screenshot
is lines too, so the same `devCommand()` can take them from another source:
a sealed session over the sync pairing ([sync.md](sync.md#pairing-and-sealed-sessions))
could carry the lines both ways, and `device.py` would gain a transport
beside the port. Not built: v1 is the cable only. What would need deciding
then is which Mac may drive the device, since a pairing is a weaker claim
than holding the cable.

## Trying it on the device

Not yet done. With the device claimed:

1. Flash a build with this change. Preferences > Developer: the row shows
   Off. Choose On; the log says `ui: developer_mode on why=preferences`.
2. `device.py status` answers `mode=on`. `device.py --out DIR "shot a"`
   saves `DIR/a.png`, the screen as it is; note the `ms=` of `ui: dev shot
   end` (the loop's pause) and whether any `aborted` line comes.
3. `device.py "open Sync" settle` and `"tap 240 128"`: Sync starts as from
   a finger. `press left`, `right`, `bottom` and `bottom-long` do what the
   buttons do.
4. Turn the screen (Preferences > Screen > Orientation), take a shot,
   and tap a point read off it: the tap lands there.
5. Off again: every command but status is refused.
6. On the cable, with developer mode on: the log says `ui: developer_mode
   sleep_hold on`, and the device stays awake past Auto-sleep's time.
   Unplugged (or with a charger only): `sleep_hold off why=battery`, and it
   sleeps after Auto-sleep's time; `device.py status` on the cable again
   gets no answer until the power button wakes it.
