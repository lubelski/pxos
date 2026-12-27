# The frontlight

The X4 Pro lights its panel from the front with two strings of LEDs, one
cool and one warm. The organizer turns the light on and off, and sets how
bright and how warm it is. WxOS shares the same settings and code, from
its device's menu ([wxos.md](wxos.md#light)). Nothing here has run on the device yet. It was
checked in the host tests and the simulator, and the hardware facts are
read from FreeInk's board profile, as the text says.

## What it does

- **Preferences > Screen > Frontlight** has three rows, a toggle and two pickers:
  - **Light**, No or Yes.
  - **Brightness:** 1 to 5, dimmest to brightest.
  - **Warmth:** Coolest, Cool, Neutral, Warm, Warmest.

  A choice takes effect at once, so the person sees what they chose.
  Choosing a brightness or a warmth also turns the light on. The three
  rows are the Frontlight section of Preferences > Screen, under Display
  and input on Preferences' first screen; a Light panel of their own until
  2026-12-27.
- **The Light action** turns the light on or off at the brightness and
  warmth the panel holds. Any control can have it: a bar slot, a side
  button or the bottom button (Preferences > Keyboard and Buttons > Side Buttons). Its icon is a sun.
  No control has it by default. It changes nothing on the screen, and an
  open menu or dialog stays open.
- **Holding the power button 2 s** does the same, as Palm handhelds'
  backlight did. It happens when the hold reaches 2 s, not when the button
  comes up, and the release that follows does nothing. A shorter press
  still sleeps ([power.md](power.md)).
- **Sleep.** The light goes off when the device sleeps, light or deep, its
  pins held at the LEDs' off level so they cannot float on. At the wake it
  comes back on if it was on. Because the choice is saved, a restart or a
  power-on also brings it back on.
- **Saved** with the other settings, in format 7. A record from before
  loads with the light off, at brightness 3 and Neutral
  ([launcher.md](launcher.md)).

## How the two strings are driven

From FreeInk's X4 Pro profile (`BoardConfig.h`, the `frontlight` entry of
`XTEINK_X4_PRO`, `{8, 25000, 10, true, 9}`), which says these are
confirmed on hardware:

| What | Value |
|---|---|
| Cool string | GPIO8 |
| Warm string | GPIO9 |
| PWM | the chip's LED PWM, 25 kHz, 10 bits (duty 0 to 1023) |
| Level | active-high: a higher duty is more light |

The firmware drives the two channels itself
(`power::board::setFrontlight`), with Arduino's `ledcAttach` and
`ledcWrite`, rather than vendoring FreeInk's `FrontlightManager`. That
library is MIT, but it carries backends for several boards (I2C LED
drivers, a PMIC, light that runs through light sleep) and needs more of the
SDK than the four libraries vendored here. Two channels and a table of
duties are a few lines.

**Brightness** is the two channels' total duty. The five steps are spaced
evenly in perceived light: the duty grows as the square of the step.

| Step | Total duty | Of full |
|---|---|---|
| 1 | 41 | 4% |
| 2 | 164 | 16% |
| 3 | 368 | 36% |
| 4 | 655 | 64% |
| 5 | 1023 | 100% |

**Warmth** shares that total between the strings: the warm string gets 0%,
25%, 50%, 75% or 100% of it, the cool one the rest. The total stays the
same, so the light keeps about the same brightness as it warms, as
FreeInk's `FrontlightManager` does it. At step 5, Neutral is 511 cool and
512 warm. Whether each string at full duty is as bright as the two at
half is not known.

`power::lightDuty()` computes the duties and is tested in `test_power`.

**Off and sleep.** Off is both pins detached from the PWM and driven low.
Before sleep they are also held (`gpio_hold_en`), which lasts through light
and deep sleep; `setFrontlight` releases the hold before it attaches the
PWM again. FreeInk's notes give the reason: a pad left to the sleep's own
isolation floats, and what the light then does depends on the board.

