# Clock

Clock shows the organizer's time large, with the weekday and the date
under it, and moves on as the minute changes. There was no design round:
the owner asked for a basic one and left the calls to the build
(2026-11-30). The renders in its pull request are the review.

The screens are written by the host tests as `ui-mono-clock*.png`,
`ui-mono-turned-clock.png` and their Gray4 versions
(`./scripts/host_test.sh dist/screens`), and by the simulator's
`ui-clock` case.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The face and the minute | `src/ui/app_clock.cpp` | `App::drawClock()`, `App::tick()`, and Set Time and Set Date opened from Clock's menu. |
| The long date | `src/ui/clock.h` | `formatLongDate()`: "Sunday, 29 November 2026", with `weekdayName()` and `monthName()`. |
| The loop's call | `src/main.cpp` | `app->tick(now)` on every pass, drawn like any other change. |
| Tests | `test/host/test_ui_clock.h` (part of `test_ui.cpp`), `sim/scenarios/ui-clock.txt` | |

## What it does

- **The face** was the sleep screen's until the sleep screen put the date
  first (2026-12-01; [power.md](power.md)), under Clock's title tab: the time in
  Set Time's 120 px digits with am or pm on its baseline, and the date
  152 px below the time's top in Standard (Inter Medium 28 until
  2026-12-01), "Sunday, 29 November
  2026". The block is centered across the area and between the title row
  and the area's bottom, or the keyboard's rule when the keyboard is open.
  Turned it is centered in the area beside the bar.
