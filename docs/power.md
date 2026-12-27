# The power button, sleep and wake, the clock and the battery

The device sleeps like a handheld organizer: press the power button and it
sleeps, press it again and it is back where it was, and it falls asleep by
itself when left alone. Its clock is the clock chip's, and the launcher
shows the battery's level. Nothing here has run on the device yet.
Everything below was checked in the host tests and the simulator, or read
in the SDK and the framework, and the text says which.

## What it does

- **A press of the power button sleeps.** The sleep starts when the button
  comes up, never while it is down: the wake is the button's level, so a
  sleep armed while it is held would wake at once. A memo being typed is
  saved first, as Done saves it, and stays open with the keyboard closed.
  An empty new memo is thrown away, back to the list, as Done does. Any
  menu, popup or dialog closes.
- **Holding it 2 s turns the frontlight on or off** instead, as Palm
  handhelds' backlight did ([light.md](light.md)). It happens the moment
  the hold reaches 2 s (`power::kLongPressMs`), and the release that
  follows does nothing: no sleep. The log says `press=long held_ms=2000`.
  Until this, a long press (then 3 s) slept as a short one does. The X4
  Pro has no power-off the firmware can reach (see below), so there is no
  "Off" screen.
- **The frontlight is off while the device sleeps**, its pins held low
  through both stages, and comes back on at the wake if it was on.
