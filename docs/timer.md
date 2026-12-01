# Timer

Timer is a countdown: set minutes and seconds, or a preset, Start, Pause,
Resume, Reset. It keeps running through sleep and a restart, and when it
ends it wakes the device if it is asleep and shows "Timer done" over
whatever is on screen, blinking the screen and pulsing the frontlight,
since the X4 Pro has no audio, buzzer or vibration. The owner asked for
"blink the screen when it goes off kind of thing" (2026-11-30) and left the
rest to the build. There was no design round; the renders in its pull
request are the review.

The screens are written by the host tests as `ui-mono-timer*.png`,
`ui-mono-turned-timer*.png`, `ui-mono-sleep-timer*.png` and their Gray4
versions (`./scripts/host_test.sh dist/screens`), and by the simulator's
`ui-timer` cases.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The countdown | `src/ui/timer.h`, `timer.cpp` | `Timer`: the duration, Start, Pause, Resume, Reset, its end as a time on the organizer's clock, what the screen shows, the saved state; `parseTimerCommand()`. No drawing. |
| The screen and the alert | `src/ui/app_timer.cpp` | Setting, running and paused; the alert, the blinks and the light's pulse; `as-timer`; `App::startTimer()` for the serial command. |
| The wake | `src/power/power.h` | `timerWakeInMs()`, `planLightSleep()`: when to arm the wake. |
| The board | `src/power/board.h` | `deepSleep(timerWakeMs)` arms the deep sleep's timer wake beside the button's; `wokeByTimer()`. |
| The firmware | `src/main.cpp` | `timer <seconds>` at the serial console; arming the wake in `sleepNow()`; the light's pulse in `applyLight()`; auto-sleep held off while it blinks. |
| Tests | `test/host/test_ui_timer.h` (part of `test_ui.cpp`), `test_power.cpp` (`test_timer_wake`), `sim/scenarios/ui-timer*.txt` | |

## What it does

- **Setting it:** the duration in two fields, minutes and seconds, in
  Set Time's 120 px digits, the one the spinners set shown black as Set
  Time shows it; a tap on the other field selects it. The spinners step
  the minutes by 1 (0 to 99, wrapping) and the seconds by 5 (0 to 55,
  wrapping). Under them, "Minutes" and five presets, 1, 3, 5, 10 and 25;
  the one the duration equals is drawn as the main button (darker in
  Gray4; in Mono the main button has no fill, so they look alike). Start, at the
  lower left, starts it; a duration of 0:00 does not start. It opens at
  5:00 the first time, then at the duration last set.
- **Running:** what is left, large and centered, "Ends at 9:46 am" under
  it, and Pause and Reset. **Paused:** "Paused, of 25:00", Resume and
  Reset. Reset goes back to the duration, not started.
- **Upright, turned and above the keyboard** the same parts, the fields
  from y 96 upright and from y 72 where the area is shorter, centered in
  the area turned. The keyboard's keys do nothing on Timer.
- **Options:** About only.

### What is left, on e-paper

The display does not redraw every second for the whole countdown. With
more than a minute left, it moves on once a minute from the start (or the
resume): 2:30, then 1:30, then 1:00 and every second of the last minute,
0:59 to 0:01. So what it shows is never less than what is left, never more
by a minute, and the seconds it shows are the ones it was started with.
That is one fast refresh a minute, then one a second for the last minute:
60 fast refreshes, about 0.6 s each, which the panel's background refresh
keeps up with. It redraws only while Timer is on screen with nothing over
it.

### Where it is kept: `as-timer`

The timer's end is a time on the organizer's clock, which is the clock
chip's, so it does not depend on the chip staying awake. Its state is
written at every change (start, pause, resume, reset, a duration, going
off, OK), not only when Timer is left, since it runs wherever the person
is: an NVS write per change, a few per timer. 30 bytes, five 32-bit words
(`Timer::save()`):

| Word | What |
|---|---|
| 0 | idle 0, running 1, paused 2, done 3 |
| 1 | the duration in seconds (0: nothing saved, the default 5:00) |
| 2, 3 | its end, in ms since 2000 on the organizer's clock (running, done) |
| 4 | what was left, in ms (paused) |

It is read at boot, whatever screen opens. A timer still running goes off
at the first moment past its end; one that went off and was never
acknowledged (done) shows its alert again, without the blinks.