- **The time is the organizer's clock**, the clock chip's
  ([power.md](power.md#the-clock)): read at boot, at every wake and once a
  minute, counted on from there with the chip's `millis()`.
- **12 or 24 hours.** Preferences > Date and Time has the choice, a toggle
  beside Set Time's field, **12-hr** (the default) or **24-hr**
  ([below](#12-or-24-hours)). On the 24-hour clock the face shows the
  time alone ("13:30"), with no am or pm. The date's form has no setting.
- **While the clock is not set** (the chip lost its time and the question
  was put off), the face says "Clock not set" and "Options > Set
  Time… sets it.", and the minute does not move it.
- **Options:** Set Time…, Set Date…, About. Set Time and Set Date are
  Preferences > Date and Time's own dialogs, opened over the face; OK sets the
  clock and the chip, as there. While the clock is not set, either asks
  for the time and then the date, as the first start does.
- **Taps on the face** do nothing. The keyboard opens over it as on any
  screen, and its keys do nothing here.

## 12 or 24 hours

Preferences > Date and Time > Set Time has the clock beside its field: a
toggle of **12-hr** and **24-hr**, 12-hr by default (owner, 2026-12-11:
"we also need a 12/24 option in prefs somewhere. I'm a 12p man"). Palm
OS kept it in Preferences > Formats; PxOS has no Formats panel, and
General already holds the time.

- **Where it sits.** General's rows fill the upright screen at Classic's
  line, so a row of its own would have made the panel two pages. Beside
  Set Time it takes no room and sits by the time it changes; the field
  keeps room for the widest time, "12:59 pm", in every font. The toggle's
  words are "12-hr" and "24-hr" because "12-hour" and "24-hour" left the
  field too narrow for that in Block. It is a toggle like Dev Mode's
  ([layout.md](layout.md#toggles)), logged `ui: toggle name=clock on=1`
  and `ui: time_format 24-hour why=preferences`.
- **What follows it:** every time of day on screen. The launcher's bar
  (its tab until 2026-12-25, and the device bar's time, until the bar went on 2026-12-25), Set Time's field and dialog, Clock's face, the sleep
  screen ("Asleep since", "Timer ends at"), Timer's "Ends at", Sync's last
  sync and its backup's time, Files' dates, a card app's `clock().time`,
  and all of Datebook ([datebook.md](datebook.md#12-or-24-hours)).
  Durations, the Timer's "4:30", are not times of day and do not change.
- **The forms.** The 12-hour clock writes "1:30 pm" and "9:00 am" as Palm
  did, lowercase, and "9:41" alone where am or pm would not fit or is
  beside it (the title tab, Clock's face, Sync's last
  sync and log, a card app's `clock().time`). The
  24-hour clock writes "13:30" and "9:00", the hour with no leading zero,
  as Datebook did before the choice.
- **Set Time** on the 24-hour clock shows the hour 0 to 23 and no am or
  pm; Up and Down wrap through the day. On the 12-hour clock it is as it
  was: the hour 1 to 12, keeping its half, and am and pm under it.
- **Nothing stored changes.** The clock is the settings record's last
  byte (format 13, 51 bytes; an older record loads with the 12-hour
  clock) and a snapshot's `time-format: 12-hour` or `24-hour`, which a
  restore takes; a snapshot from before it leaves the clock as it was.
  Records keep minutes from midnight; the log keeps its forms (`ui:
  set_time 8:42 pm`, `ui: clock minute 9:42`, Datebook's `13:30`); files'
  times and sync's data are ISO.
- **Tests:** `test_clock_format` (`test/host/test_ui_clock_format.h`)
  and the formats in `test_clock`; the 24-hour renders end
  `-24-hour.png`.

## Redrawing as the minute changes

The firmware's loop calls `App::tick()` on every pass. On Clock's face,
with nothing drawn over it, when the clock's minute is no longer the one
the face shows:

- **one fast refresh,** logged `ui: clock minute 9:42 refresh=fast`. The
  screen is drawn whole, but only the time's digits differ from the last
  draw, and a fast refresh moves only the pixels that change: the title
  row and the date stay still (the
  host tests check the title row and the date's rows are the same in two
  draws a minute apart). A windowed refresh of the time's band alone was
  not used: it is off by default on this panel
  ([memos.md](memos.md#refresh-and-taps)) and would save drawing time
  only;
- **a full refresh on the hour** (`refresh=full` at 10:00), which clears
  what an hour of fast refreshes left on the panel, and starts the count of
  closes again as every full refresh does. The date changes at midnight,
  which is on the hour too.

With a menu or dialog open the face is not redrawn; its close redraws it.
On another screen nothing is redrawn: the launcher's bar shows the new
minute at its next refresh, and no other screen shows the time.

## Sleep

Auto-sleep is as it was: after the Auto-sleep time without a touch the
device sleeps, Clock or not, and the sleep screen shows the time it went
to sleep. On the charger it does not sleep (charging counts as activity,
[power.md](power.md)), so a Clock left on the charger is a desk clock that
moves on each minute. Auto-sleep set to Never does the same on the
battery, at the cost of the device staying awake.

Whether the clock could stay right while asleep was looked at and not
built:

- **A sleep screen that is a clock**, woken once a minute by the chip's
  timer to redraw its time. Each wake costs a fast refresh (about 0.6 s of
  the panel's waveform, the chip awake through it) and the wake itself: on
  the order of 40 mA for about a second, every minute, about 16 mAh a
  day, believed, not measured. Light sleep's own draw is not measured
  either. After an hour the device moves to deep sleep, where each minute's
  wake would be a boot (about 1.5 s with the panel and flash set up again),
  several times that. It is not clearly cheap, so it is left as a note.
- **The clock chip's own alarm or timer** to wake the device was looked
  for: FreeInk's X4 Pro profile names no GPIO for the BM8563's interrupt
  line (`sensors` holds only its I2C address), and nothing in the
  hardware journal says where it goes. So it is not an option until that
  is found on the board. See [timer.md](timer.md) for the same question
  for Timer.

## The sleep record and reopening

Clock is screen 9 in the sleep record; a deep sleep's wake opens it again.
It keeps no state of its own (no `as-clock`).

## Where it departs from the brief

- **No date setting is followed,** because Preferences has none. The
  12-hour or 24-hour clock is ([above](#12-or-24-hours)).
- **The face was the sleep screen's**, not a design of its own, so the time
  looked the same awake and asleep. Since 2026-12-01 the sleep screen
  shows the date large and the time small, white on black, and Clock keeps
  its face.

## Limits

- None of this has run on the device. The host tests and the simulator
  run the same code.
- Ghosting from 59 fast refreshes in an hour of big digits is not known;
  the full refresh on the hour is a guess at how often to clear it.
- No seconds, no alarms, no time zones.

## What to try on the device

- Launcher > Clock, on the charger, for a few minutes:
  `ui: clock minute 9:42 refresh=fast` each minute, and whether anything
  but the digits moves on the glass.
- Across the hour: `refresh=full`, and whether a full refresh once an hour
  is too much flashing or too little against ghosting.
- Options > Set Time…: the dialog, OK, and the face at the new time
  (`ui: set_time ...`, `ui: clock chip_write ok=1`).
- Turned, and with the keyboard open.