- **The sleep screen**, by default, is white on black, the whole screen,
  and drawn with a full refresh; Preferences > Screen > Sleep screen can
  make it a picture instead ([below](#the-sleep-screen)). Its fonts are fixed, whatever the default font is
  (the owner, 2026-12-03: "the Date as one line, in classic regardless of
  system setting ... then the rest of the sleep screen should be in
  compact regardless of settings as well"). The date comes first, since it
  is what a glance at a sleeping device wants, on one line in Classic:
  "Sunday 29 November 2026". It is Classic Bold if the widest date there
  can be ("Wednesday 28 September 2028") fits with 12 px to spare each
  side, else Classic Standard; Bold does not fit, so it is Standard. The
  choice is made by the widest date, not today's, so the style never
  changes from day to day. Until that day the weekday, a big day of the
  month in Digits Large, and the month and year were stacked. Under the
  date, small in Compact Standard: "Asleep since 9:41 am", the
  battery level when the gauge answers, a running timer's end or a timer
  gone off, a rule and "Press the power button to wake." The sleep at 3%
  says "The battery is low (3%). Memos are saved." and "Plug in the
  charger, then press the power button." instead. No title tab and no
  bar, since nothing on it answers a tap. While the clock is not set
  it shows "Asleep" in the date's font and no date or time. The column is
  centered down the screen, turned too. The host tests check that every
  variant draws the same with each font of the collection as the default.
  Until 2026-12-01 it was black on white with the time large and the date
  in a line under it; the owner: "lock screen: we should make the date
  big, time small. and we should do the whole thing in WOB."
- **Its refresh.** Falling asleep draws the screen and refreshes it full
  and blocking (`refreshPanel(true)` in `src/main.cpp`), and a wake from
  light sleep redraws the app's screen with a full refresh
  (`App::wake()`); a wake from deep sleep is a boot, whose first screen is
  a full refresh too. So the change to a mostly black screen and back is
  always a full refresh, which clears the panel's ghosting; neither had to
  change for white on black.
- **Two stages.** First light sleep: the chip pauses with everything in
  memory, the panel keeps its image with its analog circuits off, and the
  touch controller's and the card's rails are off. After an hour asleep
  (`power::kLightSleepMs`) the device moves to deep sleep, which keeps only
  the chip's RTC memory. Only the power button wakes it from either stage,
  and a running timer at its end ([timer.md](timer.md#through-sleep)).
  Touch and the side buttons do not, so it cannot wake in a bag.
- **Wake returns to where it was.** From light sleep the state is still in
  memory: the screen is drawn again with a full refresh. From deep sleep
  the firmware boots, reads where it was from RTC memory, and goes straight
  back: the launcher's page (on the category it showed, which the
  launcher keeps itself, as `as-launcher`), the memo list's page, a memo
  on the page it was read on with the keyboard closed, Preferences' first
  screen or one of its panels. A record from before 2026-12-01 on a placeholder
  app (screen 4) comes back to the launcher. The sleep record decides that screen; each
  app's own record of where it was left, written as it goes to sleep,
  decides where an app opens later
  ([launcher.md](launcher.md#where-each-app-was-left)). A memo deleted since opens the list. The boot skips the
  card check, but for one that goes [back to a card
  app](#back-to-a-card-app).
- **Auto-sleep.** Preferences > Power has an "Auto-sleep" row: 1, 2, 5
  and 10 minutes, and Never. The default is 2 minutes. Any touch or button
  starts the wait again. It does not fire while the charger's STAT line
  says charging (charging counts as activity, so unplugging starts the
  whole wait), nor while a refresh is under way or anything is left to
  draw. A storage write never spans two polls of the loop (the App's saves
  finish inside the call that makes them), so there is none under way when
  auto-sleep is checked.
- **The card.** Before sleep the card copy stops after the file in hand,
  and the card is unmounted and its slot powered off. The boot check is
  not run on a wake, so a wake never waits up to 2 s for a card (one back to
  a [card app](#back-to-a-card-app) waits up to 1 s): once the
  screen is up, the card copy checks the card in the background and writes
  the copies waiting ([storage.md](storage.md)). Until that check is done
  Preferences > Storage says "Not checked".

- **The clock** is the clock chip's (below, "The clock").
- **The battery** is read at boot, at every wake and once a minute: the
  launcher's bar, Preferences > Power's Battery row, an alert at 10%
  and a sleep at 3% (below, "The battery").

The row was "Auto-off after:" and offered 1, 2, 3 and 5 minutes and Never.
A setting saved as 3 minutes loads as 5 (`ui::decodeSettings`); the stored
format is the same.

## The sleep screen

Preferences > Screen has Sleep screen, on its own line under Appearance,
a picker of three:

- **Text**, the default: the date and the rest, white on black, as above.
- **Pictures**: one of WxOS's six sleep pictures
  ([wxos.md](wxos.md#sleep-pictures)), the whole panel in black and white,
  a different one at each sleep and never the one the last sleep showed, as
  WxOS's Shuffle. The order is seeded from the clock at the first sleep
  after a boot, so a deep sleep's wake does not start the same way each
  time. PxOS offers no single picture to keep: WxOS's menu has that, and
  Pictures is its default.
- **Book cover**: the cover of the book last open in Books, the whole
  panel, cut evenly at its sides or its top and foot to the panel's shape,
  in 4-level gray ([below](#the-gray-pass)), with no text over it. "Last open" is the book open in
  Books, or, when none is (after a restart), the one its state names
  first: the book it was left in, wherever the device is put to sleep from,
  launcher, Memos or Books. With no book opened yet, a book with no
  cover picture, or one whose picture could not be made, the screen is a
  picture, as Pictures.

Each is drawn upright on the whole panel, whatever the orientation, since
the pictures are made for the panel held upright; with no black border
over it; and the same in Dark, as the text is, since the sleep screen is
never turned over. The sleep at a low battery is Text whatever the choice:
it has to say to plug in the charger.

The three works of art are stored deflated and inflated into 48,000 bytes
of PSRAM as the sleep screen is drawn, then let go. Nothing may stop a
sleep, so if that fails (no memory, or damaged data) the screen is Text
instead, and the log says so once: `ui: sleep_screen shows=text
choice=pictures why=picture_failed picture=great-wave result=no_memory`
(or `choice=book_cover`, when Book cover had fallen back to a picture).

**The cover is made before the sleep.** The sleep screen is drawn just
before the card powers down, and the card copy may hold the card's lock
for a file, so nothing is read from the card at a sleep. With Book cover
chosen, the App's tick hands the cover of the book last open to the
covers' worker as soon as it can (just after the book opens, or Book cover
is chosen, or the card is ready after a boot, and after the library's
covers of the page shown), which makes it off the UI's loop
([reader.md](reader.md#made-off-the-uis-loop)): from the cache when it was made before,
`pxos/cache/covers/<book>-480x800.bmp` and, in 2 bits,
`<book>-480x800-gray.bmp`, else from the book, both from one read of its
picture, and keeps them there ([reader.md](reader.md#covers)). They are
held in bulk memory, 48,000 and 96,000 bytes in PSRAM, until another book
is opened or another choice made, and the sleep draws from there. A cache
holding the 1-bit file alone (kept before the gray pass) makes both again. A sleep before it is made (a few seconds
after a boot, or with the card out) shows a picture; a sleep while it is
being made stops it, and it is made after the wake. A book is tried once, and again
only after another book has been open.

### The gray pass

The firmware is Mono: every screen is 1 bit, and the gray of a cover is
dithered. The Book cover sleep screen is one exception, a one-off 4-level
gray refresh at sleep, the first gray this firmware put on the panel; the
other is a picture of a book's shown on the whole screen
([reader.md](reader.md#pictures-in-the-text)), the first awake. Both run the
same sequence CrossPoint's gray sleep cover runs through this FreeInk
commit (`grayReady()` and `grayRun()` in `src/main.cpp`):

1. The 1-bit cover is drawn and refreshed, full and blocking, as any sleep
   screen is. If the gray pass does not run, or is refused, it stays.
2. The 2-bit cover (`App::sleepGrayCover()`) is made into FreeInk's
   absolute planes, every pixel's level in two bits (black 00, dark 10,
   light 01, white 11, low bit first), with `ui::presentGray()`.
3. `displayGrayscaleBase(mode)`, the two planes, `displayGrayBuffer(true)`:
   one gray waveform, the panel's analog circuits off after it.
4. `cleanupGrayscaleBuffers()` hands the driver the 1-bit frame back as its
   baseline. Nothing is refreshed: the wake from light sleep redraws its
   screen with a full refresh (`App::wake()`), and a deep sleep's wake is a
   boot, whose first screen is a full refresh too, so the gray is always
   cleared by a full refresh.

For a picture's view the steps are the same, awake: the view's first
refresh is full and blocking (step 1), then the gray (steps 2 to 4, the
panel's analog circuits turned off after it, as at sleep), and `tones` is
drawn again in 1 bit, as the frame buffer holds it. While the view is open
the App draws nothing over it; any tap or key closes it with a full
refresh, which clears the gray from the 1-bit baseline step 4 left. A
contact begun during the pass is not taken. Its log line is `ui:
picture_gray`, with the same fields.

**Direct or Absolute.** Direct activates once with the full-quality image
waveform; Absolute is the same planes with the controller's own image
pass. The mode is chosen at each gray sleep from what the panel's driver
says it offers (`grayscaleCapabilities()`), Direct where it can, as
CrossPoint does. X4 Pro batches carry one of three controllers, found at
boot (`applyXteinkDisplayController()`, `controller=` in the `ui: boot`
line); in this FreeInk commit the UC8179 and UC8279 drivers offer Direct,
the SSD1677 Absolute alone. Which the owner's unit has is not recorded
([x4-pro-bringup.md](x4-pro-bringup.md)); the `ui: sleep_gray` line says
which mode ran. To force Absolute, change `direct` in `grayReady()` to
`false`.

**When there is no gray.** The Gray4 build draws the 2-bit cover in its own
4-level refresh and has no gray pass. In the Mono build the pass is
skipped, the 1-bit cover left as it is, when: the 2-bit picture could not
be had (no memory when it was made); the panel offers neither mode
(`why=panel`); the three 48,000-byte plane buffers, taken from PSRAM at the
first gray sleep and kept, cannot be had (`why=memory`); or FreeInk
refuses the pass (`why=refused`). No battery level turns it off: the
low battery's sleep is Text already, and above that one gray waveform
more at each sleep is not worth a sleep screen that changes with the
battery. The pictures stay 1 bit: they are 1-bit art.

**Time.** The sleep waits for the gray waveform, after the 1-bit one. The
log line gives each part: `ui: sleep_gray mode=direct base=combined
planes_ms=40 gray_ms=1500 cleanup_ms=10`, after the sleep's `ui: shown
screen=sleep` (whose `call_ms` is the 1-bit refresh), or `ui: sleep_gray
skipped why=panel`. The simulator models the call order (the absolute mode
with its own base refresh, the gray waveform as long as a full refresh),
not the panel: gray levels, timing and ghosting are the device's to show.

**WxOS** has no gray pass: its sleep pictures are 1-bit art and it shows
no covers, so there is nothing to gray.

The log: `ui: sleep_screen choice=pictures why=preferences` when chosen;
`ui: sleep_cover book=0a1b2c3d is=made source=meta format=jpeg result=ok
size=600x900 shrink=1 bytes=123456 gray=1 ms=640` when the cover is made
(`gray=0`: no 2-bit picture) (`is=`
also `cached`, `none`, `bad`, `failed`, `not_saved`, or `missing` for a
book no longer on the card); and at each sleep, before its `ui: shown
screen=sleep`, `ui: sleep_screen shows=cover choice=book_cover why=chosen
book=0a1b2c3d` (`shows=picture ... picture=great-wave`, or `shows=text`;
`why=no_book`, `no_cover` or `low_battery` when the choice could not be
shown).

The code is `src/ui/app_sleep_screen.cpp`; the pictures are
`src/picture/sleep_pictures.h`, shared with WxOS. Tested in `test_ui.cpp`
(`test_ui_sleep_screen.h`) and by the simulator's `ui-sleep-book-cover`.

## Where the code is

| What | Where |
|---|---|
| The power button, the auto-sleep timer, the clock chip's registers (read and written), the time asleep, the gauge's registers and what a reading is worth, the low-battery rules, the sleep record, the last sleep and wake lines | `src/power/power.h`, `power.cpp`. Pure C++, tested in `test/host/test_power.cpp`. |
| The board's calls: the button's level, the charger, the gauge, the clock chip, RTC memory, the log sent out before sleep, the rails, light and deep sleep | `src/power/board.h`. On the device `src/power/board.cpp`; in the simulator `sim/power_board.cpp`. |
| Sleep and wake, and the clock's and the battery's reads | `src/main.cpp`: `sleepNow()`, `wakeFromLight()`, `deepSleepNow()`, `readBattery()`, `takeBattery()`, and the deep-sleep wake in `setup()`. |
| The sleep screen, what is saved, and the screen to return to | `src/ui/app.h`: `App::sleep()`, `wake()`, `resumeState()`, `restore()`. `src/ui/resume.h`. Tested in `test_ui.cpp` (`test_sleep`). |
| The clock from the chip, the first-start question, the battery's icon, row and alert | `src/ui/clock_chip.h`; `App::useClockChip()`, `syncClock()`, `setBattery()`, `lowBattery()`; `drawBatteryTank()` in `src/ui/icons.cpp`. Tested in `test_ui.cpp` (`test_clock_from_chip`, `test_clock_not_set`, `test_battery_icon`, `test_low_battery`). |
| The loop's watchdog, and the core dump's summary | `power::board::watchLoop()`, `pauseLoopWatch()`, `readCrash()` in `src/power/board.h`; the summary's line in `src/power/crash_report.h`, tested in `test_power.cpp` (`test_crash_report`); `kLoopWatchMs`, `LoopWatchPause` and `printCrash()` in `src/main.cpp`. |
| The splash screen | `src/ui/splash.h`, tested in `test/host/test_ui_splash.h` and, as WxOS draws it, `test_wx.cpp` (`test_splash`); `startSplash()` and `finishSplash()` in `src/main.cpp`, and WxOS's own of the same name in `src/wx/wx_main.cpp`. |
| The card powered down | `storage::Card::powerDown()`, tested in `test_storage.cpp`. |

WxOS, the second shell, sleeps with the same `power.h` and `board.h`, from
its own glue (`src/wx/wx_main.cpp`); what it takes and leaves is in
[wxos.md](wxos.md#sleep).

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
| Battery gauge | 2027-2032 | CW2017 at I2C 0x63 on the touch bus (SDA 39, SCL 38). "BatteryMonitor uploads the 80-byte BATINFO battery profile (recovered from app1's XTEink Cw2017PowerHal via Ghidra) if the gauge hasn't got one, then reads SoC from reg 0x04." The firmware here only reads the gauge and uploads nothing (below, "The battery"). |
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
and the firmware does not know what else it feeds. So there is no
power-off, the long press is the light's, and GPIO1 stays high through
both stages of sleep.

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
   the clock to the millisecond, the cause, the chip's time, the timer,
   the battery and whether the low-battery alert has been shown, with a
   CRC (`power::encodeSleepRecord`, 48 bytes, version 2). Every
   Preferences panel comes back, and so does Preferences' first screen:
   the panel's byte keeps the panel last open and sets its top bit (0x80)
   for the first screen. A record written before the index (the first
   screen's forerunner) never sets it and restores the panel, as it did,
   so the record's size and version did not change. Since 2026-12-27 the
   byte holds the panel's number plus 9 (9 to 19); 0 to 8 are the nine
   panels before then and wake on the panel that now holds their settings
   ([launcher.md](launcher.md#preferences-first-screen)). When the
   placeholder apps went (2026-12-01), screen 4 and the byte after the
   panel's, which held the placeholder's app number, were retired, again
   with no change of size or version: the byte is written 0 and read and
   ignored, a record holding 0 to 22 in it still loads, and screen 4
   restores the launcher.
4. Logs `ui: sleep`, and keeps its fields in RTC memory, to print again
   after the wake as `ui: last_sleep` (see "Reading a sleep from the
   host" below).
5. Draws the sleep screen and refreshes it full and blocking, with
   FreeInk's `turnOffScreen` so the panel's analog circuits are off after.
6. `Card::powerDown()`: unmounts the card and powers its slot off.
7. `railsOff()`: stops driving the touch controller's reset and INT lines,
   turns GPIO2 and GPIO5 to their off level (HIGH) and holds them.
   `flushLog()` then sends the log so far to the host, waiting up to
   100 ms for the host to read the last packet (below). It is the one
   place the log waits; elsewhere a write the port cannot take is dropped
   ([serial-log.md](serial-log.md)).
8. Light sleep for up to an hour: a low level on GPIO3, or the timer. On
   the timer it logs `ui: sleep stage=deep` and goes on to 9. The
   battery's sleep (`cause=battery`) skips this and goes on to 9 at once.
   With a Timer running whose wake comes before the hour, light sleep
   ends at that wake instead (`power::planLightSleep`, logged `ui: timer
   sleep_arm stage=light ...`), and the device wakes as from the button,
   `cause=timer` ([timer.md](timer.md#through-sleep)).
9. Deep sleep: unmounts the data partition, closes NVS, puts the panel's
   controller in its own deep sleep (`display.deepSleep()`), holds GPIO1
   high, sets GPIO3's pull-up in the RTC domain, arms ext1 on GPIO3 low,
   and sleeps. With a Timer running it also arms the chip's timer wake
   (`esp_sleep_enable_timer_wakeup`) for a little before its end
   (`power::timerWakeInMs`, logged `ui: timer sleep_arm stage=deep ...`),
   except in the battery's sleep. The wake is then a boot whose wake
   line says `cause=timer`.

## Wake

**From light sleep** (`wakeFromLight()`): `InputManager::begin()` powers
the touch controller again and runs its reset (the SDK's sequence, about
170 ms by its delays), the clock chip and the gauge are read, the clock
is taken from the chip, and the screen is drawn with a full refresh, a
low-battery alert in it if one is due. The press that woke it is ignored
until the button is up.

**From deep sleep**: a boot whose reset reason is `deepsleep`. `setup()`
reads the record from RTC memory and checks its CRC. After the battery's
sleep it reads the battery first, and goes back to sleep if it is still
low (above). Then it mounts the data partition (memos), skips the card
check, builds the App, reads the clock chip, restores the screen, and
draws it. The record is cleared once read, so the next boot is
an ordinary one. A record that does not decode boots to the launcher, as a
power-on does, but with no [splash screen](#the-splash-screen).

### Back to a card app

What a [card app](card-apps.md) is made of is on the card, which takes
about 0.6 s to be ready (588 ms on the one measured). So a wake from deep sleep that goes back to one
looks at the card first, and draws once, when it can be read. Until then
the sleep screen is still up. No other wake waits for it.

1. The sleep record's `memoId` says which app it is, as a number made of its
   folder's name (`ui::resumesCardApp()`). The rest of where it was, a list's
   page and category or a record's place, is in NVS (`as-card`).
2. The check starts as soon as the battery has been looked at, on the card
   copy's own task, beside the rest of `setup()`. It is the one that the card copy
   would have made a moment later: the card is not checked twice.
3. Before the screen is restored, `setup()` waits for what is left of it, at
   most 1 s from its start (`kCardWakeMs`). The log says how it went:
   `ui: card wake in=1 checked=1 waited_ms=... since_ms=...`, `waited_ms`
   being what the wake took longer for it.
4. With no card, with one that has not answered by then, or with the app
   gone or broken, the wake is to the launcher. It says nothing, and does
   not go to the app when the card turns up later.

A build from before 2026-12-10 writes `memoId` 0 for a card app and wakes
from one to the launcher. It reads this one's record as its own, and this
one takes its record for the launcher's.

**The time to the screen** is in the wake line, `ms_to_screen`: from the
moment light sleep returned, or from the app's start after a deep sleep, to
the end of the refresh that shows the screen. After a deep sleep it does
not count the ROM's and the bootloader's time before the app starts.

## The clock

The clock chip, a BM8563 at I2C 0x51 (PCF8563 registers), is the one
source of the time. It runs from the battery through sleep, deep sleep
and restarts, on a crystal.

- **Read** at boot, at every wake from light or deep sleep, and once a
  minute while awake (`kClockSyncMs`). Between reads the organizer counts
  on from the last one with the chip's `millis()`. A re-read moves the
  clock to the chip when they differ by a second or more, and logs it when
  by more than one. The chip counts whole seconds, so the clock shown can
  be up to a second behind it.
- **Written** by Set Time and Set Date, and by nothing else: the seven
  time registers from 0x02, with VL clear, and STOP cleared first if it
  was set (`power::encodeClockChip`, `board::setClockChip`). Set Time sets
  the seconds to 0; Set Date keeps the time of day. The time is also kept
  in the settings, as before.
- **When the chip does not answer**, the clock is the time last set
  (`Settings::clockSeconds`) and runs from there, as the organizer did
  before it read the chip. Across a sleep it then moves on by the time
  asleep, from the RTC timer.
- **When the chip answers without a good time** (VL set: its supply
  dropped; STOP set; or registers that are not a date), the clock is not
  set. The time shows as "--:--" and Preferences > Date and Time says "Not set".
  The boot asks for it the way Palm did on its first start: Set Time,
  then Set Date, and only once both are confirmed is the chip written.
  Cancel leaves the clock not set; a tap on either field in Preferences,
  or the next wake, asks again. The question waits for an alert already
  open (the storage alert at boot) to close.

Records' times come from the chip as before (the store reads it itself).

The device's own reading, before this: one log line from the owner's unit,
`clock_chip=2026-11-29T23:46:16 clock=2026-11-29T23:17:57`, had the screen
28 minutes behind the chip, because the organizer kept its own clock from
the last Set Time and the chip had been set by the storage probe. Now the
two agree; the log keeps both fields so that stays checked.

## The battery

The gauge is a CW2017 at I2C 0x63. The charger's STAT line, GPIO21, high
while charging, says whether it charges; the gauge cannot tell.

**What the gauge's percentage is worth.** The CW2017's state of charge
(register 0x04) follows the cell only once a battery profile, 80 bytes
called BATINFO at 0x10 to 0x5F, is loaded into it; FreeInk's notes say it
reads 0 without one. The profile lives in the gauge's own memory, which
stays powered from the cell, so a profile the stock firmware loaded is
believed to still be there unless the battery was disconnected. FreeInk's
`BatteryMonitor` (upstream, not vendored here) uploads one when it is
missing. Its table is "the exact BATINFO profile the OEM uploads (app1
table @ DROM 0x3c5d8d00)", recovered from the stock firmware with Ghidra.
That is data taken from the stock firmware image, whatever FreeInk's own
licence, so this project does not use it, and has no other profile for
this cell. FreeInk's register map, the VCELL scale and the profile check
are facts restated in `power.h`; no FreeInk code is copied.

So the firmware never writes the gauge. Each reading
(`power::judgeBattery`):

- takes the gauge's SOC when the gauge says it holds a profile and is
  running: CONFIG (0x0B) bit 7 set, MODE (0x08) 0x00, VERSION (0x00) 0x0D
  or 0x0F, SOC 100 or less (`source=gauge`);
- otherwise maps the cell's voltage (VCELL, 0x02 and 0x03, 312.5 uV a
  count) to a level on a simple resting Li-ion curve, 3.30 V empty to
  4.18 V full, interpolated between points every 10% (`source=voltage`).
  That is good to about 10 points at rest. Under load the voltage sags
  and the level reads low; while charging it reads high;
- otherwise, with no answer or no cell, the level is not known (-1).

Every reading logs both the gauge's SOC and the curve's level
(`volt_percent`), and the boot logs what the gauge holds (`ui: gauge`), so
the device says which applies and how far apart they are.

**When it is read.** At boot, at every wake, and once a minute while
awake (`power::kBatteryReadMs`), on the main loop, which owns the I2C bus.
A change of the STAT line shows the charging mark at once, with the last
level read.

**What it shows.**

- The battery on the launcher's bar, an upright tank, fills from the
  bottom in quarters, to the nearest one: empty at 12% or less, then one,
  two, three quarters, full from 88%. A small lightning bolt after it while
  charging. A question mark in the empty tank when the level is not known,
  never a level ([launcher.md](launcher.md#the-launchers-bar)).
- Preferences > Power has a read-only Battery row: "87%", "87%,
  charging", "Charging" or "Unknown".
- The launcher or that row asks for a refresh only when what it shows
  changes, and only with nothing drawn over the screen.

**Low battery** (`power::BatteryWatch`):

- At 10% or less, not charging: one alert, "Battery low. Plug in soon."
  Once per discharge: charging, or a reading of 15% or more, starts a new
  one. The flag is kept in the sleep record, so a deep sleep does not
  bring the alert back. It waits for any menu, popup or dialog to close.
- At 3% or less, not charging, confirmed by a second reading 5 s later
  (`kBatteryConfirmMs`): the device saves and sleeps, straight into deep
  sleep, with a sleep screen that says "The battery is low (3%). Memos are
  saved." and "Plug in the charger, then press the power button." The
  memo being typed is saved, and the store flushed, as in any sleep.
- A press of the power button then boots, reads the battery and, still at
  3% or less and not charging, goes back to deep sleep at once, without
  drawing or mounting anything (`ui: wake refused`). Charging, it wakes as
  usual.

## The clock across a sleep

Across a sleep the clock is read from the chip again at the wake. When the
chip does not read well, it moves on by the time asleep instead, taken
from the clock chip's readings before and after when both read well, and
otherwise from the chip's RTC timer, which drifts with its internal
oscillator. The clock keeps its milliseconds across such a sleep.

## The log

One line per event, in the `ui:` style. Times are ms.

| Line | When | Fields |
|---|---|---|
| `ui: power` | boot | `reset` (the chip's reset reason: `poweron`, `deepsleep`, `sw`, `usb`, `panic`, `task_wdt` (the [watchdog](#the-watchdog)), `int_wdt`, `wdt`, `brownout`, `other`), `resumed` (1 when a deep-sleep record was read), `auto_sleep_min`, `light_sleep_min` (0 when built with deep sleep only) |
| `ui: coredump` | boot, after a `panic`, `task_wdt` or `int_wdt` reset | the crash's summary from the core dump ([serial-log.md](serial-log.md#after-a-crash)) |
| `ui: loop_watchdog` | the end of `setup()` | `timeout_s`, `on` (0: the watchdog would not take the loop, or the simulator) |
| `ui: input power` | a short press when the button comes up, a long one when the hold reaches 2 s | `press` (`short` or `long`), `held_ms`, `t` |
| `ui: charging` | the STAT line changes, and at boot when it reads charging | 0 or 1, `t` |
| `ui: sleep cause=` | sleep starts | `cause` (`button`, `auto` or `battery`), `press`, `held_ms`, `stage` (the first: `light`, or `deep` when built without light sleep), `idle_ms`, `from` (the screen), `battery` (-1: no answer), `charging`, `clock_chip` (`none` when it does not read well), `clock` (the organizer's), `t` |
| `ui: shown screen=sleep` | the sleep screen's refresh | as every `shown` line |
| `ui: sd off` | the card powered down | `was_mounted` |
| `ui: sleep stage=deep` | an hour of light sleep ends | `after_ms`, `wake` (`timer`), `t` |
| `ui: clock boot` | boot | `read` (`good`, `not_set`, `no_answer`), `chip` (its time, or `none`), `clock` (the organizer's, or `none` while not set), `source` (`chip`, `settings` or `none`) |
| `ui: clock sync` | a minute's read finds the chip more than a second away, or stops or starts answering | `chip`, `clock`, `diff_s`; or `read=` when it does not read well |
| `ui: clock chip_write` | Set Time or Set Date | `ok`, `clock` (the time written) |
| `ui: gauge` | boot | `answered`; then `version`, `mode`, `config`, `update_flag` (CONFIG bit 7), `soc`, `vcell_mv`, `has_profile` (taken as holding one), `profile_nonzero` (of the 80 profile bytes) and `profile_crc` (a CRC-32 of them; the bytes are never printed) |
| `ui: battery percent=` | every reading | `percent` (-1 not known), `source` (`gauge`, `voltage`, `none`), `soc` (-1 no answer), `mv`, `volt_percent` (the curve's level), `charging`, `why` (`boot`, `wake`, `timer`, `sleep`), `t` |
| `ui: battery low` / `ui: battery critical` | the 10% alert is due / the 3% sleep is confirmed | `percent`, `source`, `t` |
| `ui: wake refused` | a wake from the battery's sleep, still at 3% or less and not charging | `reason=battery`, `battery`, `charging` |
| `ui: restore` | a deep-sleep wake, the screen restored | the screen, as in `shown` lines. `ui: restore memo_missing id=` when the memo is gone. |
| `ui: card wake` | a deep-sleep wake that goes [back to a card app](#back-to-a-card-app) | `in` (1: there is a card, and it can be read), `checked` (0: it had not answered in time), `waited_ms`, `since_ms` (from the check's start) |
| `ui: wake stage=` | the wake's screen is on the panel | `stage` (`light` or `deep`), `cause`, `reset` (`none` for light), `slept_ms`, `slept_from` (`chip` or `timer`), light only: `light_ms` (the time in light sleep by `millis()`) and `touch_ms` (the touch controller's restart); `battery`, `clock_chip`, `clock`, `ms_to_screen`, `t` |

| `ui: last_sleep` | after each `ui: alive` line (every 10 s) for 5 minutes after a boot or a wake, when there is one | the fields of the last `ui: sleep cause=` line, exactly as they were |
| `ui: last_wake` | the same, once the wake's own line is out | the fields of the last `ui: wake stage=` line, exactly as they were |

`battery` and `clock_chip` at sleep and at wake let a long sleep be
checked against the clock chip, and the battery's drain read off.

## The watchdog

A hang of the loop restarts the device instead of leaving it frozen on its
last screen. At the end of `setup()` the firmware sets ESP-IDF's task
watchdog to 60 seconds (`kLoopWatchMs`) and puts Arduino's loop task under
it (`power::board::watchLoop()`); Arduino feeds it before each `loop()`.
A `loop()` that does not come round within the 60 s makes the chip panic:
ESP-IDF writes a core dump, the chip restarts, and the boot says
`ui: power reset=task_wdt`, then the dump's summary
([serial-log.md](serial-log.md#after-a-crash)).

The timeout is long on purpose. A false reset loses what was on screen
and costs a boot, which is worse than no watchdog, so 60 s is many times
the longest stretch a pass is known to take:

- the sleep screen's blocking full refresh, its gray pass (1.5 s) and the
  store's compaction before sleep (about 1.4 s at 500 records,
  [storage.md](storage.md));
- the card's check and a folder's listing, each cut off at 2 s;
- a card app's script, cut off at 2 s;
- `store compact`, `dev shot`, a restart.

A book's opening and layout, the parse of a fetched page when its fetch
hands it over, and applying a restore also run on the loop and have not
been timed on the device; nothing seen so far is near a minute. Books'
covers are made on a worker of their own on core 0 ([reader.md](reader.md)),
off the loop; that worker yields a tick every 100 ms, so core 0's idle
task keeps running for the watchdog.

What may rightly run longer takes the loop off the watchdog while it runs,
and puts it back fed (`LoopWatchPause`, `pauseLoopWatch()`):

| Stretch | Why |
|---|---|
| Light sleep (`sleepNow()`) | up to an hour asleep inside `lightSleep()` |
| A sync session from the Sync app | joining takes up to 20 s, pairing waits up to 130 s for the code, and the session grows with the records |
| The serial `sync` command | the same join and session |
| Sharing as a drive (`driveShare()`) | waits for the card copy and checks the whole Drive image; ends in a restart or a refusal |
| `bench N` | as long as `N` records take |

`setup()` itself is not watched: the loop task is put under the watchdog
at its end. The Drive image has a 5 s watchdog of its own
([drive.md](drive.md)). The framework's sdkconfig already watched the idle
task on core 0 at 5 s; ESP-IDF has one timeout for everything it watches,
so that task is now watched at 60 s too. The loop runs on core 1, whose
idle task is not watched, as before.

`dev hang`, with developer mode on, saves what is in memory and stops the
loop on purpose, to see the watchdog work: 60 s later the device restarts
with `reset=task_wdt`. `dev crash` aborts at once, `reset=panic`
([developer-mode.md](developer-mode.md)).

## Reading a sleep from the host

Sleep turns the chip's USB off, so the serial port goes away while the
device sleeps, and comes back after the wake only once the host has found
the device again and reopened it. Lines printed around that gap can be
lost: the sleep's line on its way out, and the wake's line, printed before
the host is reading again. So the firmware keeps the last sleep's and the
last wake's lines in RTC memory (`power::LastLines`, through light and deep
sleep) and prints them again.

After a sleep, read these, from any time in the first five minutes after
the wake:

```
ui: alive t=... presses=... refreshes=...
ui: last_sleep cause=button press=short held_ms=80 stage=light idle_ms=5 from="..." battery=87 charging=0 clock_chip=... clock=... t=...
ui: last_wake stage=light cause=button reset=none slept_ms=... slept_from=chip light_ms=... touch_ms=... battery=87 clock_chip=... clock=... ms_to_screen=... t=...
```

- `ui: last_sleep` has the fields of the `ui: sleep cause=` line and
  `ui: last_wake` those of the `ui: wake stage=` line, in the table above.
  `press` and `held_ms` in the sleep line are the `ui: input power`
  line's.
- They follow each `ui: alive` line, every 10 s, for 5 minutes
  (`power::kRepeatLastLinesMs`) after the wake, or after the boot of a
  deep-sleep wake. So a host that has the port open again within about
  five minutes gets them at least once. The `t` fields say which sleep they
  are: compare them with the `ui: alive` line's `t` (after a deep sleep,
  `t` starts again from 0 at the boot).
- Just after a wake, before the wake's screen is on the panel, only
  `ui: last_sleep` is printed. A new sleep clears the last wake's line, so
  `ui: last_wake` is never from before the `ui: last_sleep` beside it.
- Both are kept in RTC memory as `RTC_DATA_ATTR`. A power-on or a reset
  other than a deep-sleep wake (the `reset` field of `ui: power`) starts
  them empty, and then nothing is printed.
- `ui: sleep stage=deep`, the move to deep sleep after an hour, is not
  kept. The deep wake's `slept_ms` covers that time.

The firmware does not try to tell when a host opens the port. The
Arduino core's USB Serial/JTAG driver (`HWCDC`) has no event for it: its
events are a bus reset, data received and data sent, and `if (Serial)`
turns true only once the driver has seen the host read a packet or send
data, so it says nothing until something is printed. Printing with the alive line works whatever the host does.

**Why lines went missing before a sleep.** One cause is found by reading
the driver and the chip's register description, and fixed: `Serial.flush()`
waits until the driver's ring buffer is empty, but the last packet (up to
64 bytes) is then still in the USB FIFO, waiting for the host to read it,
and light sleep turns the USB pad off at once. `power::board::flushLog()`
now waits, up to 100 ms, for the FIFO's "free" bit, which the chip clears
from the packet's send until the host has read it. It also no longer calls
`Serial.flush()` on a port that does not count as connected: there the
driver throws its whole ring buffer away. That accounts for the last 64
bytes or less before the sleep (`ui: sd off`, and perhaps the end of the
`ui: shown screen=sleep` line), not for `ui: input power` or
`ui: sleep`, which are printed a full refresh earlier, while the port is
up. Why those were lost is not known; see the development journal.

## The splash screen

Every restart and power-on shows the splash screen first, so the old
picture does not sit on the panel while the device starts: "PxOS" large
with a stippled shadow, "Starting…" and the build's number. A restart is a
crash, a reset, a flash, Restart in Preferences and coming back from Drive,
with no exceptions, so it always means the same thing. A wake from sleep
never shows it. A wake from deep sleep runs `setup()` like a restart, so
what decides is the reset reason (`ui::splashShows()`), whether or not the
sleep record turns out to be good.

It is always in Classic, and held as Preferences has the screen. The order
in `setup()`:

1. The panel's driver starts, and Preferences are read from NVS.
2. The splash is drawn straight into the panel's framebuffer and its
   refresh starts. It has to be a full one: after a reset the UC8279's
   driver does not know what the panel shows, and makes the first refresh a
   full one whatever it is asked for (`Uc8279X4Driver::displayStart()`).
3. That refresh runs in the background while the touch controller, the
   records, the card, the clock and the battery are read and the first
   screen is drawn.
4. `setup()` waits for what is left of it, then shows the first screen with
   a fast refresh, as one screen replaces another.

A wake from deep sleep has no splash and its first screen is a full refresh.

WxOS shows the same splash with its own name, by the same rule and in the
same order, inside the black border ([wxos.md](wxos.md#the-splash-screen)).

## How long a boot takes

Every boot, a wake from deep sleep included, logs how long its first
screen took to be on the panel, and a restart how long its splash did:

```
ui: splash shown_ms=... waited_ms=... start_ms=... call_ms=...
ui: first_screen up_ms=... ready_ms=... refresh=fast
```

`up_ms` is when that screen's refresh was done and `ready_ms` when the
screen was drawn and its refresh started, both from the start of the app.
The ROM's and the bootloader's time before it is not counted.

In the splash's line, `start_ms` is when it began, from the start of the
app, `shown_ms` from then until the panel was ready for the first screen,
`call_ms` the part of that the driver's call blocked for, and `waited_ms`
the part `setup()` had nothing left to do but wait. A `waited_ms` of 0
says the records took longer than the panel.

Both lines are printed again with each `ui: alive` line for the first five
minutes, so a host that opens the port later still gets them.

## Flashing a sleeping device

Deep sleep turns the ESP32-S3's USB off, so the serial port disappears
while the device sleeps. Light sleep does too: the framework's light sleep
calls `sleep_console_usj_pad_backup_and_disable()` (read in its library's
symbols, not its source), which is believed to turn the USB pad off until
the wake.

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
button, `--battery` sets the gauge and `BATTERY:n` changes it mid-run,
`--gauge-profile none` makes a gauge without a profile, `--charging` and
`CHARGING:on|off` set the STAT line, `--clock-chip none` takes the chip
away and `--clock-chip unset` makes it answer without a good time until
it is set. The chip starts at 2026-11-29 09:41:00, the design's time, and
a time it is set to is kept next to `--flash-dir`. Light sleep runs the virtual clock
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
- What the CW2017 holds: `ui: gauge` at boot. `has_profile=1` with
  `profile_nonzero` near 80 says the stock firmware's profile is still in
  it, and the level is the gauge's. `has_profile=0` says the level comes
  from the voltage curve.
- How far the gauge's level and the voltage curve's are apart, at rest and
  under use (`soc` and `volt_percent` in each `ui: battery` line).
- That the BM8563 answers and keeps time, and that Set Time writes it: the
  next boot's `ui: clock boot` should say `read=good` with the time set.
- Current in each stage, and so whether GPIO1 should stay high in deep
  sleep. The SDK does not say what else that rail feeds.
- Whether RTC memory keeps the record through a deep sleep on this board
  (believed: it is `RTC_DATA_ATTR`, which ESP-IDF keeps through deep sleep
  and sets again on any other boot).
- How the panel looks after an hour idle with its analog circuits off,
  and after its controller's own deep sleep.
- The USB port's behavior in light sleep, and whether `flushLog()` now
  gets the last lines before a sleep out.

## What to try on the device

1. Boot and read `ui: power reset=poweron resumed=0 auto_sleep_min=2 light_sleep_min=60`.
2. Press the power button briefly. Check `ui: input power press=short`, the
   `ui: sleep` line (battery, `clock_chip`), and the sleep screen.
3. Press it again after a few seconds. The port may need reopening. Check
   `ui: wake stage=light`, `touch_ms`, `ms_to_screen`, the screen it went
   to sleep on, and that taps work at once. If the sleep or wake line did
   not arrive, the next `ui: alive` line is followed by `ui: last_sleep`
   and `ui: last_wake` with the same fields. Note whether `ui: sleep`,
   `ui: shown screen=sleep` and `ui: sd off` arrived before the port went.
4. Type in a memo, press power, wake: the memo is saved and open, the
   keyboard closed. Tap the text: the keyboard opens at the end.
5. Hold the power button: at 2 s, `press=long held_ms=2000` and the
   light comes on (`ui: light on=1 ...`); no sleep when it is let go.
   Hold it again: off. A short press then sleeps with the light off
   (`ui: light off why=sleep`); the wake brings it back
   (`ui: light ... why=wake`).
6. Set Auto-sleep to 1 minute and leave it. It sleeps after a minute.
   With the charger plugged in (`ui: charging=1`) it does not.
7. Put it to sleep and leave it over an hour: the port goes, and
   `ui: sleep stage=deep` is the last line. Press power: it boots
   (`ui: power reset=deepsleep resumed=1`, `ui: restore ...`,
   `ui: wake stage=deep`) to the same screen. Compare `clock_chip` at
   sleep and at wake with a watch. After the next `ui: alive`,
   `ui: last_sleep` has the sleep's line from over an hour before, and
   `ui: last_wake` the deep wake's.
8. Flash it while it is asleep, by the steps above.
9. Preferences > Storage after a wake says "Ready" shortly after the
   screen is up (the background check; "Not checked" before it); Test card
   checks the card and passes.
10. The clock: at boot, `ui: clock boot read=good chip=... clock=...
    source=chip`, the two times equal, and the bar's time is a watch's.
    Set Time to a minute ahead: `ui: clock chip_write ok=1`. Restart from
    Preferences > Storage: the time is kept. Over the next minutes no
    `ui: clock sync chip=` line should appear (a difference of more than a
    second).
11. The battery: `ui: gauge ...` and `ui: battery percent=...` at boot.
    Note `has_profile`, `source`, `soc` and `volt_percent`. The icon's
    fill should match the level. Plug the charger in: `ui: charging=1`
    and the bolt beside the icon at once; Preferences > Power says
    "NN%, charging".
12. Low battery, if a run down is practical: at 10%, one "Battery low"
    alert (`ui: battery low`); at 3%, `ui: battery critical`, then
    `ui: sleep cause=battery ... stage=deep` and the low-battery screen.
    A press of the power button without the charger: `ui: wake refused`.
    With it: the wake.