## When it goes off

- **Where:** over whatever is on screen, as Palm's alarms showed over any
  app; OK leaves the person where they were. The coordinator's default was
  to open Timer when it wakes the device; this build keeps one rule
  instead (design axiom 1): the alert over the screen there is, asleep or
  awake. After a wake that screen is the one it slept on.
- **The alert** is the house alert, as Categories' are: "Timer" in the
  title band, a clock's hands in the alert's circle where those put "?" or
  "!", "Timer done. 1:00 is up, at 9:44 am." beside it, and OK, standing
  where Set Time ends upright (above the keyboard when it is open) and
  centered turned. Under it, Timer's own screen shows 0:00 and when it
  went off. (The first build used the "Not implemented" box, a message in
  a dashed frame, which read as a placeholder; the coordinator's review
  changed it.)
  A menu or a popup open at that moment closes for it. A dialog open (Set
  Time, a task's Details) keeps it waiting until the dialog closes; the
  screen blinks all the same. Home is its OK too. Every other tap and key
  does nothing while it is up.
- **The blinks:** the whole screen inverted for 0.7 s, back for 0.7 s,
  inverted, back: a burst of two every 5 s, each step one fast refresh,
  for a minute or until OK. Then the alert stays up the right way round,
  with a full refresh to clear what the blinks left. OK also ends with a
  full refresh.
- **The frontlight pulses** with them: on at full brightness (the warmth
  Preferences holds) while the screen is inverted, even when the light is
  off, and back as Preferences has it after. The log's `ui: light ...
  why=timer` lines show each.
- **Auto-sleep** is held off while it blinks, so the minute of blinks is
  seen; after that the ordinary rules apply. A sleep with the alert up
  puts it away and the wake shows it again, without blinks; the sleep
  screen says "Timer went off at 9:44 am". A running timer's sleep screen
  says "Timer ends at 9:46 am".

## Through sleep

The device sleeps as it did, light sleep first, deep sleep after an hour
([power.md](power.md)). A running timer adds a wake at its end:

- **Light sleep** ends at the hour or at the timer's wake, whichever comes
  first (`power::planLightSleep`). Woken by the timer, the device wakes as
  from the button: the touch controller back, the clock read from the
  chip, the screen it slept on with a full refresh. Logged
  `ui: timer sleep_arm stage=light left_ms=... wake_in_ms=...`, then
  `ui: timer wake stage=light after_ms=...` and `ui: wake stage=light
  cause=timer ...`.
- **Deep sleep**, after the hour, arms the chip's timer wake
  (`esp_sleep_enable_timer_wakeup`) beside the power button's ext1 wake
  (`board::deepSleep(timerWakeMs)`). The wake is a boot: the timer comes
  back from `as-timer`, the screen from the sleep record, and the timer
  goes off in the first refresh. Logged `ui: timer sleep_arm stage=deep
  ...`, then `ui: timer wake stage=deep slept_ms=...` and `ui: wake
  stage=deep cause=timer ...`.
- **Armed a little early.** The chip's timer runs from its internal RC
  oscillator, which drifts (the framework's `CONFIG_RTC_CLK_SRC_INT_RC`);
  the clock chip is right. So the wake is armed 1/32 of the time left
  early, at most 30 s (`power::timerWakeInMs`): the device wakes, reads
  the clock chip, and the timer goes off on time, awake. A little awake
  beats a little late. How far the RC drifts on this unit is not measured;
  the wake line's `slept_from=chip` against the timer's own count shows it.
- **The battery's sleep** (at 3%) arms nothing: `ui: timer sleep_arm
  skipped reason=battery`. Waking to blink on a flat battery would only
  flatten it.

### The clock chip's own timer and alarm

The BM8563 has an alarm and a countdown timer of its own, with an
interrupt line, which could wake the device from the most power-saving
state. It is not used: FreeInk's X4 Pro profile names no GPIO for that
line (its `sensors` field holds only the chip's I2C address, 0x51, on the
touch controller's bus), the stock firmware's notes in the profile say
nothing of it, and the hardware journal has no observation of it. For
another board the SDK says where it goes: on the M5 PaperS3 "the RTC INT
line feeds the PMS150G power latch ... not an ESP32 GPIO". Until the line
is traced on this board, the ESP32's own timer wake is the one there is,
and it is simple, so the chip's interrupt would not make this simpler.

## The serial command

`timer <seconds>`, typed at the serial console, starts the timer for 1 to
5999 seconds (99:59) wherever the screen is, as a tap on Start would, so
its sleep wake can be tried without touching the device. It logs
`ui: command timer seconds=N`, then `ui: timer start seconds=N end=...
from=serial`; anything else after `timer` logs `ui: command timer refused
line="..."`. A timer running or gone off is replaced.

## Log lines

| Line | When |
|---|---|
| `ui: timer start seconds=60 end=2026-11-29T09:42:00 from=tap` | Start (or `from=serial`). |
| `ui: timer pause left_ms=...`, `ui: timer resume left_ms=... end=...`, `ui: timer reset duration=...` | The buttons. |
| `ui: timer preset minutes=5`, `ui: timer set duration=305` | Setting it. |
| `ui: timer state=running duration=60 end=... changed=1 why=start` | Each write of `as-timer`'s value. |
| `ui: timer load state=running duration=3700 end=...` | Boot. |
| `ui: timer sleep_arm stage=light left_ms=88585 wake_in_ms=85817` | Going to sleep with it running; `stage=deep` after the hour; `skipped reason=battery`. |
| `ui: timer wake stage=light after_ms=...`, `ui: timer wake stage=deep slept_ms=...` | Woken by it. |
| `ui: timer done late_ms=0 screen=launcher page=1/2 overlay=none` | It goes off: how late, and over what. |
| `ui: timer blink n=1 light=1` | Each blink. |
| `ui: timer blink stop why=timeout blinks=24` | The minute is up (or `why=sleep`). |
| `ui: timer dismissed why=ok after_ms=... blinks=...` | OK (or `why=home`). |

## Where it departs from the brief

- **The alert shows over the current screen after a wake too,** not in
  Timer: one rule for awake and asleep (above).
- **Seconds step by 5.** One at a time would take up to 59 taps; the
  presets cover the common durations.
- **The serial command replaces a running timer** rather than refusing.

## Limits

- None of this has run on the device. The host tests and the simulator
  run the same code; the simulator models the light and deep sleeps'
  timer wakes, and keeps NVS next to `--flash-dir` so a deep sleep's wake
  reads `as-timer`.
- The blinks are fast refreshes of an inverted screen: how they look, how
  much they ghost, and whether 0.7 s steps keep up on the panel are not
  known.
- How much the RC timer drifts, and so how early or late the wake is, is
  not measured.
- **Gray4, and builds with blocking refreshes:** the last minute's refresh
  each second leaves no gap between refreshes for a tap or a button (a
  Gray4 refresh blocks for about 2.2 s in the simulator), so input is lost
  while Timer is on screen in its last minute. The default build (Mono,
  refreshes in the background) queues taps and is not affected. Not
  handled, since Gray4 has not run on the device.
- One timer. No repeat, no sound.

## What to try on the device

All of these can be started over serial, with the device left alone.

- `timer 20`, the device awake on the launcher: after 20 s
  `ui: timer done late_ms=...`, the alert, the screen blinking, the light
  pulsing (`ui: light ... why=timer`), and after a minute
  `ui: timer blink stop why=timeout blinks=24`. OK: `ui: timer dismissed
  why=ok`.
- `timer 120`, then a press of the power button: `ui: sleep ...`,
  `ui: timer sleep_arm stage=light left_ms=... wake_in_ms=...`. About two
  minutes later, untouched, the screen comes back
  (`ui: wake stage=light cause=timer ...`) and the timer goes off
  (`late_ms` should be small). The USB link drops while it sleeps: the
  `ui: last_sleep` and `ui: last_wake` lines repeat after the wake.
- `timer 3900` (65 min), then the power button: after the hour,
  `ui: sleep stage=deep ...` and `ui: timer sleep_arm stage=deep ...`;
  about five minutes later a boot with `ui: timer wake stage=deep ...`,
  `ui: wake stage=deep cause=timer ...` and the alert. Compare `late_ms`
  and `slept_ms` with the chip's time to see the RC timer's drift.
- Launcher > Timer: presets, the spinners, Start, Pause, Resume, Reset;
  the countdown's minute steps and the last minute's seconds.
