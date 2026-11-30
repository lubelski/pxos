# The power button, sleep and wake

The device sleeps like a handheld organizer: press the power button and it
sleeps, press it again and it is back where it was, and it falls asleep by
itself when left alone. Nothing here has run on the device yet. Everything
below was checked in the host tests and the simulator, or read in the SDK
and the framework, and the text says which.

## What it does

- **A press of the power button sleeps.** The sleep starts when the button
  comes up, never while it is down: the wake is the button's level, so a
  sleep armed while it is held would wake at once. A memo being typed is
  saved first, as Done saves it, and stays open with the keyboard closed.
  An empty new memo is thrown away, back to the list, as Done does. Any
  menu, popup or dialog closes.
- **A long press (3 s or more) does the same.** The X4 Pro has no power-off
  the firmware can reach (see below), so there is no "Off" screen. The log
  says `press=long`.
- **The sleep screen** is drawn with a full refresh: "Asleep since", the
  time and date it went to sleep, the battery level when the gauge answers,
  and "Press the power button to wake." No title tab and no device bar,
  since nothing on it answers a tap.
- **Two stages.** First light sleep: the chip pauses with everything in
  memory, the panel keeps its image with its analog circuits off, and the
  touch controller's and the card's rails are off. After an hour asleep
  (`power::kLightSleepMs`) the device moves to deep sleep, which keeps only
  the chip's RTC memory. Only the power button wakes it from either stage.
  Touch and the side buttons do not, so it cannot wake in a bag.
- **Wake returns to where it was.** From light sleep the state is still in
  memory: the screen is drawn again with a full refresh. From deep sleep
  the firmware boots, reads where it was from RTC memory, and goes straight
  back: the launcher's page, the memo list's page, a memo on the page it
  was read on with the keyboard closed, a Preferences panel, or a
  placeholder app. A memo deleted since opens the list. The boot skips the
  card check.
- **Auto-sleep.** Preferences > General has an "Auto-sleep" row: 1, 2, 5
  and 10 minutes, and Never. The default is 2 minutes. Any touch or button
  starts the wait again. It does not fire while the charger's STAT line
  says charging (charging counts as activity, so unplugging starts the
  whole wait), nor while a refresh is under way or anything is left to
  draw. A storage write never spans two polls of the loop (the App's saves
  finish inside the call that makes them), so there is none under way when
  auto-sleep is checked.
- **The card.** Before sleep the card is unmounted and its slot powered
  off. After a wake Preferences > Storage says "Not checked", and Test card
  checks the card again first. The boot check is not run on a wake, so a
  wake never waits up to 2 s for a card.

The row was "Auto-off after:" and offered 1, 2, 3 and 5 minutes and Never.
A setting saved as 3 minutes loads as 5 (`ui::decodeSettings`); the stored
format is the same.

## Where the code is

| What | Where |
|---|---|
| The power button, the auto-sleep timer, the clock chip's registers, the time asleep, the sleep record | `src/power/power.h`, `power.cpp`. Pure C++, tested in `test/host/test_power.cpp`. |
| The board's calls: the button's level, the charger, the gauge, the clock chip, RTC memory, the rails, light and deep sleep | `src/power/board.h`. On the device `src/power/board.cpp`; in the simulator `sim/power_board.cpp`. |
| Sleep and wake | `src/main.cpp`: `sleepNow()`, `wakeFromLight()`, `deepSleepNow()`, and the deep-sleep wake in `setup()`. |
| The sleep screen, what is saved, and the screen to return to | `src/ui/app.h`: `App::sleep()`, `wake()`, `resumeState()`, `restore()`. `src/ui/resume.h`. Tested in `test_ui.cpp` (`test_sleep`). |
| The card powered down | `storage::Card::powerDown()`, tested in `test_storage.cpp`. |

`-DX4_POWER_LIGHT_SLEEP=0` builds the firmware with deep sleep only: the
first stage is skipped. It is there in case light sleep turns out to cost
more than it saves on the device, for instance if waking the touch
controller is unreliable.

## What the FreeInk SDK says

From `third_party/freeink-sdk/` at the vendored commit `de19f15`. Line
numbers are in `libs/hardware/BoardConfig/include/BoardConfig.h` unless
another file is named. These are the SDK's claims, read, not checked on
the device.

