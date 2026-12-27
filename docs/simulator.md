# Headless simulator

A host build of the firmware that runs on the Mac with no device and no
window. It compiles the firmware's own sources, unchanged, against small
stand-ins for the Arduino core, NVS and the FreeInk drivers. A script taps
the screen and presses the bottom button and the side keys, waits for the
firmware's own log lines, and saves what the simulated panel shows as PNG.

There are seven runners, from the same runner code:

| Runner | Firmware | Render mode |
|---|---|---|
| `x4sim` | the organizer: `src/main.cpp` and `src/ui/`, as the firmware builds it: refreshes run in the background, and taps are read and drawn meanwhile | Mono, the firmware's default |
| `x4sim-gray` | the same, built with `-DX4_UI_RENDER_GRAY=1` (Gray4 always refreshes blocking) | Gray4 |
| `x4sim-blocking` | the same, built with `-DX4_UI_ASYNC_REFRESH=0`: every refresh blocks | Mono |
| `x4sim-window` | the same, built with `-DX4_UI_LINE_REFRESH_WINDOW=1`: a keypress on one line refreshes only its band | Mono |
| `x4sim-probe` | the touch probe: `src/probe/probe_main.cpp` | 1-bit |
| `x4sim-wx` | WxOS, the second shell ([wxos.md](wxos.md)): `src/wx/wx_main.cpp` and `src/wx/`, as the firmware builds it: refreshes run in the background, and touch is read and drawn meanwhile | Mono |
| `x4sim-wx-blocking` | the same, built with `-DX4_UI_ASYNC_REFRESH=0`: every refresh blocks, as WxOS's did before 2026-12-20 | Mono |

It is a software simulator. It does not emulate the ESP32-S3, the GT911, or
the e-ink panel. Hardware is the authority on everything the
[hardware journal](hardware-journal.md) lists. A passing simulator run is
not hardware validation.

## Commands

```sh
./scripts/sim_build.sh   # builds the six runners in .pio/sim/ with the system C++ compiler
./scripts/sim_test.sh    # builds, runs every case in sim/scenarios/, checks them
```

`sim_test.sh` writes logs, screenshots, and the host tests' reference
renders to `dist/sim/` (or the folder given as its argument), and exits
non-zero on any failure: the probe's cases at the top, the organizer's in
`mono/`, `gray4/`, `blocking/` and `window/`, Preferences > Storage once
per model card in `storage-<mode>/`, WxOS's in `wx/`, the host renders in `host/`. The whole suite takes
about 6 seconds, most of it compiling.
`./scripts/build.sh` replaces `dist/`, so run `sim_test.sh` after it.

Needs only Apple clang and the vendored FreeInk headers in
`third_party/freeink-sdk/`. No SDL, no PlatformIO, no network.

To run a script by hand:

```sh
.pio/sim/x4sim --script '0:WAIT:^ui: shown;200:TAP:285,378;0:WAIT:screen=memos;0:SHOT:out.png;0:QUIT'
.pio/sim/x4sim-gray --script-file sim/scenarios/ui-prefs.txt
.pio/sim/x4sim-probe --script-file sim/scenarios/miss.txt
.pio/sim/x4sim-probe --script-file sim/scenarios/mirrored.txt --touch-truth S--
.pio/sim/x4sim --script-file sim/scenarios/ui-memo-persist-1.txt --flash-dir /tmp/x4flash
.pio/sim/x4sim --script-file sim/scenarios/ui-storage.txt --sd-card exfat
.pio/sim/x4sim --script-file sim/scenarios/ui-storage-unreadable.txt --flash-unreadable
.pio/sim/x4sim --script-file sim/scenarios/ui-sleep-launcher.txt --battery 40
.pio/sim/x4sim-wx --script-file sim/scenarios/wx-shell.txt
```

`--sd-card` picks the model microSD card: `fat32` (the default), `exfat`,
`none`, `read-fail`, `write-fail`, `blank`, `stall` or `slow-fat`. See
"microSD card" under "What is modeled". `--card-dir DIR` keeps the model
card's files in DIR as well (`DIR/pxos/memos/...`), so a later
run with the same folder starts with them, and a test or a person can read
the record store's card copy there ([storage.md](storage.md)).

`--flash-unreadable` makes the data partition hold bytes that are not a
filesystem, as after the partition table changes without the erase. The
firmware must leave it alone: a format then ends the run with exit 5.