## Power

Nothing in the SDK or the vendored code gives the LEDs' current, and this
project has no datasheet for them. So what the light costs is not known.
What the firmware can say is the duty, which every change logs:

```
ui: light on=1 brightness=3 warmth=3 cool_duty=184 warm_duty=184 full=1023 permille=360 ok=1 why=change
```

`permille` is the total duty in thousandths of one string at full. If the
strings' current is roughly linear in duty, brightness 3 draws about 36% of
what one string draws at full, and brightness 5 all of it. A measurement of
the battery's drain with the light on at each step, against the same time
with it off, is what would settle it (`ui: battery` lines, minutes apart).

## The log

| Line | When | Fields |
|---|---|---|
| `ui: light set` | the App changes the light: a Frontlight choice in Preferences > Screen, the Light action, the power button's hold | `on`, `brightness` (1 to 5), `warmth` (the name), `why` (`preferences`, `bar`, `button`, `power_button`) |
| `ui: light on=` | the board's light is set: at boot, at a wake, after any change | `on`, `brightness`, `warmth` (1 to 5), `cool_duty`, `warm_duty`, `full`, `permille`, `ok` (the PWM attached), `why` (`boot`, `wake`, `change`) |
| `ui: light off why=sleep` | the light was on and the device sleeps | none |
| `ui: input power press=long held_ms=2000` | the power button's hold | as in [power.md](power.md) |

## Where the code is

| What | Where |
|---|---|
| Duties from the steps | `power::lightDuty()`, `lightPermille()` in `src/power/power.h`; `test_power.cpp` |
| The long press | `power::PowerButton`, `kLongPressMs` in `src/power/power.h`; `test_power.cpp` |
| The pins | `power::board::frontlightBits()`, `setFrontlight()`, `frontlightOff()` in `src/power/board.cpp`; the simulator's model in `sim/power_board.cpp` |
| Setting it on the board | `power::setLight()` in `src/power/frontlight.h`, which both PxOS's and WxOS's glue call |
| Setting it from Preferences, sleep and wake | `applyLight()` and the power button in `src/main.cpp` |
| WxOS's light: the device's menu's Light, the hold | `Shell::toggleLight()` and the Light layer in `src/wx/shell.cpp`, `applyLight()` in `src/wx/wx_main.cpp` ([wxos.md](wxos.md#light)) |
| The panel, the action, the icon | `App::toggleLight()`, the Screen panel's Frontlight rows in `src/ui/app_preferences.cpp`; `drawLightIcon()` in `src/ui/icons.cpp`; `test_ui.cpp` (`test_light`) |
| The settings | `Settings::lightOn`, `lightBrightness`, `lightWarmth`, format 7, in `src/ui/settings.h` |

## What only the device can tell

- That the light comes on, and that GPIO8 is the cool string and GPIO9 the
  warm one, as the profile says. If Warmest looks cool, they are the other
  way round.
- Whether the five steps look evenly spaced, and whether step 1 is dim
  enough for night reading or too dim to see.
- Whether 25 kHz flickers or whines.
- Whether the pins stay off through light and deep sleep (the light should
  be dark on the sleep screen), and come back at the wake.
- What the light costs in battery, as above.

## What to try on the device

1. Preferences > Screen > Light: On. `ui: light on=1 brightness=3 warmth=3
   cool_duty=184 warm_duty=184 ...`, and the panel lights.
2. Brightness 1 and 5, Warmth Coolest and Warmest: each at once, and each
   with its `ui: light on=` line.
3. Hold the power button 2 s: the light goes off at 2 s, with
   `ui: input power press=long held_ms=2000`, and the device does not
   sleep when it is let go. Hold again: on.
4. A short press: the device sleeps, the light off (`ui: light off
   why=sleep`). Press again: it comes back on (`why=wake`).
5. Give a bar slot the Light action in Preferences > Screen > Floating Bar and tap it.