| Item | Where | What it says |
|---|---|---|
| Power button | 1961-1967 | "Power=GPIO3, all active-LOW (INPUT_PULLUP, no rail needed)", confirmed on hardware by the SDK. `{..., 0, 7, 3, false}`: Left GPIO0, Right GPIO7, power GPIO3, not active-high. |
| Its pull-up | `InputManager.cpp` 167-173 | `begin()` sets the power pin `INPUT_PULLUP` for an active-low button. |
| Reading it | `InputManager.cpp` 442-470, 702-707, 726-735 | `getDigitalState()` adds `BTN_POWER` from `isPowerButtonPhysicallyPressed()`, the raw GPIO level. `getPowerButtonHeldTime()` times the debounced press. |
| Master peripheral rail | 2040-2048 | GPIO1, `power.latch0`, "the OEM board-init drives it HIGH first ... without it the panel rail and the SD slot both stay unpowered". `holdPowerRails()` (2510-2547) drives it HIGH after releasing any pad hold (2491-2508). |
| Touch rail | 1977-1981, and `InputManager.cpp` 2548-2563 | The GT911 is "on an active-LOW power rail: GPIO2", and GPIO1 "must also be HIGH". `beginGt911()` releases a hold on GPIO2 ("the sleep path holds this pin ... the hold survives the deep-sleep wake reset"), drives it on and waits 50 ms, then resets the controller. |
| Card rail | 1952-1960 | GPIO5, active-low: "the sleep path drives GPIO5 HIGH to power the card down". |
| Charger | 1969-1974, 2055 | STAT on GPIO21, "driven HIGH while charging", read with no pull. |
| Battery gauge | 2027-2032 | CW2017 at I2C 0x63 on the touch bus (SDA 39, SCL 38). "BatteryMonitor uploads the 80-byte BATINFO battery profile ... if the gauge hasn't got one, then reads SoC from reg 0x04." The firmware here reads 0x04 only and uploads nothing. |
| Clock chip | 2034-2038 | BM8563, PCF8563 registers, at 0x51 on the same bus. |
| Sleep in `InputManager` | `InputManager.cpp` 281-331 | `prepareForDeepSleep()` does something only for the EEGO A4's and the Picco's controllers. For the X4 Pro's GT911 it returns true and does nothing. The firmware does not call it. |
| Touch as a wake source | `InputManager.h` 230-246 | `touchWakeIrqPin()` offers the GT911's INT for light-sleep wake. Not used: touch must not wake it. |

**Power-off.** The SDK names no power-off for the X4 Pro. Its `power`
field holds only GPIO1, which it calls a "master peripheral-rail enable",
not a battery latch. Compare the C3 X4 (1065-1071): "GPIO13 gates the
battery MOSFET ... Driving it LOW is the battery power-off", and the M5
PaperS3 (1507-1510, 1557), which powers off with a pulse on GPIO44. The
generic comment on `PowerConfig` (820-823) says "Releasing the pins later
is a software power-off", but for the X4 Pro that pin is a peripheral rail,
and the firmware does not know what else it feeds. So a long press sleeps,
and GPIO1 stays high through both stages of sleep.

**Wake sources.** The framework's `esp_sleep.h` (ESP-IDF 5.5, in the
toolchain) lists GPIO 0 to 21 as the ESP32-S3's RTC GPIOs for ext1 wake,
so GPIO3 can wake deep sleep. Light sleep uses a GPIO level wake instead
(`gpio_wakeup_enable`), which keeps the pin in the GPIO matrix. The
framework's `sdkconfig` has `CONFIG_ESP_SLEEP_GPIO_ENABLE_INTERNAL_RESISTORS=y`,
which is believed to keep the button's pull-up on in light sleep, and
`CONFIG_RTC_CLK_SRC_INT_RC=y`: the RTC timer runs from the internal RC
oscillator, which drifts, which is why the clock chip is preferred below.

## Sleep, step by step

`sleepNow()` in `src/main.cpp`, once the button is up and nothing is left
to draw or refresh:

1. Reads the gauge and the clock chip, while the touch controller, which
   shares their bus, is still powered. Reads the RTC timer.