The power side ([power.md](power.md)): `--battery N` (0 to 100, default
87) or `--battery none` sets what the gauge reads, `--gauge-profile none`
makes a gauge that holds no battery profile (the firmware then goes by
the cell's voltage), `--charging` holds the charger's STAT line high from
the start, `--clock-chip none` takes the clock chip off the bus, and
`--clock-chip unset` makes it answer without a good time until the
firmware sets it. The chip starts at 2026-11-29 09:41:00, the design's
time, so the organizer's screens match the host tests'. With
`--flash-dir DIR`, a time the firmware sets the chip to is kept in
`DIR.clock-chip` for the next run; the model does not count the time
between two runs. With `--flash-dir DIR`, a run that ends in
deep sleep keeps the chip's RTC memory in `DIR.rtc-memory`, and the next
run with that folder boots as a wake from deep sleep, `--slept-ms N` later
(default 0).

`--splash` shows the splash screen at boot, as the device does at every
restart ([power.md](power.md#the-splash-screen)). Without it a run starts
with its first screen and a full refresh, as a wake from deep sleep does,
so a scenario's refresh counts and times are its own. The splash is up only
inside `setup()`: the script's due steps run when the wait for its refresh
ends, so `0:WAIT:^ui: splash start` and `0:SHOT:...` save it. `x4sim-wx`
takes it too, for WxOS's splash (`wx: splash start`).

Exit status: 0 after `QUIT`, a restart the firmware asks for, or deep
sleep, 1 when a
WAIT times out, 2 for a bad script or option, 3 when `--max-ms` passes
without `QUIT`, 4 when the firmware asked the model card for a change
outside its folder, 5 when it formatted a data partition that was not
blank, 6 at `QUIT` when the firmware left the radio on.

`--wifi joins` (the default) or `--wifi no-network` sets the radio's
model ([wifi.md](wifi.md), [sync.md](sync.md#over-wi-fi)): placeholder
networks in range, each with its password (a join with no network named
works, for the sync tests), or none, and a join that times out after 20 s
of virtual time. `--mac NAME=HOST:PORT`, repeated, names the Macs the
Sync app's lookup finds ([sync-app.md](sync-app.md)); none by default. The
sync link itself is a real TCP socket on this computer
(`sim/sync_link.cpp`). The model's waits pass in 20 ms ticks while the
Sync app's wait hook is set, so a tap meanwhile is read.

Script steps that are due run before each `loop()` and also inside the
firmware's `InputManager::update()`, so a scenario can WAIT, SHOT and TAP
while one long `loop()` runs, as the Sync app's session does. At the top
of `loop()` nothing new is due, so other scenarios run as before.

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
| `FLICK:x,y,x2,y2[,ms]` | A finger down on (x, y) that moves at an even speed to (x2, y2) and lifts after `ms`, default 120. Each poll reads where it is then, so the last point read is a little short of (x2, y2). For a flick on a list ([scrolling.md](scrolling.md)) |
| `DOWN:x,y`, `MOVE:x,y[,ms]`, `UP` | A finger down on (x, y) that stays there, moves to a point, at once or at an even speed over `ms`, and lifts. One at a time. For a drag that stops on the way ([scrolling.md](scrolling.md)). This project's addition. |
| `HOME[:hold]` | The bottom button (the pad below the screen, FreeInk's Home key) held for `hold` ms, default 80. Held 700 ms or more it is the home button's hold, which opens the floating bar (`HOME:800`) |
| `KEY:name[,hold]` | A side key, `LEFT` or `RIGHT`, held for `hold` ms, default 80. This project's addition to the grammar. |
| `POWER[:hold]` | The power button held for `hold` ms, default 80. This project's addition too. |
| `CARD:out`, `CARD:in` | The model card taken out of the slot (every call fails, as with no card), or put back (it mounts at the next check). This project's addition. |
| `FLASH:full`, `FLASH:room` | From now on no file in the data partition can grow, or they can again. A write that does not fit fails when the file is synced, as on the device. This project's addition. |
| `SERIAL:text` | `text` and a newline typed at the serial console, as for the store's bench (`SERIAL:bench 100`). This project's addition. |
| `BATTERY:n` or `BATTERY:none` | The gauge reads n percent from now on, or stops answering. This project's addition. |
| `CHARGING:on` or `CHARGING:off` | The charger's STAT line from now on. This project's addition. |
| `USB:on` or `USB:off` | A computer on the USB cable from now on, or not (`--usb` from the start): developer mode holds auto-sleep off while one is ([developer-mode.md](developer-mode.md)). This project's addition. |
| `WAIT:regex` | Wait until a firmware log line matches (ECMAScript) |
| `SHOT:path` | Save the panel as a PNG as the reader holds the device: 480x800 upright, 800x480 turned. The simulator takes the orientation from the firmware's last `ui: orientation=...` line, which it logs at boot and on every turn ([orientation.md](orientation.md)) |
| `QUIT` | Exit 0 |

A restart the firmware asks for (`esp_restart()`, from Restart in
Preferences > Storage) ends the run too, with exit 0 and a
`sim: t=... restart ...` line on stderr: the simulator cannot boot the same
process again. A next run with the same `--flash-dir` is the boot after it.
Deep sleep ends the run the same way, with `sim: t=... deep_sleep ...`.
While the firmware is in light sleep the script runs on: the model sleeps
in 10 ms steps until a `POWER` step holds the button down or the sleep's
time is up. A long sleep needs a longer `--wait-timeout-ms` and
`--max-ms`.

- `<ms>` counts from the start of the run or from the last matched WAIT,
  for every step until the next WAIT, not from the step before. Steps run
  in order, so a step with a smaller time after one with a larger runs
  late, and a TAP due in the past is over before the firmware sees it.
- A WAIT sees lines logged since the last TAP, HOME or KEY, and after a
  match the next WAIT searches only later lines. A step due while the
  firmware is blocked in a refresh runs after it, so a WAIT after such a
  step does not see what that refresh logged.
- `;` separates steps even inside a `#` comment, so comments avoid it.
- A WAIT that matches nothing within 30,000 ms exits 1
  (`--wait-timeout-ms`). A bad script exits 2. A run that passes
  `--max-ms` (600,000) without QUIT exits 3. At QUIT, a run in which the
  firmware asked the model card for a folder, a write or a delete outside
  `/pxos` exits 4.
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
| Firmware | `src/main.cpp`, `src/ui/`, `src/probe/` | Unchanged production code. `setup()` and `loop()` run as on the device. |
| Board profile | `third_party/freeink-sdk/.../BoardConfig.h` | FreeInk's real header, so the touch profile the firmware reads is the SDK's `XTEINK_X4_PRO`. FreeInk's `GrayscaleCapabilities.h` is used as is too. |
| Stand-ins | `sim/include/` | `Arduino.h`, `Wire.h`, `EInkDisplay.h`, `InputManager.h`, `Preferences.h`, `LittleFS.h`, `XteinkDetect.h`, plus 2 headers only `BoardConfig.h` needs. Each declares only what the firmware calls, with the SDK's signatures. |
| Runner | `sim/sim.cpp` | `main()`, the script, the virtual clock, the simulated touch panel, and screenshots. |
| microSD slot | `sim/sdmmc_card.cpp`, `test/host/fake_card.h` | Links in place of `src/storage/sdmmc_card.cpp`, the device's driver. `src/storage/card.cpp`, which decides what to check and write, is the firmware's own. |
| The board's sleep calls | `sim/power_board.cpp` | Links in place of `src/power/board.cpp`. `src/power/power.cpp`, which decides when to sleep and what to keep, is the firmware's own. |
| PNG writer | `test/host/portrait_png.h` | Shared with the host tests, so both write identical files for the same framebuffer. |

## What is modeled

| Behavior | How | Based on |
|---|---|---|
| Panel framebuffer | 800x480, 1 bit per pixel, MSB first, 1 = white, the FreeInk layout. A refresh copies it to the "glass". SHOT saves the glass as the reader holds it. | `FreeInkDisplay.h`, `render.h` |
| Refresh time | `displayBuffer()` blocks the virtual clock 1612 ms (full) or 596 ms (fast) | Call durations logged on the one unit, 2026-11-29 |
| Panel controller | `applyXteinkDisplayController()` promotes the profile to UC8279 and returns true | The unit's boot log: `controller=6 promoted=1` |
| GT911 presence | ACK at 0x5D only | The unit's boot log: `gt911_ack=0x5d` |
| Touch mounting | A finger at portrait (x, y) reports raw (x, y), which is the `S-Y` profile. `--touch-truth` picks one of the 8 swap/flip codes instead, to simulate a unit mounted differently. | Two 5/5 passes on hardware, only `S-Y` fitting |
| Touch driver | Edge flags, the profile transform, release keeping the last x/y, held time, a Home tap on release under 700 ms | `InputManager::pollGt911` at `de19f15`, by reading |
| Polling | The driver is sampled only when the firmware calls `update()`, so contacts during a blocking refresh are seen only after it | Same |
| Side keys | `KEY:LEFT` and `KEY:RIGHT` set `BTN_UP` and `BTN_DOWN` while held; `wasPressed()` reports the press edge | FreeInk's X4 Pro profile: Left on GPIO0 maps to `BTN_UP`, Right on GPIO7 to `BTN_DOWN` |
| 4-level gray | `displayGrayscaleBase(Absolute, mode)` shows the 1-bit base with `mode`'s time; `copyGrayscaleBuffers` and `displayGrayBuffer` make the planes the glass, adding 1612 ms. SHOT saves them as 8-bit gray at 0, 85, 170, 255. | The call order in FreeInk's grayscale doc. The gray pass's time and the levels' look are not measured: 1612 ms is an assumption. |
| NVS | `Preferences` keeps bytes in memory for one run | Arduino-ESP32's `Preferences` signatures |
| Async refresh | `displayBufferAsync()` changes the glass at once and leaves the panel busy for the refresh's time while the clock runs on, so the firmware keeps polling touch. `refreshBusy()` reports it; a blocking call waits it out first. | FreeInk's `FreeInkDisplay.h` comments. The device's first typing session ran this path; its timing is not modeled from it. |
| Window refresh | `displayWindow(x, y, w, h)` copies that rectangle of the framebuffer to the glass and blocks 596 ms | The SDK's signature. The time is an assumption until the refresh probe measures it. |
| microSD card | A model card (`test/host/fake_card.h`) answers the driver calls: sectors for the MBR and boot sector, mount, free space, a root folder with 3 entries, and files kept in memory. `--sd-card` picks a FAT32 card of 29.7 GB, an exFAT card, no card, a card whose reads fail, one whose writes fail, a blank one, one that never finishes initializing (`stall`, 1.5 s per attempt), or a FAT32 card whose free-space count takes 5 s (`slow-fat`). A deadline set by the check cuts any call at the deadline, as the device driver does. It keeps its own clock (200 ms per power cycle, writes at 400 KB/s, reads at 1200 KB/s), so the simulator's clock does not move and the `ui: sd` lines are the same on every run. It counts any change asked for outside `/pxos`, apart from the check's rename of the folder older builds used, `/x4-pro-organizer`, which it moves with everything in it (a `--card-dir` with that folder shows the move). Files and folders behave as FatFs's do where the record store relies on it: a file goes only into a folder that is there, a rename fails when the new name is taken, a folder is removed only when empty. `CARD:out` and `CARD:in` take it out and put it back. The record store's card copy runs its worker in the main loop between frames (`sim/card_worker.cpp`), on this clock. | Nothing measured: the times are made up, except the power cycle's 200 ms, which is the firmware's own delay. FAT itself is not modeled. |
| Power button, sleep and wake | `POWER` steps hold the button. Light sleep runs the clock and the script in 10 ms steps until the button is down or the time is up. Deep sleep keeps the RTC memory next to `--flash-dir` and ends the run; a timer wake armed with it (Timer, [timer.md](timer.md)) is kept too, and the next run is woken by it when `--slept-ms` reaches it. The light sleep's timer ends it at the time asked. The gauge reads `--battery` (or `BATTERY:`), with a profile unless `--gauge-profile none`; the charger's STAT line is `--charging` (or `CHARGING:`); the clock chip keeps its own time from 2026-11-29 09:41:00 at the first run's start, through every sleep, unless `--clock-chip none` or `unset`, and takes the time the firmware sets. The RTC timer counts the same time. The touch controller's restart after light sleep takes no time. | Nothing measured. The pins and the reset reason come from the SDK and ESP-IDF, by reading; see [power.md](power.md). |
| NVS | `Preferences` keeps its keys in memory, or, with `--flash-dir DIR` and `--keep-nvs`, in `DIR.nvs`, so a restart or a deep sleep's wake reads what the run before wrote (settings, app preferences, each app's place, the timer). | Arduino-ESP32's `Preferences` signatures, as the firmware calls them. |
| Flash | `LittleFS` keeps files in memory, or in the folder given by `--flash-dir`, so a second run sees what the first wrote. The partition is `partitions.csv`'s `data` (0xBD4000 bytes at 0x410000). A fresh partition is erased flash: it does not mount, `esp_partition_read()` reads all 0xFF, and `format()` makes a filesystem. With `--flash-unreadable` it does not mount and reads bytes that are not 0xFF from 0x180000 on. The store's writes are open, write, sync and close calls (`sim_host.h`), in place of the device's POSIX ones: a written file appears whole when it is synced or closed, which is what fails past the partition's size, or after `FLASH:full`; rename replaces. The firmware always runs from `app0`. | Arduino-ESP32's `LittleFS` signatures and littlefs's documented commit on sync and close. Block use and timing are not modeled. |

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
- I2C, SPI, power rails, what sleep does to the chip and the panel, the
  RTC, frontlight, battery, USB CDC stalls. The sleep and wake logic runs
  against a model ([power.md](power.md)). The frontlight there is two
  numbers, the duties the firmware sets, printed on stderr as
  `sim: ... light cool=N warm=N held=0|1` at each change.
- The microSD card: whether it powers up, answers and reads, its file
  system, its speed, and what FAT does on it. See [sd-card.md](sd-card.md).
- Rendering time. Drawing costs no virtual time, so `draw_ms` and
  `ahead_ms` are always 0 here. `./scripts/draw_bench.sh` times the drawing
  on the Mac instead, which compares one version of the code with another
  but is not the device's time.
- The panel-controller probe, the ESP32 itself, flash layout, and boot.

## Test cases

`sim_test.sh` runs these and also checks refresh counts and the boot lines.

The organizer's cases, each run by `x4sim` and `x4sim-gray` unless the
table says otherwise. In the scripts, a tap that follows a log line other
than `ui: shown` waits 700 ms (1700 after a full refresh), longer than the
refresh the line's input started, so that with refreshes in the background
each input still gets a refresh of its own. Forty screens in each mode, and five more in
Mono, equal the host test's renders byte for byte. Since the device bar went (2026-12-25), `HOME` is the
home button's tap, Home, and `HOME:800` its hold, which opens the floating
bar: its five default slots' middles are at y 738 and x 58 (Menu), 149
(Keyboard), 240 (Light), 331 (Rotate) and 422 (Refresh). A tap on the title
row, such as `TAP:240,26`, opens the menu bar.

| Case | Checks |
|---|---|
| `ui-launcher` | Boot with a full refresh and the launcher's categories seeded, the six apps on one page (the right side button's Page down does nothing), Memos opened by its icon (two fast refreshes), a three-page memo paged by the side buttons, the bottom button back to the launcher (a full refresh, leaving the app), Home on the launcher stepping Main, System, Utilities and back to All (Unfiled, empty, passed by), the picker choosing Main, and App > Category…, from a tap on the title row, moving Fonts into Main. Seven screens equal the host test's renders. |
| `ui-menu` | A tap on the title row opens Memos' Record menu, another title (Options) switches menus, a tap outside and an item (About, reached from the floating bar's Menu slot) close it with a fast refresh, a hold of the home button over the menu closes it for the floating bar and another hold closes that, a tap on the launcher's bar opens its menu, and Options > Preferences opens Preferences. |
| `ui-keyboard` | The floating bar's Keyboard opens the keyboard on the launcher, where W finds no app and M finds Memos on the page shown; Memos opens from its icon with the keyboard up (five rows a page); H in the list starts a memo, Done saves "hi" and closes the keyboard; it stays open from the list to the launcher; on Preferences' first screen a key searches and Delete empties the search, a key does nothing on Keyboard and Buttons, and its Side buttons row opens the Side Buttons page, which fits above the keyboard; the floating bar's Keyboard closes it, and opened again the keyboard's Hide key closes it. Five screens equal the host test's renders. |
| `ui-prefs` | Preferences' first screen, then Date and Time: Set Time (hour, pm, OK); Done, Power: Auto-sleep; Done, Keyboard and Buttons, its Side Buttons page, after which the Left button goes to the launcher. Three settings saves. |
| `ui-text` | Preferences > Text: Default font set to Thin from its popup (each font's name in itself), the panel and the launcher drawn in it, Preferences reopened on the Text panel where it was left, then Default, back to Classic. Then the launcher's Options > Display Options…: Font Compact, OK, the labels in Compact. Two settings saves and one of `ap-launcher`. Nine screens equal the host test's renders. |
| `ui-reopen` | Mono only. The long memo on page 2, Home, Memos again: back on that page; left as it was, nothing written. Preferences' first screen, Screen, Home, Preferences again: the Screen panel. Two NVS writes (`ui: app state written`), one per app whose place changed. The simulator's NVS lasts one run, so the host tests cover a restart. |
| `ui-refresh` | The menu opened and closed five times: closes 1 to 4 fast, the 5th full, the next fast again. Options > Preferences… in Memos opens Memos' own dialog and Cancel closes it, both fast; Home then leaves the app: full. 3 full, 17 fast. |
| `ui-buttons` | Preferences > Screen > Floating Bar: slot 1's list, slot 3 set to Up, six slots then four, slot 1 set to Keyboard while slot 2 keeps it, the floating bar (four slots) opening the keyboard from slot 1 and closing it from slot 2, Default. Then Preferences > Keyboard and Buttons > Side Buttons: the Right button set to Menu, which opens and closes the menu, Default. Seven settings saves. Four screens equal the host test's renders. |
| `ui-turned` | Preferences > Screen > Orientation set to Right edge up, then the launcher turned, its apps on one page, the floating bar opened by a hold and closed by a tap off it, the side buttons traded, Home stepping to Main, and the Memos list. TAP takes portrait pixels: screen point (x, y) turned is portrait (479 - y, x). Five 800 x 480 screens equal the host test's renders. |
| `ui-turned-typing` | Turned right edge up, the keyboard strip beside a memo: e, a and Tab, each a line refresh, then 123. Also run by `x4sim-window`, where the three are windowed refreshes of the text's 472 px band, and the glass ends the same as in `x4sim`. |
| `ui-full-refresh` | Preferences > Keyboard and Buttons > Side Buttons: the left button set to Full refresh. In a three-page memo the floating bar's Refresh (its fifth slot by default) and a press of the left button each redraw the same screen with a full refresh. One settings save. The memo's screen before and after equals the host test's render. |
| `ui-memo-prefs` | Memos > Options > Preferences…: Font Compact and Sort by Title, OK, the list in Compact by title and the `ap-memos` record saved (12 bytes); a memo typed in in Compact, then Font Classic chosen with the keyboard open, the dialog above the keys, and typed in again, each keypress a line refresh. Six screens equal the host test's renders. Also run by `x4sim-window`, where the four line refreshes are windowed bands of 56 px. |
| `ui-memo-edit` | A memo read, the keyboard opened by a tap on the text, letters as line refreshes that draw only their line, shift, numbers, return, Done saving 107 bytes and going back to the list, and the floating bar's Keyboard opening the keyboard and, after one more letter, closing it, saving and staying in the memo. Also run by `x4sim-blocking`, and by `x4sim-window`, where its seven line refreshes are windowed. |
| `ui-keyboard-options` | Preferences > Keyboard and Buttons from the index, Show lowercase letters set On from its popup (one settings save), then a memo's keyboard in lower case, shift on (capitals on the keys) and tapped again to cancel, taps in the blank half key at each end of the second row typing a and l, and shift for one capital. Five screens equal the host test's renders. |
| `ui-memo-new-delete` | New, Done on an empty memo (thrown away), a new memo typed, stored by Done, which shows the list's second page, Record > Delete Memo…, the alert's Cancel and Delete. |
| `ui-memo-persist-1`, `-2` | Mono only, two runs on one `--flash-dir`, with `ui-restart` between them: the first reads the fresh partition through (all 0xFF), formats it, seeds nine memos and stores a tenth; the second mounts without formatting or reading it through, and loads ten. |
| `ui-flash-full-1`, `-2` | Mono only, two runs on the same `--flash-dir`, after those: with `FLASH:full`, an append and then a rewrite of the memos' file fail, and "Not saved" comes up over the launcher after Home and over the list after Done; with `FLASH:room` between, a save takes all of it. The next boot has the ten memos, the tenth as it last saved. |
| `ui-restart` | Preferences > Storage > Restart…: the alert (equal to the host render), Cancel, then Restart, which ends the run the way the device restarts. |
| `ui-storage-unreadable` | `--flash-unreadable`: the boot reads the partition up to its first byte that is not 0xFF, formats nothing, keeps the memos in memory and shows "Storage can't be read. Nothing was erased." (equal to the host render). |
| `ui-fast-typing` | "hello world" at one tap every 150 ms, held 60 ms, while refreshes take 596 ms. `x4sim`, the firmware's default, keeps all 11 characters, each drawn ahead while the panel is busy, in 4 line refreshes; `x4sim-blocking` keeps 3. |
| `ui-storage` | Preferences > Storage chosen from the index, then Test card. Run once per model card, Mono, in `storage-fat32/`, `-none/`, `-exfat/`, `-read-fail/` and `-write-fail/`, and with the FAT32 card in Gray4 in `storage-gray4/`. Both screens of each equal the host test's renders. The `ui: sd` lines are checked exactly for the FAT32 card. Also run with the `stall` and `slow-fat` cards, whose checks give up at the 2 s limit (`gave_up=time`). |
| `ui-sleep-launcher` | The power button on the launcher's Main category (a Home press from All): a short press sleeps once the button is up (the sleep screen, equal to the host render), a press wakes it to the same category (equal to the host's) with a full refresh, the wake press is not a press, and a 3.5 s hold turns the light on at 2 s without sleeping; a short press then sleeps with the light off (held low), and the wake turns it back on. |
| `ui-light` | Preferences > Screen > Frontlight, on the panel's second page (equal to the host render, in Mono and Gray4): Light On, Brightness 5 and Warmth Warmest each set the model light's duties at once, as `sim_test.sh` counts. |
| `ui-light-action` | Mono only. The floating bar's Light, its third slot by default, over the Memos list (equal to the host render): a tap turns the light on, the next off, each with one fast refresh for the bar going and none for the light. |
| `ui-auto-sleep-picker` | Preferences > Power's Auto-sleep picker (equal to the host render): 1 minute, after which it sleeps a minute after the last tap, then Never, after which eleven idle minutes pass with no sleep. |
| `ui-sleep-memo` | Mono only. A memo being typed, then the power button: saved as Done saves it, the keyboard closed, and the wake back to the memo (equal to the host render). |
| `ui-auto-sleep` | Mono only. The default 2 minutes, counted from a tap at 100 s, not from boot. |
| `ui-auto-sleep-charging` | Mono only, `--charging`: three idle minutes and no sleep. |
| `ui-sleep-no-gauge` | Mono only, `--battery none --clock-chip none`: the sleep screen without the battery line (equal to the host render), and the time asleep from the RTC timer. The boot's clock is the time last set. |
| `ui-clock-set` | Mono only. Set Time writes the clock chip; the minute's re-reads find no difference to log, and the sleep and wake lines carry the new hour. |
| `ui-clock-unset-1`, `-2` | `--clock-chip unset`, two runs on one `--flash-dir`: the boot asks Set Time (equal to the host render, in Mono and Gray4), then Set Date, and writes the chip once both are confirmed; the next boot takes the chip's time and asks nothing. |
| `ui-battery-voltage` | Mono only, `--gauge-profile none --battery 55`: the boot's `ui: gauge` line says no profile, the level comes from the voltage, and `CHARGING:on` shows the bolt at once (equal to the host render) and `CHARGING:off` takes it away. |
| `ui-battery-low-1`, `-2`, `-3` | Mono only, three runs on one `--flash-dir`: from 12%, `BATTERY:10` brings one "Battery low" alert (equal to the host render) and 9% none; at 3%, confirmed 5 s later, the device sleeps deep at once with the low-battery screen; the next boot, still at 2% and not charging, goes back to sleep without drawing; with `--charging`, it wakes to the launcher. |
| `ui-calc` | Mono and Gray4: Calc's keys, chaining, Error, Recent Calculations, reopening where left, the keyboard's digits. |
| `ui-clock` | Mono and Gray4: Clock's face, the minute turning with one fast refresh, Set Time…. |
| `ui-card-apps` | Mono only, with a `--card-dir` that holds one broken card app: it is found at boot, Counter is put on the card over serial, opened, tapped, slept in, woken and left, the broken one ends in its alert, and both are taken off again. |
| `ui-card-wake-1` to `-4` | Mono only, on one `--flash-dir` with `--keep-nvs` and a `--card-dir` with the sample card apps: a contact half typed, the power button, and an hour later deep sleep; the wake, which goes back to it in one draw; a wake from a copy of the same sleep with no card in, to the launcher; and a restart, whose first screen has the apps' icons. |
| `ui-files`, `ui-files-wake` | Mono only, two runs on one `--flash-dir` and a `--card-dir` of made-up names: folders opened and left, a file's Details, hidden files, a sleep in a folder, the card taken out and put back, developer mode's lines, and the wake from a deep sleep, at the root. `sim_test.sh` then finds the card as it was and none of its names in any log, the flash or NVS. |
| `ui-scroll` | Mono only, with a `--card-dir` that holds a folder of seven pages: drags near the right edge, slow, fast and quicker than the bar, a lift during a refresh, sliding off to the left, a tap there, a finger held still, a side button and a sleep in the middle of one, and the same in steps by developer mode. |
| `ui-timer-open` | Mono and Gray4: Timer as it first opens, equal to the host render. |
| `ui-timer` | Mono: Timer's presets and Start, Home, the timer going off over the launcher, 24 blinks and the light's pulses, OK; then `timer 5` over serial. |
| `ui-timer-light-sleep` | Mono: `timer 90` over serial, the power button, and the light sleep's timer wake. |
| `ui-timer-deep-sleep-1`, `-2` | Mono, two runs on one `--flash-dir`: `timer 3700`, an hour of light sleep, deep sleep with the timer's wake armed; the next run is woken by it, reads `as-timer`, and the timer goes off in the first refresh. |
| `ui-sleep-deep-1`, `-2` | Mono only, two runs on one `--flash-dir`: a memo typed, the power button, an hour of light sleep, then deep sleep, which ends the run; the second run, `--slept-ms 7200000`, boots as the wake, skips the boot's card check, opens the same memo with the keyboard closed, and moves the clock on by the clock chip's three hours; the card copy then checks the card in the background and catches up. |
| `ui-card-copy-1`, `-2` | Mono only, two runs on one `--flash-dir` and `--card-dir`: the boot's catch-up writes the nine memos' files; a new memo's file is written and read back; with the card taken out an edit and a delete wait, and Preferences > Storage says "2 waiting"; put back, Test card's catch-up rewrites the one and removes the other's file, and the panel follows to "Up to date". The second run finds every file right. `sim_test.sh` then checks the card's folder: nine files, each a record's under its own id, the edit in its file, the deleted memo's file gone, no temp files. |
| `ui-migrate` | Mono only. A fresh `--flash-dir` with three memos in the old one-file-each format, one damaged file and the old book record, written by `sim_test.sh`: the first boot moves the three into the store with their ids, reads them back, removes their files and the book record, leaves the damaged file, seeds nothing, and copies the three to the card. |
| `ui-bench` | Mono only. `SERIAL:bench 100`: the bench's lines, then nothing of it left in flash or on the card, and the memos' files as they were. An unknown command, `bench 0`, and a second `bench` typed while one runs are refused. |
| `ui-splash`, `ui-splash-turned` | `--splash`, Mono: the splash, upright and turned (equal to the host renders), in a full refresh, then the first screen in a fast one. `ui-splash-turned` runs after `ui-turned` on one `--flash-dir` with `--keep-nvs`. |
| `ui-splash-blocking` | `--splash`, `x4sim-gray` and `x4sim-blocking`: the same where every refresh blocks. |
| `ui-splash-bad-record` | `--splash`, Mono: a wake from deep sleep with a damaged sleep record shows no splash. `ui-sleep-deep-2` and `ui-battery-low-2` run with `--splash` too, and show none. |
| `ui-tap-during-refresh` | `x4sim-blocking` only. A finger down through boot is ignored, a second tap inside a fast refresh is merged, and a tap while an app opens is merged too (see below). |

The touch probe's cases, run by `x4sim-probe`:

| Case | Checks |
|---|---|
| `five-hits` | 5/5, `sdk_fits=1`, `fits=S-Y`. Start, two-hits, and done screens equal the host test's renders byte for byte. |
| `miss` | A tap in the gap between targets 1 and 2 counts for target 2 as a miss, and the pass moves on. Summary `hits=4/5 sdk_fits=0 fits=none`. |
| `home-reset` | Home mid-pass logs `probe: home` and starts pass 2 with a full refresh. The screen equals the start screen. |
| `done-reset` | A tap on the done screen starts pass 2 and is not scored. |
| `tap-during-refresh` | A contact that starts during a refresh is not accepted (see below). |
| `mirrored` | With `--touch-truth S--`, the firmware reports `fits=S--` and `hits=1/5`. The done screen equals the host test's mirrored render. |

WxOS's cases, run by `x4sim-wx` into `wx/`. It takes the same options and
script steps as `x4sim`; its log lines start `wx: `, and every refresh
but the sleep screen's runs in the background. `wx: refresh n=N` comes
when a refresh is seen done, so a step timed from it finds the panel
free. It never formats the data partition, so on a blank `--flash-dir`
(or none) its records are the first-run placeholders, in memory.

| Case | Checks |
|---|---|
| `wx-shell` | A blank flash: Home, the launcher from the pad, Memos, a flick up on its one page, the ellipsis menu and its Category layer, Home with Memos' card. Each screen equals `test_wx`'s render. |
| `wx-sleep` | `--wait-timeout-ms 200000`: a short press of the power button sleeps (the sleep picture Shuffle picked, named in the log's `wx: sleep_picture shown=KEY`, equals `test_wx`'s `wx-sleep-KEY`), a press wakes it to Memos with a full refresh (equal to `wx-seeded-memos`), a long press does nothing, and 2 minutes untouched it sleeps by itself, showing another picture. |
| `wx-sleep-deep-1`, `-2` | Two runs on one blank `--flash-dir`: the power button, an hour of light sleep, then deep sleep, which ends the run; the second run, `--slept-ms 7200000`, boots as the wake, to Home. `sim_test.sh` then checks the folder was never made: WxOS left the blank partition blank. |
| `wx-pxos-store` | A `--flash-dir` that `x4sim`'s `ui-memo-persist-1` wrote first: WxOS mounts it (`writes=on`), reads PxOS's ten memos, opens Memos, chooses a category, sleeps and wakes, changing no record. `sim_test.sh` checks every file in the folder is as PxOS left it, byte for byte, that no `ui: store save` line was logged, and `serial_command.py --boot-summary` on the log. |
| `wx-store-tidy` | The same folder with a temp file beside the memos, as a rewrite cut off between its steps leaves one: WxOS's load removes it (`ui: store tmp_removed`) as PxOS's does, and the folder is again file for file as PxOS left it. |
| `wx-memo-type-1`, `-2` | Typing in a memo on a `--flash-dir` `x4sim`'s `ui-memo-persist-1` wrote first. Part 1, by `x4sim-wx`: the first memo, a tap below its last line, "ab", saved when typing pauses (`wx: memo save ... why=pause`), back, then New, "hi", saved at its pause, and a "c" typed when `QUIT` cuts the power. Part 2, by `x4sim`: PxOS loads eleven memos, none damaged or torn, and `SERIAL:memo list` prints them. `sim_test.sh` checks two saves and no other store write in part 1, the first memo's text ending in "ab" at its second revision, and the new memo "hi" without the "c". |
| `wx-fast-typing-1`, `-2` | Typing faster than the panel refreshes, on a `--flash-dir` `x4sim`'s `ui-memo-persist-1` wrote first: New, then "hello world" at a tap every 150 ms, held 60 ms. Part 1, by `x4sim-wx`: all 11 keys, 8 drawn while the panel was busy, shown in the first key's refresh and 3 more, and one save at the pause; part 2, by `x4sim`, reads "hello world" back. Part 1 is also run by `x4sim-wx-blocking`, which keeps 3 keys and saves "h d". |
| `wx-edges-1`, `-2` | The screen's edges, with `--keep-nvs`. `x4sim`'s `ui-clock-format-1` fills a `--flash-dir` and saves PxOS's settings record first. In part 1 WxOS reads that record, and its device menu sets the top edge to 8 px and the left to 4 px, each written back into the record (`wx: settings saved record=loaded`). `sim_test.sh` checks that the folder is as PxOS left it and that the record changed in its four border bytes and its check bytes alone. Part 2 boots on a blank folder, given a copy of that NVS, inside the border, and must match `test_wx`'s `wx-seeded-memos-edges.png`. `x4sim`'s `ui-border-from-wxos` then boots PxOS on the first folder, and its launcher must show the border. |
| `wx-sleep-picture-1`, `-2` | The sleep picture, on one blank `--flash-dir` with `--keep-nvs`. Part 1 chooses Peacock Skirt in the device's menu (`wx: sleep_picture saved choice=peacock-skirt`) and sleeps; part 2 restarts, reads the choice back and sleeps on it. Both screens equal `test_wx`'s `wx-sleep-peacock-skirt.png`. `sim_test.sh` checks that the NVS holds `wxos/sleep_picture` and nothing else, PxOS's settings record included, and that the folder was never made. |
| `wx-splash`, `wx-splash-edges` | `--splash`: WxOS's splash, equal to `test_wx`'s `wx-splash-sim.png`, in a full refresh, then Home in a fast one, and the boot summary's `splash:` line. `wx-splash-edges` runs after `wx-edges-2`, on its blank folder and its NVS, and the splash inside that border equals `wx-splash-edges-sim.png`. `wx-sleep-deep-2` runs with `--splash` too, and shows none. |

| Miss, done | Second finger during a refresh |
|---|---|
| ![](screens/sim-miss-done.png) | ![](screens/sim-tap-during-refresh.png) |

### A contact during a refresh

With blocking refreshes (`x4sim-blocking`, `-DX4_UI_ASYNC_REFRESH=0`), the
firmware does not accept a contact that starts while the panel is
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

The organizer keeps the probe's rule (a press counts only if the finger has
been up since the last refresh ended), and `ui-tap-during-refresh` shows the
same two forms there. It adds one finding: opening an app from its icon
blocks for two fast refreshes, about 1.2 s, so a tap in that window is lost
the same way. A tap on the title row 500 ms after the icon leaves the app open
with no menu, and only the release line's last point (`last=240,26`) shows
it happened. A second tap
that both lands and lifts inside a refresh leaves no log line at all.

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
`GfxRenderer` and HAL. For a FreeInk-direct firmware, the stand-in headers are about 260 lines and
the runner about 500, and together they cover every call the firmware makes.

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