2. `App::sleep()`: the memo saved, the keyboard and any overlay closed.
3. Writes the sleep record to RTC memory: where it is (`ui::ResumeState`),
   the clock to the millisecond, the cause, the chip's time, the timer and
   the battery, with a CRC (`power::encodeSleepRecord`, 47 bytes).
4. Logs `ui: sleep`.
5. Draws the sleep screen and refreshes it full and blocking, with
   FreeInk's `turnOffScreen` so the panel's analog circuits are off after.
6. `Card::powerDown()`: unmounts the card and powers its slot off.
7. `railsOff()`: stops driving the touch controller's reset and INT lines,
   turns GPIO2 and GPIO5 to their off level (HIGH) and holds them.
8. Light sleep for up to an hour: a low level on GPIO3, or the timer. On
   the timer it logs `ui: sleep stage=deep` and goes on to 9.
9. Deep sleep: unmounts the data partition, closes NVS, puts the panel's
   controller in its own deep sleep (`display.deepSleep()`), holds GPIO1
   high, sets GPIO3's pull-up in the RTC domain, arms ext1 on GPIO3 low,
   and sleeps.

## Wake

**From light sleep** (`wakeFromLight()`): `InputManager::begin()` powers
the touch controller again and runs its reset (the SDK's sequence, about
170 ms by its delays), the clock chip and the gauge are read, the clock
moves on by the time asleep, and the screen is drawn with a full refresh.
The press that woke it is ignored until the button is up.

**From deep sleep**: a boot whose reset reason is `deepsleep`. `setup()`
reads the record from RTC memory and checks its CRC, mounts the data
partition (memos), skips the card check, builds the App, restores the
screen, and draws it. The record is cleared once read, so the next boot is
an ordinary one. A record that does not decode boots to the launcher, as a
power-on does.

**The time to the screen** is in the wake line, `ms_to_screen`: from the
moment light sleep returned, or from the app's start after a deep sleep, to
the end of the refresh that shows the screen. After a deep sleep it does
not count the ROM's and the bootloader's time before the app starts.

## The clock across a sleep

The organizer's clock runs from the time last set, on the chip's
`millis()`. Across a sleep it moves on by the time asleep, taken from the
clock chip when it reads well before and after (a crystal), and otherwise
from the chip's RTC timer, which drifts with its internal oscillator. The
chip counts whole seconds, so each sleep's time is off by under a second
either way, and those errors do not add up. The clock keeps its
milliseconds across a sleep for the same reason. The clock after a wake is
not saved: as before, a restart or a power-on goes back to the time last
set. The clock chip is only read, never set.

## The log

One line per event, in the `ui:` style. Times are ms.

| Line | When | Fields |
|---|---|---|
| `ui: power` | boot | `reset` (the chip's reset reason: `poweron`, `deepsleep`, `sw`, `usb`, ...), `resumed` (1 when a deep-sleep record was read), `auto_sleep_min`, `light_sleep_min` (0 when built with deep sleep only) |
| `ui: input power` | a press, when the button comes up | `press` (`short` or `long`), `held_ms`, `t` |
| `ui: charging` | the STAT line changes, and at boot when it reads charging | 0 or 1, `t` |
| `ui: sleep cause=` | sleep starts | `cause` (`button` or `auto`), `press`, `held_ms`, `stage` (the first: `light`, or `deep` when built without light sleep), `idle_ms`, `from` (the screen), `battery` (-1: no answer), `charging`, `clock_chip` (`none` when it does not read well), `clock` (the organizer's), `t` |
| `ui: shown screen=sleep` | the sleep screen's refresh | as every `shown` line |
| `ui: sd off` | the card powered down | `was_mounted` |
| `ui: sleep stage=deep` | an hour of light sleep ends | `after_ms`, `wake` (`timer`), `t` |
| `ui: restore` | a deep-sleep wake, the screen restored | the screen, as in `shown` lines. `ui: restore memo_missing id=` when the memo is gone. |
| `ui: wake stage=` | the wake's screen is on the panel | `stage` (`light` or `deep`), `cause`, `reset` (`none` for light), `slept_ms`, `slept_from` (`chip` or `timer`), light only: `light_ms` (the time in light sleep by `millis()`) and `touch_ms` (the touch controller's restart); `battery`, `clock_chip`, `clock`, `ms_to_screen`, `t` |

`battery` and `clock_chip` at sleep and at wake let a long sleep be
checked against the clock chip, and the battery's drain read off.

## Flashing a sleeping device

Deep sleep turns the ESP32-S3's USB off, so the serial port disappears
while the device sleeps. In light sleep the port is believed to drop too.

1. Press the power button. The device wakes, and the port comes back
   (after a deep sleep the device boots, and USB enumerates again).
2. Flash as usual, through the ROM loader over USB ([x4-pro-bringup.md](x4-pro-bringup.md)).
   esptool's reset puts the chip into the ROM loader at once, so the
   firmware is not running to fall asleep again. Auto-sleep's shortest
   choice is a minute, and it does not fire while charging.
3. If the port does not come back, the strap way into the ROM loader is
   untouched by this firmware: hold the Left button (GPIO0, the boot strap)
   while resetting or powering on. That is inferred from the strap pin and
   has not been tried.

Nothing in this firmware changes the strap pins, holds GPIO0, GPIO19 or
GPIO20 (USB), or turns off download mode. The ROM checks the straps before
any of this code runs.

## In the simulator

`sim/power_board.cpp` models the board, chosen with `x4sim` options (see
[simulator.md](simulator.md)): the `POWER[:hold]` script step is the
button, `--battery` sets the gauge, `--charging` holds the STAT line high,
`--clock-chip none` takes the chip away. Light sleep runs the virtual clock
in 10 ms steps, and the script with it, until the button is down or the
time is up. Deep sleep writes the RTC memory next to `--flash-dir` and ends
the run, and the next run with that folder boots as a wake from deep
sleep, `--slept-ms` later. Nothing in it is measured: the gauge's level,
the chip's time and the times to sleep and wake are made up, and the
touch controller's restart takes no time there.

## What only the device can tell

- That GPIO3 wakes light and deep sleep, with the pull-ups as set here,
  and that nothing else does.
- That the GT911 comes back every time after its rail was off, and how
  long that takes. If it does not, build with `-DX4_POWER_LIGHT_SLEEP=0`
  and report it.
- Whether the I2C bus still works with the GT911 unpowered on it (the
  firmware reads the clock chip and the gauge only while it is powered,
  but RTC memory and the pull-ups are not checked).
- What the CW2017 reads at 0x04 without the firmware uploading its
  profile. If the stock firmware left the profile in the gauge, the level
  should be right.
- Whether the BM8563 answers and keeps time: no reading of it on this
  unit is in the hardware journal. The clock falls back to the RTC timer
  when it does not read well.
- Current in each stage, and so whether GPIO1 should stay high in deep
  sleep. The SDK does not say what else that rail feeds.
- Whether RTC memory keeps the record through a deep sleep on this board
  (believed: it is `RTC_DATA_ATTR`, which ESP-IDF keeps through deep sleep
  and sets again on any other boot).
- How the panel looks after an hour idle with its analog circuits off,
  and after its controller's own deep sleep.
- The USB port's behavior in light sleep.

## What to try on the device

1. Boot and read `ui: power reset=poweron resumed=0 auto_sleep_min=2 light_sleep_min=60`.
2. Press the power button briefly. Check `ui: input power press=short`, the
   `ui: sleep` line (battery, `clock_chip`), and the sleep screen.
3. Press it again after a few seconds. The port may need reopening. Check
   `ui: wake stage=light`, `touch_ms`, `ms_to_screen`, the screen it went
   to sleep on, and that taps work at once.
4. Type in a memo, press power, wake: the memo is saved and open, the
   keyboard closed. Tap the text: the keyboard opens at the end.
5. Hold the power button 4 s: `press=long`, and the same sleep.
6. Set Auto-sleep to 1 minute and leave it. It sleeps after a minute.
   With the charger plugged in (`ui: charging=1`) it does not.
7. Put it to sleep and leave it over an hour: the port goes, and
   `ui: sleep stage=deep` is the last line. Press power: it boots
   (`ui: power reset=deepsleep resumed=1`, `ui: restore ...`,
   `ui: wake stage=deep`) to the same screen. Compare `clock_chip` at
   sleep and at wake with a watch.
8. Flash it while it is asleep, by the steps above.
9. Preferences > Storage after a wake says "Not checked"; Test card checks
   the card and passes.
