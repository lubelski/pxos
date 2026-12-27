# PxOS

PxOS is firmware for the Xteink X4 Pro e-ink device: an organizer that is
spiritually Palm OS, modernized where it makes sense. Until 2026-12-01 the
project was called x4-pro-organizer; its folder on the microSD card moves
from `/x4-pro-organizer/` to `/pxos/` on its own
([docs/sd-card.md](docs/sd-card.md#the-cards-folder-and-the-rename-to-pxos)).

It keeps what made Palm good to use: its layout and proportions, a screen that
answers a tap, apps that open where you left them, categories, and one
consistent set of menus and dialogs. It changes what this device calls for:
pixel fonts drawn for this panel instead of Palm's, a home button and a
floating bar of actions in place of Palm's buttons, paging suited to e-paper, a screen that turns, and records kept
as plain text a computer can read. It does not run Palm software and uses no
Palm artwork or fonts.

The current plan is the four core organizer apps, Memos, Tasks, Calendar and
Contacts, with small ones around them. Memos and Tasks are built; Calendar and
Contacts are not started yet.

The current stage is v0.2, the shell: a Palm-style launcher, the
menus every screen shares and a configurable floating bar of actions, and a
Preferences app, built from the project's Figma design
([docs/launcher.md](docs/launcher.md)). Memos is the first real app: memos
typed on a docked on-screen keyboard, with its own Preferences (Font and
Sort by) as Palm apps had ([docs/memos.md](docs/memos.md)), and Tasks,
a to-do list grouped by due date with priorities, ticks and notes
([docs/tasks.md](docs/tasks.md)), both filed under Palm-style categories
and both kept in the record store every app will use: one file per app in the
device's flash, and a plain-text copy of every record on the microSD card
that any computer can read, with snapshots of the store on the card,
Import of edits made on a computer, and Restore
([docs/storage.md](docs/storage.md)). Datebook's events are kept there
too, ahead of Datebook's screens ([docs/datebook.md](docs/datebook.md)). Preferences > Storage takes a first,
careful look at the microSD card: the boot check only reads, Test card
writes one file in the project's own folder and deletes it, and nothing
formats the card
([docs/sd-card.md](docs/sd-card.md)), and has Eject, Use card and Restart. The screen can be held
upright or turned a quarter either way
([docs/orientation.md](docs/orientation.md)), every screen laid out on the
whole of it: there is no device bar
([docs/without-the-device-bar.md](docs/without-the-device-bar.md)). A list
of many pages turns a page at a flick up or down anywhere on it, and
scrolls by dragging near its right edge
([docs/scrolling.md](docs/scrolling.md)). Calc is a pocket
calculator with a memory and Recent Calculations
([docs/calc.md](docs/calc.md)), and Clock shows the time large and
moves on each minute ([docs/clock.md](docs/clock.md)), and Timer counts
down through sleep and blinks the screen when it ends
([docs/timer.md](docs/timer.md)), and Fonts shows every character of
each pixel font at the panel's own pixels, one enlarged, sample text and
the sizes side by side ([docs/fonts-app.md](docs/fonts-app.md)), and
Books is a barebones EPUB reader for the books in `pxos/books` on the
card ([docs/reader.md](docs/reader.md)), and Drive puts the card on a
computer as a USB drive, from a small firmware image of its own that PxOS
restarts into ([docs/drive.md](docs/drive.md)), and Files shows what is on
the card, and changes none of it ([docs/files.md](docs/files.md)). These are
the launcher's apps,
filed under its own categories (Main, System and Utilities to start),
which Home steps through as Palm's did; the placeholder apps of earlier
builds are gone ([docs/launcher.md](docs/launcher.md#the-launchers-categories)). The portrait touch probe from bring-up
([docs/touch-probe.md](docs/touch-probe.md)) still builds as its own
firmware. Both use the board profile, panel driver, and touch driver from the
[FreeInk SDK](https://github.com/Free-Ink/freeink-sdk), vendored at a pinned
commit in `third_party/freeink-sdk/` (see its `VENDORED.md`).

- Build: `./scripts/build.sh`. Details in [docs/build.md](docs/build.md).
- Host tests for the shell and the probe: `./scripts/host_test.sh`.
- Headless simulator, scripted taps and screenshots with no device:
  `./scripts/sim_test.sh`. See [docs/simulator.md](docs/simulator.md).
- Sync with a desktop, a probe in the simulator: `./scripts/sync_test.sh`.
  See [docs/sync.md](docs/sync.md). The Mac programs:
  [docs/mac-programs.md](docs/mac-programs.md).
- Decisions and offline findings: [docs/dev-journal.md](docs/dev-journal.md).
  Hardware observations: [docs/hardware-journal.md](docs/hardware-journal.md).
- Hardware assumptions and the flashing procedure:
  [docs/x4-pro-bringup.md](docs/x4-pro-bringup.md).
- Card apps, small apps kept on the microSD card as text files, and how to
  write one: [docs/card-apps.md](docs/card-apps.md).
- Why the device bar went, and the title row, the action bar, the home
  button and the floating bar that replaced it:
  [docs/without-the-device-bar.md](docs/without-the-device-bar.md).
- The power button, sleep and wake, and flashing a sleeping device:
  [docs/power.md](docs/power.md).
- The serial log, which never waits on the USB port, and the `log`
  command that measures it: [docs/serial-log.md](docs/serial-log.md).
- Drive, the card shown to a computer as a USB drive, by a firmware image
  of its own in `app1`: [docs/drive.md](docs/drive.md).
- Web pages fetched over the device's own Wi-Fi, and the Browser that
  reads them: [docs/web.md](docs/web.md), [docs/browser.md](docs/browser.md).
  Instapaper's token, the fetch that carries it, the JSON reader, and the
  unread list read in the Browser: [docs/instapaper.md](docs/instapaper.md).
- Licenses of bundled code: [THIRD_PARTY.md](THIRD_PARTY.md).

## Working in this repo

- The UI runs on Arduino's loop task, 16 KB of stack on the device
  (`SET_LOOP_TASK_STACK_SIZE` in `src/main.cpp`), which
  the host tests and the simulator cannot show. Each function's frame is
  the `entry a1, N` at its start, which `scripts/stack_frames.py` reads
  from the ELF's bytes (objdump's disassembly leaves thousands of
  functions blank, so do not count frames from it):
  `.pio-core/penv/bin/python scripts/stack_frames.py
  .pio-core/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump
  dist/firmware.elf --top 20` lists the largest, `--path loopTask` the
  deepest chain of calls it can follow, and `package.sh` holds the
  Reader's code, the picture code and the decoders' main steps to 1 KB a
  function and that chain to 12 KB.
- `./scripts/host_test.sh dist/screens` runs every host test (about 20 s
  on 12 cores) and writes the screens as PNGs; the UI tests run four times,
  with Classic, Thin, Compact and Block as the default font, the last
  three sets in `dist/screens/thin/`, `compact/` and `block/`. Sources
  compile once each, a job a core (`HOST_TEST_JOBS`), and the tests run
  side by side; each test's output is printed whole, a failing one marked
  `FAILED`, and its log stays in `.pio/host/logs/`. `--family NAME`
  (repeatable) runs only those fonts' UI passes, `--renders` only the
  tests that write screens. `.pio/host/test_ui [--family
  thin|compact|block] [out-dir]` reruns the UI tests alone. Most of a
  run's time is compiling; of the rest, writing the PNGs (uncompressed,
  under the sanitizers) is most of test_ui's 9 s a pass, and gray4's
  8-bit renders are 83% of the bytes.
- `./scripts/render_diff.sh <base-ref>` renders the screens at a commit
  (unpacked with `git archive` under `.pio/render-diff/`) and in the
  working tree, and writes `dist/render-diff/`: `report.txt` (changed,
  new and gone PNGs, each change's pixel count and box), and `before/`,
  `after/` and `diff/` with only the files that differ, ready to attach
  to a pull request. In a diff image changed pixels are red (darker) or
  blue (lighter) over the faded new render, boxed in orange. `--family
  thin` renders one font, `--glob 'ui-mono-memo*'` compares only some;
  byte-equal files are unchanged. `scripts/compare_renders.py BEFORE
  AFTER OUT` compares any two folders of renders. Both are Python's
  standard library only. `build.sh` (through `package.sh`) empties
  `dist/`, so a report there does not outlive the next build.
- The web fetch's TLS roots (`src/net/root_bundle_data.cpp`) are generated
  from `third_party/mozilla-ca/cacert.pem` by `scripts/make_root_bundle.py`
  (stdlib Python; `--check` is in `host_test.sh`). Do not use the Arduino
  core's `tools/gen_crt_bundle.py`: it writes a format ESP-IDF 5.5's
  `esp_crt_bundle` rejects. The vendored mbedTLS (`third_party/mbedtls`)
  has no X.509 or signatures, so code that needs them goes in a file the
  host tests do not build (`root_bundle_mbedtls.cpp`), its decisions in
  one they do (`root_bundle.cpp`). Host tests run from the repo root, so a
  fixture is read by its path from there (`test/host/fixtures/`). Code
  that needs a socket on the device goes behind an interface
  (`net::WebTransport`, `net::RadioFns`) with a model in `sim/` and a fake
  in the host test, so everything above the socket runs on the computer.
  A task made with `xTaskCreatePinnedToCore` gets
  its stack checked in `package.sh` by `stack_frames.py --path <its
  function>`; give the function a unique, non-anonymous name, since the
  check takes the first match.
- Work moved off the UI's loop follows the web fetch's shape: a pure C++
  object with an atomic state the App hands a job to and takes it back
  from (`WebService`, `CoverWork` in `src/ui/reader_covers.h`), a device
  file `*_esp32.cpp` that runs `work()` on a FreeRTOS task (built for
  PxOS by `+<*>`, kept out of WxOS by its own list), and a `sim/*.cpp`
  whose poll runs it in the main loop (in `scripts/sim_build.sh` twice);
  a host test calls `work()` itself between ticks (`tickCovers()` in
  `test_ui_reader_pictures.h`). Whatever the job calls must not build a
  table the first time it is used (a function-local `static` filled
  under a `made` flag): with two tasks that table can be read half built.
  `sim_test.sh` counts log lines by prefix (`'^ui: reader cover ' 1`), so
  a new line beside an old one takes a name the old prefix does not match
  (`ui: reader cover_job ...`).
- `CoverWork` runs the pictures in a book's text too
  (`CoverJob::Kind::Text`, `makeBookPicture()`): a host test runs them
  with `tickPictures()` (`test_ui_reader_text_pictures.h`), so a tick
  alone only hands one out. A job that reads a book the UI holds open
  takes the file's `book::ZipEntry` (`Book::fileEntry()`) and reads it
  through a `Source` of its own (`book::extractEntry()`), never the UI's
  `Book`. Code the tick runs on any screen reaches the Reader's data by
  `rd_`, not `reader()`, which is the Browser's page in the Browser.
- A new source file under `src/` is built for the device on its own
  (`build_src_filter = +<*>` in `platformio.ini`), but the host tests and
  the simulator list their files by hand: add it to `scripts/host_test.sh`
  (`UI`, or the test binaries that need it) and to `scripts/sim_build.sh`
  twice, in the compile loop and in the `UI` link list. The web's pages
  (`src/web/`) read HTML into the Reader's blocks with their own front end,
  not the EPUB parser's (`docs/web.md`).
- The board's calls (`src/power/board.h`) have two bodies: the device's
  in `src/power/board.cpp` and the simulator's in `sim/power_board.cpp`,
  so a new one needs both or the simulator does not link. ESP-IDF's
  headers are under `.pio-core/packages/framework-arduinoespressif32-libs/esp32s3/include/`,
  and the framework's sdkconfig, which this repo does not change, is
  `esp32s3/qio_opi/include/sdkconfig.h` beside it (the task watchdog,
  the core dump, mbedTLS's options). Arduino's own sources, such as the
  loop task that feeds the watchdog, are in
  `.pio-core/packages/framework-arduinoespressif32/cores/esp32/`.
  ESP-IDF's own sources (its mbedTLS port, its drivers) are not in the
  package, only its libraries: `framework-arduinoespressif32-libs/versions.txt`
  names the ESP-IDF tag they were built from (v5.5.5 today), so read the
  sources at that tag in espressif/esp-idf (a sparse, shallow clone of
  `components/<name>` is enough). `xtensa-esp32s3-elf-nm -A` on
  `esp32s3/lib/lib*.a` says what a prebuilt library exports.
- In a `sim/scenarios/*.txt` file a `;` splits steps even in a `#`
  comment, so a comment holding one fails with `sim: bad step`.
  A key press is `KEY:RIGHT` (or `LEFT`, `UP`, `DOWN`), not `RIGHT`
  alone. The simulator's card is a folder (`--card-dir`): put a book on
  it with `tools/books/make_sample_epub.py` (`--cover`, `--pictures`)
  and run one scenario by hand with `.pio/sim/x4sim --script-file
  sim/scenarios/NAME.txt --card-dir DIR --flash-dir DIR` from an empty
  folder, which gets its shots and log.
- A test that handles a secret uses an obvious placeholder (Instapaper's
  is `test-token-not-real`, its account `reader@example.test`) and lists
  it in `kOwnersWords` in `test_ui.cpp`, so any log line holding it fails
  the UI tests, with a `count ... 0` in `sim_test.sh` for the simulator's
  log. A web API is modelled in `sim/web_model.cpp` (its host also named
  in `ModelTransport::open()`), and in the host tests by
  `FakeTransport`, whose `requests` keep each request's bytes for a
  header to be checked. A tap that closes a menu or dialog refreshes
  full on every fifth close (`kFullRefreshEveryNthClose`), so a test
  that opens one through a menu checks for `!= Refresh::None`, not
  `Fast`.
- Instapaper's placeholder answers (the list, articles, a 400) are in
  `test/host/instapaper_answers.h`, shared by the host tests and the
  simulator's model. The Browser's fetch is taken by `main.cpp` with
  `App::takeWebFetch()` (a page) or `App::takeInstapaperFetch()` (the list
  or an article); a UI test takes it the same way and ends it with
  `webFetchEnded()` or `instapaperListEnded()`, writing the page to the
  `WebCard` first. `App::popupItemCount()` says how many items an open
  picker lists.
- The host UI tests are one binary built from `test/host/test_ui.cpp`,
  which includes the `test_ui_*.h` parts in order; a part that uses
  another's helpers (the Reader's `BookRig`) comes after it. Run one
  group with its environment variable, such as `PXOS_UI_READER=1
  .pio/host/test_ui`. Book and picture fixtures are made in the test from
  `epub_builder.h` and `picture_builder.h`, never checked in.
- A new app moves every launcher cell after its place A to Z. Host tests
  tap icons by name (`kAppX(AppId::Memos)`, `kTurnedAppX` turned), so only
  lists of names and counts change; scenarios tap by coordinates, and a
  `TAP` followed by `WAIT:^ui: press app=<Name>` shows which app it meant.
  A new screen goes in every `switch (screen_)` that lists screens
  (`describe()`, `pageCount()`, `actionBarShown()`, the title, menus, taps,
  drawing, restore), `kResumeScreens` in `resume.h`, and the sleep
  record's test in `test_power.cpp`.
- Dialogs take their width, place, frame and buttons from shared code
  (`chrome::dialogPlace()`, `dialogFrame()`, `dialogButton()`,
  `DialogBox::button()`; [docs/layout.md](docs/layout.md#dialogs)), so a
  change there moves every dialog. Host tests tap a dialog's parts where
  the app lays them out: `tapButton(r, i)` (0, the default, is the
  rightmost), `tapRow(r, i)`, `kDialogItemX()`/`kDialogItem()` for an open
  popup's item, and `tapDialog(r, x, y)` for a place in Set Time, Set Date
  or Event Time given in `app_layout.h`'s design coordinates.
  `renderBoth()` checks that any dialog open stands by the rule
  (`checkDialogPlace()`, through `App::overlayDialogRect()`). Scenarios tap
  by coordinates, so a dialog change means new `TAP` places: a temporary
  log line in `main.cpp`'s `ui: shown` path printing
  `App::overlayButtonAt()`, `overlayRowAt()` and `popupItemRect()` through
  `tapPoint()`/`screenPoint()` gives them, frame by frame (take it out
  before committing).
- Preferences' panels, their sections and every setting the search finds
  are tables in `src/ui/app_preferences.cpp` (`FormLine` per panel,
  `kPrefsSearch` for the search's names and other words); the first
  screen's rows and groups are `kPrefsEntries` and `kPrefsSections` in
  `app.cpp`. Host tests open a panel or page by name
  (`Rig::panel("Screen")`, `"Side Buttons"`), tap the open panel's
  control `i` as drawn with `tapCtl(r, i)` (`App::prefsControlAt()`), and
  page with `KEY:RIGHT` until a control is in the window. Scenarios tap by
  place: to get the places, a temporary test that opens each panel and
  prints `App::screenPoint()` of each `prefsControlAt()` rect and popup
  item (already the rect's centre: do not add half its height) gives them
  for every page; take it out before committing. The panel numbers in the
  sleep record and the app's state are `App::storedPrefsPanel()` (the
  panel plus 9), so a host test's `record.prefsPanel = 9 + n`. The App's
  action bar starts at y 738 upright (`App::actionBarTop()`); the host
  tests' `actionBarTop()` helper gives 726, the tighter bound.
- `./scripts/sim_test.sh` (about four minutes) runs the host tests into
  `dist/sim/host/` first, then the scripted cases in `sim/scenarios/`, and
  checks many simulator screenshots against the host renders byte for
  byte, and log lines by count. A changed screen or log line usually needs
  both a host test and a scenario or count in `sim_test.sh` updated.
  The host tests do not build `src/main.cpp` (the touch, `dev` and
  refresh lines are its), but the simulator runs it unchanged: put what
  such a line decides in an `App` method a host test can call (as
  `App::touchOnKeyboard()`), and check the line with a `count`.
  Do not run `build.sh` while it runs: `package.sh` empties `dist/`,
  `dist/sim/` with it, and the run fails part way.
- With `--flash-dir DIR --keep-nvs` the simulator keeps NVS in `DIR.nvs`,
  beside the folder, not in it, so a check that a flash folder is unchanged
  does not see a settings write. Copying `DIR.nvs` to `OTHER.nvs` and
  running on a missing `OTHER` gives a blank flash with the same settings
  (`wx-edges-2`). A scenario's tap places in a menu follow from
  `wx::Menu`'s geometry (the caret's tip, `kRowH`, `kTitleH`, `kStep`), so a
  change to the status line or the menu moves them: check the `wx: menu
  layer=` lines the scenarios wait on.
- The simulator shows the splash only with `--splash`, so every other
  scenario's refresh counts and first screen leave it out. While `setup()`
  runs, a scenario's steps run only when the firmware waits for an
  asynchronous refresh (`waitRefreshComplete()`), so a `SHOT` of the splash
  must follow the `splash start` line with no delay.
- The picture decoders (`third_party/jpegdec/`, `third_party/pngdec/`, with
  zlib) are built for the host tests and the simulator by
  `scripts/build_picture_codecs_host.sh` into
  `.pio/picture_codecs/libpxos_picture_codecs.a`, once, and again when a
  file of `src/picture/codec_*.cpp`, `codecs.h` or the vendored sources is
  newer; both scripts call it. The firmware compiles the two
  `codec_*.cpp` files, which include the decoders' sources whole, and
  PNGdec's zlib `.c` files through `build_src_filter`.
  `test/host/picture_builder.h` writes small JPEGs (baseline or
  progressive, gray or colour) and PNGs of every pixel type for tests, so
  no picture file is checked in. `make_sample_epub.py --cover` adds a
  drawn PNG cover to the sample book.
- A new byte in the settings record (`src/ui/settings.h`, a format
  bump) reaches further than the encoder: `test_settings_format` in
  `test_ui.cpp` indexes fields from the record's end (`kSettingsBytesV15 -
  N` and so on, so they stay put), and the simulator's scenarios and
  `sim_test.sh` wait for and count `settings saved bytes=NN` lines, WxOS's
  `wx: settings saved ... bytes=NN` too, since WxOS writes PxOS's record.
  `grep -rn 'bytes=5[0-9]' sim/scenarios scripts/sim_test.sh docs` finds
  them.
- A Preferences panel's height decides whether it pages: the Display
  panel, upright, had room for one more line (`formValueH()`) but not a
  stacked row (label over box, `formPitch()`), which ran 8 px past the
  window in Classic with no border, more with one. `prefsPages()` and the `page=1/1` the tests
  check say so.
- A file of `src/ui/` that WxOS uses goes in three lists: `env:x4pro-wx`'s
  `build_src_filter` in `platformio.ini`, `WX` in `scripts/host_test.sh`
  and `WX` in `scripts/sim_build.sh`.
- `ui::keyboard::KeyKind` (`src/ui/keyboard_keys.h`) is both shells':
  a kind added there needs a `case` in each of PxOS's switches over a
  key's kind that has no `default` (`App::pressKey()` and the key
  handlers in `app_tasks.cpp`, `app_datebook.cpp`, `app_categories.cpp`
  and `app_wifi.cpp`), or `-Werror` stops the build. PxOS's own `Hide`
  key is taken before them (`App::hideKey()`, from `tapArea()` and
  `tapMemoView()`), so those cases send it to `modeKey()`, which ignores
  it. The two dialogs typed into draw and hit-test the keyboard without it
  (`keyboard::draw()`'s and `keyHit()`'s `hide`, `App::kbHasHide()`).
- The launcher has no title row: `chrome::launcherBar()` floats at its
  top and its grid starts at `chrome::kLauncherTop` (y 56) in every font,
  so launcher code takes that, not `layout().titleH()`. Its cells share the
  area's width and its rows the height left over: place and hit-test them
  with `App::launcherCellOrigin()` and `launcherCellAt()`, not cell size
  times index (`test_ui.cpp`'s `kCell()`/`kRow()` upright and
  `kTurnedCell()`/`kTurnedRow()` turned mirror them). Its category pill's tap area
  (`chrome::launcherCategoryTap()`) is wider than the pill; the rest of
  the bar's band opens the menus. `App::wifiChanged()` refreshes the
  launcher only when the bar's Wi-Fi fan changes (`barWifiKey()` against
  the one last drawn), so a host test that changes `FakeWifi` should draw
  (`renderBoth()`) between changes it expects to refresh.
- A screen's command buttons sit on the action bar
  ([docs/layout.md](docs/layout.md#the-action-bar)): content, lists and
  scroll bars end at `App::actionBarTop()` (the bar's rule), not at
  `buttonsTop()`, and a screen gets the rule by being in
  `actionBarShown()`. `test_ui.cpp`'s `buttonsTop()` and `actionBarTop()`
  mirror them for the tests. The bar's buttons are drawn with
  `chrome::actionButton()` (Glance labels) and are `chrome::kActionButtonH`
  (44) tall in every font, so the rule is at y 738 upright in every font
  and a scenario taps a bar button at y 770; a dialog's or a page's own
  buttons stay `commandButton()`. A scroll bar's Down arrow is the 28 px
  above the rule: upright, keyboard closed, a scenario taps it at
  `466,712`; `KEY:RIGHT` (the right side button's Page down) is simpler.
- Anything that keeps a person's data in flash goes through
  `store::Files` (`src/store/files.h`), whose `append` and `replace` say
  whether it got there. Arduino's `File` cannot: its `close()` drops the
  error, and a full partition may give it nowhere else. `FLASH:full` in a
  scenario makes the simulator's flash full.
- A change to the settings record's size shows in the scenarios'
  `ui: settings saved bytes=N` lines and in `test_settings_format`.
  A byte added at the record's end moves every `kSettingsBytes - N`
  offset there by one (all but the CRC's `- 4`), and `fb[4]`'s format
  number.
- A time of day on screen goes through `clock.h`'s `formatTime()`,
  `formatShortTime()` or `formatHour()` with `App::timeFormat()`
  (Preferences > Date and Time's 12-hr or 24-hr, [docs/clock.md](docs/clock.md#12-or-24-hours));
  a log line passes its own form (`TimeFormat::TwelveHour`, or Datebook's
  `TwentyFourHour`) so the logs and the scenarios that wait on them do not
  follow the setting. Datebook's are `clockText()` and `clockSpanText()`
  in `app_datebook.cpp`. `test_ui_clock_format.h` tests both clocks and
  writes the `-24-hour` renders; the others are 12-hour, the default.
- A `Rig` made in a test points `gApp` at itself, and helpers such as
  `prefsCtl()`, `tapRow()` and `kPopupItem()` read `gApp`: after a Rig
  made in an inner block is gone, set `gApp = &r.app` again before using
  them on the outer one (AddressSanitizer reports a stack-use-after-scope
  otherwise).
- A WxOS scenario that writes the store runs on a flash folder PxOS
  formatted first (`x4sim`'s `ui-memo-persist-1` into `--flash-dir`):
  WxOS mounts a blank one without formatting it and writes nothing there.
  `QUIT` ends a run as a power cut does, with nothing saved, so wait on
  `wx: memo save ... why=pause` before the step that should find the text
  saved; PxOS's `SERIAL:memo list` then prints every memo's text
  (`wx-memo-type-1` and `-2`). The simulator's `esp_random()` counts from
  1, so WxOS's first new record in a folder PxOS seeded logs `ui: store
  id_collision` until it passes PxOS's ids; harmless.
- WxOS refreshes in the background (docs/wxos.md, "Refreshing in the
  background"): its log has `wx: refresh start n=N ...` when a refresh
  starts and `wx: refresh n=N mode=M ms=T` when the loop sees the panel
  free, 600 ms after a fast one in the simulator (596 and up to one 5 ms
  poll). A step timed from the second finds the panel free, as when every
  refresh blocked; one timed from the first lands during the refresh and
  is drawn ahead (`wx: drawn ahead`). A count of `^wx: refresh ` also
  matches the start lines; count `^wx: refresh n=`. The simulator's
  drawing takes no virtual time, so `draw_ms` and `ahead_ms` are 0 there:
  `./scripts/draw_bench.sh` times WxOS's memo with the keyboard on the
  host, and the device's log is the only measure of its drawing.
- In `test_wx`, a record's `body` is `store::Text` (a string on the
  store's own allocator), not `std::string`: build one from `data()` and
  `size()` to compare. `storedBody()` reads the memos back through a fresh
  `store::Collection` over the rig's `MemoryFiles`, as the next boot would;
  `files.appends` counts the saves that reached it and `failAt` cuts one
  off halfway.
- A Surface's pixels are laid out by its orientation (`setOrientation()`
  changes the size, not the pixels), and the glue presents a frame by the
  orientation the App's `draw()` left the surface in (`drawn.orientation`
  in `src/main.cpp`). A screen drawn upright while the App is turned (the
  sleep pictures and covers) must leave it upright; comparing raw tone
  buffers does not catch that, so `test_ui_sleep_screen.h` compares
  `presentMono()` frames.
- The simulator's display stand-in (`sim/include/EInkDisplay.h`) declares
  only the FreeInk calls the firmware makes; a new call from `main.cpp`
  (such as `grayscaleCapabilities()`) needs a stand-in there too, and the
  host tests do not build `main.cpp`, so only `sim_build.sh` finds it.
- A sleep picture from a source image (docs/wxos.md, "Sleep pictures"),
  WxOS's and PxOS's:
  `python3 -I scripts/sleep_picture.py SOURCE KEY --box X,Y,W --levels B,W`
  writes `src/picture/sleep/KEY.cpp` (the 48,000 bytes, deflated, with
  their length as `kPictureKeyBytes`) and `KEY.png` to look at; `--repack
  KEY` rewrites the `.cpp` from the `.png`, and `--check`, in
  `host_test.sh`, holds the two to the same pixels. The firmware inflates
  a picture with `book::inflate` as it draws it, so a binary that links the
  picture code links `src/book/inflate.cpp` too (WxOS's env and its host
  and simulator lists name it). Python's standard library only; a source that is not a PNG goes
  through macOS's `sips`. `--box` is the 3:5 crop as fractions of the
  source; `--levels` cleans the paper to white, which matters most for a
  print's tinted ground, and too high a black point loses a pen drawing's
  thin lines. Woodblock prints and pen drawings survive 1 bit; engravings'
  hatching turns to gray, then noise. `host_test.sh` and `sim_build.sh`
  build every `src/picture/sleep/*.cpp`; list the new array in
  `src/picture/sleep_pictures.cpp`, add its source to `SOURCES.md` beside it, and
  `test_wx` writes `wx-sleep-KEY.png`. The record of where each came from
  is that `SOURCES.md`, and each `.cpp` file's header holds its command.
- `git worktree add .wt/wt-NN -b <branch> origin/main` sets the new branch
  to track `origin/main`, so a bare `git push` from it refuses or, with
  `push.default=upstream`, aims at main: run `git branch --unset-upstream`
  and push with `git push -u origin <branch>`.
- Fonts are grids in `fonts/<set>/`; after editing one, run
  `./scripts/generate_fonts.sh` and commit the generated
  `src/ui/font_data*`. `./scripts/font_workbench.sh` serves a page on
  127.0.0.1 for trying kerning and glyph tweaks at the panel's pixels and
  saving them into the grids (docs/fonts.md, "The font workbench");
  drive it headlessly with `agent-browser` (`?font=compact/standard&
  pair=To&glyph=W&compare=1&zoom=2` opens it in a given state, and
  `window.workbench.pixels(text, font)` returns a line's 1:1 bits).
  The grids' kerning lines are not one sorted list: Compact's keep a
  sorted run, then a block for the hyphen and one for every letter
  before `j`. `python3 tools/fonts/draw_glyphs.py --set thin
  --preview out.png` draws a set at 4x ([docs/fonts.md](docs/fonts.md)).
  Compact's Standard and Bold (Compact v2, a 22 px line) are edited in
  their grids; `python3 tools/fonts/compact_v2.py` adds any glyph they lack
  (its drawings, the accent kit, Bold built from Standard) and
  `--redraw <chars>` rebuilds some in both. Classic's Standard and Bold
  (Classic v2) work the same way with `tools/fonts/classic_v2.py`, whose
  `--check` lists the bold glyphs whose openings narrowed, and Thin's
  with `tools/fonts/thin_v2.py`, which imports Classic's helpers (the two
  share their metrics, so the grids line up row for row); Classic's grid
  in the Fonts app is three pages, and a test or scenario that taps a
  glyph there taps by place. A wider Standard can push a sentence held to
  three lines (Sync's, at 348 px turned) to four: `test_sync_app` checks
  them (turned, Block may take a fourth line where Wi-Fi… is not shown).
  Block's grids are `fonts/block/standard.txt` and `bold.txt` only, spaced
  on both sides; `python3 tools/fonts/block.py` adds any glyph they lack,
  `--redraw <chars>` rebuilds some (only ones it draws) and
  `--redraw-bold` rebuilds the whole Bold from Standard, so a glyph
  edited by hand in Standard reaches Bold that way. Every font tool gives i
  and I narrower accents of their own (`I_ACCENTS`); `--redraw
  U+00EC,U+00ED,U+00EE,U+00EF,U+00CC,U+00CD,U+00CE,U+00CF` rebuilds them.
  Its "l" has a foot, so
  the tests check its stem on "I". Block's figures are proportional (Bold's
  set from Standard's side bearings in `block.py`), so a number that
  changes while on screen with something beside it is drawn with
  `Surface::textFigures` (the bar's clock, the launcher's time tab);
  `test_bar_clock_keeps_still` checks it. A new font of the collection is a fifth
  item in every Font popup: a test that taps a popup item by place passes
  the item count (`kDialogItem(row, chosen, item, count)`). A font is its
  Standard and Bold only (`fonts/<set>/standard.txt`, `bold.txt`); Large
  and Large Bold were dropped, and `draw_glyphs.py` now writes only the
  display digits (`tools/fonts/compact_hand.py`'s blocks are round 1's,
  kept for reference). An alert's question or exclamation mark is
  `chrome::alertMark`, drawn, not a glyph. The launcher's labels are always
  Compact (`kLauncherLabelFont` in `app.cpp`); its retired Font keeps its
  place in the `ap-launcher` record (`AppPref::retired`).
  Round 2's drafts are in `fonts/drafts/<name>/standard.txt` (Standard
  only, shown in the Fonts app, never in the collection) with the test
  card's glyphs in `fonts/drafts/test-card.txt`; the compiler's set list
  is `fontSets()` in `tools/fonts/fontc.cpp`, and a new set's
  `font_data_<set>.cpp` goes in the source lists of `host_test.sh`,
  `sim_build.sh` and `draw_bench.sh`. A grid may carry `kern U+XXXX
  U+YYYY n` lines and `spacing: both` ([docs/fonts.md](docs/fonts.md#kerning)).
  `./scripts/draw_bench.sh` times text with kerning on and off.
  Glance (`fonts/glance/glance.txt`, `fonts::kGlance`) is a font beside
  the collection, not in it: one style, a limited set, for Datebook's
  week bars; its grid is edited by hand. `Font::caps` and `Font::descent`
  come from each grid's header, for placing text by its capitals. The
  Drive image's `build_src_filter` in `platformio.ini` lists only the
  font files it uses, so a new set used by the app alone stays out of it.
  A test that taps a popup item by its place must allow for the list being
  kept 4 px below the screen's top when its chosen item is far down.
- A Latin letter a font lacks draws as its base letter with a mark under
  it, through `shownGlyph()` in `font.h`; the table is generated by
  `python3 tools/fonts/base_letters.py` into `src/ui/base_letters_data.h`,
  which only `gfx.cpp` includes, so no script's source list changes
  ([docs/fonts.md](docs/fonts.md#letters-the-fonts-lack)). Code that walks
  glyphs itself (`splash.cpp`, `icons.cpp`) gets the base letter from
  `drawnGlyph()` but draws no mark.
- Memos, Tasks, Preferences and the launcher lay out for their font's
  line ([docs/layout.md](docs/layout.md)): `LineLayout` in
  `src/ui/line_layout.h` (Classic's sizes scaled, `kTouchMin` under
  anything tapped), `App::layout()` and `App::titleRow()` for the screen
  shown. A test that taps by place takes it from the tests' font:
  `lay()`, `listRowY()`, `memoLineY()`, `prefsY()` and the Storage
  helpers in `test/host/test_ui.cpp`, `taskRowY()` in `test_ui_tasks.h`.
  At Compact's line lists and memos fit more a page (the long memo is two
  pages, not three), so a test of paging computes its page counts
  (`longMemoPages()`, `memosAt()`, `storagePages()`). Buttons, dialogs,
  popups and menus follow the line too (`buttonH()`, `chrome::DialogBox`,
  `popupItemH()`), so a test taps them where the App says they are:
  `tapLowerLeft(r, i)`, `tapButton(r, i)` (the open dialog's OK, Cancel…),
  `tapRow(r, i)` (its pickers, fields, list lines) and `tapMenu(r, k)`,
  from `App::lowerLeftButtonAt()`, `overlayButtonAt()`, `overlayRowAt()`
  and `menuItemRect()`; `kDialogItem()`, `kPopupItem()`, `popupItemAt()`
  and `lightItem()` ask the App last tapped (`gApp`) for the open popup's
  item. A tap's coordinates are upright (`App::tapPoint()`); `tapSeen()`
  takes the screen's as held (`App::screenPoint()`). A sim scenario
  needs the numbers themselves: print them from a host test with those
  accessors. While a screen draws and while a tap or key is taken,
  `fonts::kStandard` and `kBold` are the screen's font (`App::UseFont`,
  `screenFont()`); the keyboard and the floating bar switch back to the
  default font (the bar's labels are Compact). To prove a change leaves Classic as it was, run
  `./scripts/render_diff.sh main --family classic`.
- The fonts are a collection (`kFamilies` in `src/ui/fonts.cpp`,
  [docs/fonts.md](docs/fonts.md)): the default font (`Settings::fontFamily`,
  Preferences > Text) is what `fonts::kStandard` and the other styles in
  use draw; an app's own Font is an app preference whose choices are
  `fonts::kAppFontChoices` (System first; "Default" before, which
  settings.txt still loads), resolved with `fonts::appFont()` (Memos'
  `memosFont()`, Tasks' `tasksFont()`). A new choice list made of
  `kAppFontChoices` gets its popup drawn in each font by itself
  (`popupItemFonts()`). The launcher's Display Options is the
  `kLauncherPrefs` spec, opened by name from its Options menu.
- Screens lay out in the app area (`App::area()`, `App::areaRect()`), which
  the black border (Preferences > Screen > Black Border, [docs/display.md](docs/display.md))
  makes smaller on each side away from the bar, by that edge's width (0,
  4, 8 or 12 px, `Settings::border`); the edges are the device's, so turned
  `chrome::heldBorder()` says which width is on which side. Lay out for
  `area()`, not `kScreenW` or `chrome::kBarY`, and place an upright dialog's
  foot at `App::dialogFoot()`. A test that taps by place gets it from the
  App (`tapPoint()`, `screenPoint()`), which counts the border; the border
  tests are in `test/host/test_ui_border.h` (`withBorder()` is 8 px on
  every edge, `withBorder(Border{{top, bottom, left, right}})` any other).
  To see whether anything is drawn under the border, copy the tree
  elsewhere (`git archive HEAD | tar -x -C <dir>`), make
  `Settings::defaults()` 12 px on every edge, lift `drawScreen()`'s clip to
  the area and skip drawing the border, run `./scripts/host_test.sh
  --renders`, and look for dark pixels in the outer 12 px away from the bar;
  renders a test gives its own border show its width, not 12. Settings
  format changes show in `test_settings_format`'s byte offsets, which
  count back from the end.
- A test taps the Reader's book `k` of the page shown with `tapBook(r, k)`
  (`App::readerBookRect()`, `readerBookAt()`), and a Contents row with
  `readerRowY(k)` (`test/host/test_ui_reader.h`).
  `toneAt()` (`test_ui_border.h`) reads one pixel of a Gray4 render, for
  checking where a rule or divider is drawn. A book's page is full screen
  by default (no title row, no strip, [docs/reader.md](docs/reader.md#full-screen)):
  a test turns it with the side buttons (`Key::RightButton`) or a tap on
  the page, opens the menus with `readerMenu()` (a tap near the top first),
  and sets the Reader's Font or Full screen with `setReaderPref()`; a
  scenario's tap within 80 px of the foot shows the bars first, and one within
  60 px of a side turns a page (the side keys, on by default and never
  drawn; `openReaderApp()` turns them Off). Turned, a page is in two columns by
  default (Preferences… > Turned, the Reader's preference 9), so a turned
  test's `ui: reader layout` line ends `columns=2 column=360 gutter=40`;
  `setReaderPref(r, 9, 0)` makes it one column. A test turns a live Rig
  with the Rotation action on a button (`reader_turned_columns()` in
  `test_ui_reader_book.h`), since `App::turnTo()` is private. A preference whose choices
  change meaning gets a new spec version and an upgrade
  (`readerPrefsUpgrade()`), since a record stores each choice's index. The App's
  description ends ` bars=hidden` or ` bars=shown` on a full-screen page.
- The floating bar and the home button
  ([docs/launcher.md](docs/launcher.md#the-home-button-and-the-floating-bar)):
  the device's `Key::BottomButton` tap is Home and `App::holdHome()` (the
  firmware's 700 ms long press, `HOME_KEY_LONG_PRESS_MS`) opens
  `Overlay::FloatingBar`; its slots are `Control::FloatSlot1` to
  `FloatSlot6` and `Settings::floatSlots` how many show. `chrome.h` has its
  geometry (`floatingBarRect()`, `floatingBarSlotIn()`), and
  `App::floatingBarSlotAt(i)` gives a slot's rectangle while it is open.
  In a test, `r.holdHome()` opens it, `r.bar(ButtonAction::Menu)` opens it
  and taps the slot that has that action, `r.keyboardTap()` is
  `bar(Keyboard)`, `r.menuTap()` taps the title row (which opens and closes
  the menu), and `r.upKey()` and `r.downKey()` press the side button that
  pages up or down as the screen is held. Taps on the keyboard are
  `kKbShift` (80) lower than they were above the device bar. In a
  scenario, `HOME:800` holds the home button and the default slots'
  middles are at y 738, x 58, 149, 240, 331 and 422; a scenario's `;` in a
  comment ends the comment, so avoid it there. `dev press bottom-long` holds
  it over serial. `PXOS_TEST_WHERE=1` makes `Rig::at()` print what it
  wanted and what it got, and `MemoRig::show()` the boxes that differ.
- Preferences > Keyboard and Buttons > Side Buttons is `src/ui/app_buttons.cpp`: `App::buttonsLayout()`
  places every part, and draw, tap and the tests all read it. A test taps
  a part with `tapControl(r, Control::RightButton)` (or `FloatSlot3` on
  the Floating Bar page), `tapFloatSlots(r, 6)` and an action in the open
  list with `tapAction(r, ButtonAction::Home)` (the list holds the
  actions the control offers, in order), from `App::buttonsControlAt()`,
  `floatSlotsButtonAt()` and `popupItemRect()`. A sim scenario needs
  the numbers themselves: the quickest way is a throwaway host test that
  prints `tapPoint()` of those rects in the state the scenario reaches.
  The action list draws each icon with `chrome::actionIcon()`, the bar's
  own drawing, at the bar's size (about 50 x 44 px at most), so its tiles
  and rows have a size of their own, not the font's line.
- `stack_frames.py --path loopTask` can report a chain through a call that
  is not in the source: after the navigator, `drawFonts()` "calls"
  `Backups::ReadJob::run`, which objdump shows as a `call0` in
  `drawFonts()`'s bytes (most likely data or padding read as code; the
  windowed ABI calls with `call8`). Check a surprising jump against each
  function's own frame with `--top` before chasing it.
- The splash screen ([docs/power.md](docs/power.md#the-splash-screen)) is
  `src/ui/splash.cpp`, drawn into the panel's framebuffer before the App
  exists. The simulator shows it only with `--splash`, so scenarios start
  at the first screen (`ui: shown ... refresh=full n=1`) as before.
  `ui: splash` and `ui: first_screen` time a boot on the device.
- Adding a Preferences panel moves the index's names, and so the
  simulator's taps on them (`sim/scenarios/*.txt`, `TAP` before each
  `prefs panel=... from=index`) and the tests' panel picker taps
  (`pickPanel()`), which follow the index's order.
- Log with `serial_log::print()` (`src/log/serial_log.h`), not
  `Serial.printf()`: it never waits on the USB port, counts what it drops
  and times its writes ([docs/serial-log.md](docs/serial-log.md)).
  `test_serial_log` tests it; the board's sink is
  `power::board::serialWrite()` (`sim/power_board.cpp` in the simulator).
  `Serial.flush()` with the log's 0 ms timeout throws the pending text
  away, so drain with `power::board::flushLog()`. Its counters and mode
  live in `power::board::logRecord()` (RTC memory no boot sets), so they
  outlive a reset. Opening the port with DTR cleared while RTS is set
  resets the chip; keep DTR set ([docs/serial-log.md](docs/serial-log.md)).
  `.pio-core/penv/bin/python scripts/serial_command.py log "memo list"`
  opens it that way and prints the answers (`--grep`, `--until`; with no
  command it listens for `--wait` seconds). Its `--port loop://` echoes
  back with no device, and `--from-file LOG --boot-summary` reads a
  simulator log, which is how it is checked off the device.
- Drive ([docs/drive.md](docs/drive.md)) is two images from one tree:
  PxOS (env `x4pro`, `app0`) and the Drive image (env `x4pro-drive`,
  `app1`, `src/drive_image/`). `build.sh` builds both (and WxOS), `package.sh` checks
  the Drive image's size and its id at `0x120` (`drive::ImageIdBytes`)
  and puts it in `dist/drive/`, and `flash.sh` writes both and otadata.
  `x4pro` leaves out `src/drive_image/` and `src/drive/usb_drive.cpp`
  (TinyUSB): `nm dist/firmware.elf | grep -c tud_` must stay 0. The pure
  parts are host tested: `test_drive` (the session's rules, the handoff
  and result records, the image id, `drive::reportOf()`, the FAT clean
  mark over cards made in memory) and `test_ui_drive.h` in `test_ui` (the
  app, each refusal, the result screens, and the Drive image's screens,
  `ui-mono-drive-image-*.png`). The two images talk only through NVS
  namespace `drive`; a change to a record's bytes bumps
  `drive::kRecordFormat`. The simulator has no `app1`, so Share there
  refuses with `reason=no_image`. `drive last` (serial) prints the boot's
  result line again. To build the Drive image alone: `PLATFORMIO_CORE_DIR=...
  .venv/bin/pio run -e x4pro-drive` (as `build.sh` sets it in a worktree).
- Developer mode ([docs/developer-mode.md](docs/developer-mode.md)):
  Preferences > Developer > Dev Mode (settings format 11) lets
  `dev ...` serial commands tap, press, open apps, settle and send a
  screenshot. They are parsed in `src/dev/dev_command.*` (`test_dev`) and
  carried out in `devCommand()` in `src/main.cpp`, through the same input
  queue as touch; `dev open` and `dev home` are `src/ui/app_dev.cpp`.
  Coordinates are the screen's as held, the screenshot's frame, not the
  portrait frame `TAP` and `ui: tap` use. The simulator's `SERIAL:` steps
  take them (`sim/scenarios/ui-developer-mode.txt`). With a computer on
  the cable (`power::board::usbHost()`; the simulator's `USB:on|off` step
  or `--usb`) developer mode holds auto-sleep off (`power::DevSleepHold`,
  `test_power`). On the Mac,
  `.pio-core/penv/bin/python scripts/device.py [--out DIR] STEP...` or
  `--steps FILE` drives a device, and `--from-log LOG --out DIR` reads the
  screenshots out of a simulator log; `--out` must be outside the repo
  (screenshots carry the owner's records), so checks write to a `mktemp -d`
  folder. `python3 scripts/test_device.py` tests it offline.
- `./scripts/flash.sh --backup-dir DIR` updates a device already on the
  organizer's layout: build, check the device's partition table, back up
  the data partition to DIR (refused inside the repository), write both
  images and otadata, and summarize the boot's lines.
  `--dry-run` prints the commands without a device. Only with the device
  claimed: it resets the chip several times (each esptool step does).
  `--repartition` moves a device with the 2 MB app slots of before
  2026-12-09 to this layout, once, records kept
  ([docs/x4-pro-bringup.md](docs/x4-pro-bringup.md#from-2-mb-app-slots-to-3-mb-and-1-mb)).
- The flash layout is `partitions.csv`; `flash.sh`, `package.sh` (`want`,
  `APP_MAX`, `DRIVE_MAX`, the manifest), `sim/littlefs.cpp`, the probe
  build scripts' manifests and docs repeat its numbers. `flash.sh` and
  `package.sh` stop when they disagree with it. What `flash.sh` may write
  is checked by `scripts/flash_layout.py`. `scripts/test_flash.py` tests
  both with `dist/`'s images over a 16 MB file in esptool's place, cut off
  at every point (about 15 s; every build runs it), so change `flash.sh`
  with it, not with a device.
- `python3 tools/fonts/sample_text.py out.png thin classic` sets sample
  lines in each font from the grids, no build (`--scale 4`, `--sheet`,
  `--grid`, `--text`, `--check` for corner-only contacts and advances);
  `python3 tools/fonts/diagonal_audit.py [FONT]` scores how evenly each
  straight diagonal steps (`--tsv`, `--dump classic /`). Both read grids
  through `tools/fonts/grid_font.py`.
- Card apps ([docs/card-apps.md](docs/card-apps.md)): the app is
  `src/ui/app_cards.cpp` (the launcher, opening, what one keeps) and
  `src/ui/app_script.cpp` (its screen) over `src/ui/script_vm.*` (Lua).
  A function Lua calls can leave by `longjmp()`, so it must hold no C++
  object with a destructor, and what a script gives is read with the
  checked Lua calls, since a script can change a part after making it. The
  firmware compiles `third_party/lua/` itself, and the host tests and the
  simulator link it (`scripts/build_lua_host.sh`). Tests are in
  `test/host/test_ui_cards.h`: `AppsCard` is a model card, `CardRig` an App
  with one, and `settle()` runs the loop's passes that read it, one app a
  pass. `launcherApps_` holds PxOS's apps and the card's together, so a
  scenario that taps the launcher by place runs with no apps on its card.
  A new script limit or part goes in docs/card-apps.md.
- A card app's icon is icon.txt, 60 x 60 marks (`kIconSize` in `icons.h`),
  the box all of PxOS's own icons lie in: x 27 to 86 and y 17 to 76 of a
  launcher cell. The sample apps' were made by drawing with `Surface`'s own
  strokes and `checker*()` as `icons.cpp` does, at Mono, and writing out the
  pixels of that box, which is the surest way to get the built-in ones'
  edges and stipple; `ui-mono-cards-icons-x4.png` shows them enlarged over
  three of those. Where an icon is kept between boots is in
  docs/card-apps.md ("How it works").
- A wake from deep sleep into a card app
  ([docs/power.md](docs/power.md#back-to-a-card-app)): `App::reopenCardApp()`
  and `reopenRecords()` in `app_cards.cpp`. A host test wakes with
  `CardRig::woken(r, &store)` after `r.app.sleep(...)`, which checks that
  nothing is said; `test_records_deep_sleep` compares every screen with a
  light sleep's wake, pixel for pixel, so a new screen or place goes there.
  In the simulator the second run needs `--keep-nvs`, or it has neither the
  list of apps nor their places and wakes to the launcher. A step's
  `WAIT` sees only lines since the last `TAP`, `HOME` or `KEY`.
- Files ([docs/files.md](docs/files.md)) is `src/ui/app_files.cpp` and
  `files.*`; its tests, `test/host/test_ui_files.h`, run alone with
  `PXOS_UI_FILES=1 .pio/host/test_ui`. No name or path on the card goes in a
  log line: say how many, and how deep. The model card's `owner` is the
  owner's files, which `readFolder()` lists and nothing else finds.
  `test_sdmmc_card` compiles the device's own card driver,
  `src/storage/sdmmc_card.cpp`, over `test/host/esp/`, the little of Arduino,
  ESP-IDF and FatFs it uses; a new call there is a line or two in
  `esp_stub.h`. FatFs as Arduino ships it keeps a long name on the stack
  (`CONFIG_FATFS_LFN_STACK`), gives names in UTF-8, and has no exFAT.
- Scrolling by dragging near the right edge
  ([docs/scrolling.md](docs/scrolling.md)) is `src/ui/scroll_drag.h`, which
  has every number to tune at its top, and `src/ui/app_scroll.cpp`, over
  whatever screen `App::scrollBarShown()` says has a scroll bar. Its tests
  are `test/host/test_ui_scroll.h`, alone with `PXOS_UI_SCROLL=1
  .pio/host/test_ui`. A touch there does nothing until it lifts, so a test
  that taps through `App::tap()` itself must call `release()` (`Rig::tap()`
  does).
- A flick on a paged screen's content (`ContentFlick` and
  `classifyContent()` in `src/ui/flick.h`, the App's side at the end of
  `app_scroll.cpp`) covers the area from `scrollTop()` to `scrollBottom()`
  wherever `scrollDragHere()` holds, so on those screens every tap in the
  list, its rows and the buttons under it, is taken at its lift, not its
  press, and `App::scrollTouch()` is true until then. A tap kept still for
  `kContentRestMs` is taken before the lift: `App::move()` notices,
  `main.cpp`'s `followTouch()` queues an `Input::Rest`, and
  `App::restTap()` takes it, so it goes through the queue as a press does.
  Its tests are `content_flicks*()` in `test_ui_scroll.h`, and
  `sim/scenarios/ui-flick-content.txt`. Files' first row in a folder is
  the folder above, so `FilesRig::row(2)` is its second entry.
- What `Surface::clip()` gives is in drawing coordinates and what
  `setClip()` takes is in the screen's: putting a clip back adds the shift.
- A card app that is a list of records is `src/ui/card_fields.*` (what
  app.txt says, and a record as the app shows it) and
  `src/ui/app_records.cpp` (its screens). Its tests are
  `test/host/test_ui_records.h`, over the samples in `apps/`;
  `PXOS_UI_RECORDS=1 .pio/host/test_ui` runs them alone, in a few seconds.
  `RecordsRig` taps by the App's own places (`row()`, `field()`,
  `toggle()`, `item()`), and `at("contacts", 0)` is a record as its file on
  a computer reads. They go up by way of `App::records()`, which is null in
  an app that is a script. A screen added to `App::Screen` is counted in
  `resume.h` and in `test_power`'s bad record.
- A record type is a collection in `src/main.cpp` (its file
  `/store/<name>.db`), added to `cardCopy`, `backups` (with its
  `store::AppRules`: label, words, body limit, title, `normalise`),
  `quietCompaction` and `flushStore()`; the
  store, the card copy, snapshots, Import and Restore then need nothing
  else. Card apps' records are the exception: `CardRecords`
  (`src/store/card_records.h`, `test_card_records`) makes and adds a
  collection for each app that has any, by what is in flash. Datebook's events are done this way (`src/ui/datebook.h`,
  [docs/datebook.md](docs/datebook.md)), the record tested by
  `test_datebook` over memory files and the model card, without the UI.
  Each collection adds a file to every snapshot (`files_in rename/sd/pxos/backups`
  in `sim_test.sh`) and one to `ui: card eject ... flushed=N`
  (`ui-backups-1`); Preferences > Storage shows only the first
  `kStoreAppRows` apps' counts.
- The card's folder is `storage::kCardFolder` (`/pxos`). The folder
  builds before the rename used, `/x4-pro-organizer`, is renamed at the
  card check; files those builds wrote begin `x4-pro-organizer ` and are
  still read (`kOldLinePrefix`, `kOldSettingsFirstLine`). Hardware names
  (`x4pro-*` environments, `docs/x4-pro-bringup.md`) keep X4.
  `sim_test.sh` makes an old card from the card case's output for the
  `rename` case, so it runs after that case.
- Dark appearance ([docs/display.md](docs/display.md#appearance)): apps
  draw as in Light, the shared parts in `chrome.cpp` follow
  `chrome::dark()` (`ui::dark()` from `src/ui/dark.h`, which WxOS's menu
  reads too; the tab, dialog frames, list shadows, and Datebook's
  week and the Reader's covers), and `App::draw()` turns over what
  it drew, the whole screen since the device bar went, in one place
  (`App::darkRect()`). A new
  draw that paints over the last screen without clearing it, as the drag's
  wide bar and the Reader's line do, must turn its rectangle back to light
  first and over again after. Tests and renders are
  `test/host/test_ui_dark.h` (`darkAs()`, `ui-*-dark-*.png`), and the
  simulator's are `ui-appearance-1` and `-2`.
- A framed control's border is drawn in one place: `chrome::buttonBorder()`
  (`chrome.cpp`), which `commandButton()` and `fieldRow()` both call; a
  field typed into (`app_wifi.cpp`, `app_categories.cpp`) draws its own
  3 px frame. `grep -n strokeRoundRect src/ui/*.cpp` finds every other
  frame. `build.sh` empties `dist/`, so run `render_diff.sh` after the
  last build, not before.
- Preferences' panels are a form ([docs/layout.md](docs/layout.md#preferences-form))
  of two heights of row: a picker's or a framed field's is stacked (label
  over its box, `formTop()`, `formBoxTop()`), a value's or a toggle's is
  one line (`formValueRow()`, `toggleRow()`, at `formBlockTop(stacked,
  values)`, the rows above it counted by kind). The space between rows is
  `kFormRowGap` and `kFormLineH` in `app.cpp`, and again in `test_ui.cpp`.
  Dev Mode, Light and Wi-Fi are toggles (`App::Toggle`, `tapToggle()`),
  with no popup: a test taps a word where `App::prefsToggleWordAt(i, word)`
  says (control `i`, word 0 off, 1 on), or the label to flip it. A panel that mixes them (General's Battery, Wi-Fi's
  Network, Storage) places each row from the counts above it; the tests'
  model in `test_ui.cpp` (`formBlockTop()`, `storagePages()`,
  `generalPages()`) mirrors it and must change with it.
  A test taps a panel's control with `tapCtl(r, i)` (upright) or
  `tapSeenCtl(r, i)` (turned), which page the panel until control `i` is
  whole in its window and tap it where `App::prefsControlAt(i)` says
  (`prefsCtl(i)` is the point); a popup's item with `kPopupX()` and
  `kPopupItem()`, or `tapPoint(popupItemRect(k))`. Page counts come from
  the App's description (`pageOf()`, `toLastPage()`, `toFirstPage()`) or
  the form's model, not from fixed numbers. A sim scenario needs the
  numbers themselves: print `tapPoint(prefsControlAt(i))` from a throwaway
  host test. A panel's title picker (`PopupKind::PrefsPanel`) is tapped at
  the title row's right, `TAP:420,26` upright; its items are
  `prefsPickerItems_`, in the index's order.
- `test_prefs_survey` (`test/host/test_ui_prefs_survey.h`) renders every
  Preferences panel page by page, upright and turned, as
  `survey-<held>-<panel>-p<page>.png`. With `PXOS_UI_SURVEY=1` in the
  environment `test_ui` runs only it, so a layout change that breaks the
  tests' taps by place still renders: `PXOS_UI_SURVEY=1
  ./scripts/host_test.sh --renders --family classic --family compact
  dist/screens`. A run leaves old files in place, so count a panel's pages
  in an emptied folder. Moving a panel's rows moves the taps in
  `sim/scenarios/`; the Sync app's (`ui-sync-app-*.txt`) run only in
  `sync_test.sh`, not `sim_test.sh`.
- A popup opens with the chosen item over its row; its items are
  `popupItemH()` apart (60 px at Classic's line, 44 at Compact's).
- The launcher's icons draw in `IconStyle` (`src/ui/icons.h`), Picks
  (the shipped stippled icons) unless built with `-DX4_UI_STIPPLE_ICONS=0|1|2`
  (the old solid icons, round 1's A or B) from the stippled design rounds
  ([docs/launcher.md](docs/launcher.md#stippled-icons)); a host test sets it
  with `setIconStyle()` and puts it back after. The stipple is
  `Surface::checker*()`, phased by screen position. Enlarged renders of a
  small part are `Sheet::blitZoom()` in `test_ui.cpp` (nearest neighbour,
  cut to the panel's tones), so a checkerboard does not blur on a Mac's
  screen; `test_icon_stipple` writes the icons only in Classic's pass.
  `-DX4_UI_STIPPLE_SAMPLER=1` fills the launcher with Clock's fill
  variants (`stippleSampler()`, which a test may set); a build with a
  flag in `PLATFORMIO_BUILD_FLAGS` can go to its own
  `PLATFORMIO_BUILD_DIR` to check it compiles, but `package.sh` then
  calls the default build stale, so a build to flash runs `build.sh`
  with the flag and no other build dir. `nm -C` on the ELF shows
  `ui::gStippleSampler` as `D` (data, set) when the flag took.
- The launcher's icons are in A to Z order on All, four across upright
  and six turned, and a new app moves every icon after it. The host
  tests tap an app by its name (`kAppX(AppId::Memos)`, `kAppY()`, and
  `kTurnedAppX()`, `kTurnedAppY()`, in `test/host/test_ui.cpp`), but the
  scenarios tap places, which move: a log's `ui: press app=` line after a
  `ui: tap` says which taps those are. Now, upright: Books `TAP:57,132`,
  Files `297,247`, Fonts `411,247`, Memos `45,370`, Prefs `159,370`, Sync
  `291,378`, Tasks `405,378`, Timer `39,508`; turned, Fonts is the second
  of the second row, Memos the third, and Sync `TAP:232,402`. Books is
  `AppId::Reader` in code: the label changed, not the code's names.
  Adding an app touches `AppId` and `kApps` (`icons.h`),
  `App::Screen` (the sleep record stores it; `kResumeScreens` in
  `src/ui/resume.h`, which the compiler checks), the launcher's
  member seeds in `app.cpp`, and the source lists in
  `scripts/host_test.sh`, `sim_build.sh` and `draw_bench.sh`.
- Datebook ([docs/datebook.md](docs/datebook.md)): the screens are
  `src/ui/app_datebook.cpp`, the Day view's rows the pure `daySlots()` in
  `src/ui/datebook.h` (tested in `test_datebook_day_slots`), the UI tests
  `test/host/test_ui_datebook.h` over the design's placeholder week
  (`designEvents()`, Saturday 5 December 2026 as today, `onSaturday()`).
  A test taps a Day view row with `dayRowY(row, allDayRows)` from the
  slots `daySlots()` gives (rows are `tapH(44)` from `titleH() + px(5)`,
  4 px more after the all-day rule), and the foot with `tapLowerLeft(r,
  i)`: New, then the Day, Week and Month picture buttons (square,
  `buttonH()`, after New and `buttonGap()`; upright Classic centers 218 and
  272 for Week and Month at y 764). Datebook's buttons are on the action
  bar (`datebookButtonsTop()` is `buttonsTop()`); every view ends at the 1 px rule 8 px above them
  (`datebookRuleY()`, `buttonTopY(r) - 9` in the tests), and the Day
  view's scroll bar above it, so a test taps its arrows from
  `r.app.scrollStrip()`, not `kScrollDownY`. The Month view's day last
  shown is `chrome::lightStipple()`, drawn last over the cell's inside;
  `test_datebook_month_active_stipple` compares the month drawn with that
  day shown and with another, whose only difference must be the dots. Previous and next are `tapArrow(r, 0|1)`
  (44 px each at the title row's right: upright `TAP:414,26` and
  `458,26`). The Week view's grid is `weekPoint(r, col, minute, first,
  last, rows)`, its scale's hours `first` to `last` worked out as
  `weekGeom()` does (the design week runs 7:00 to 22:00) and `rows` the
  all-day strip's, which follow the week (its busiest day's all-day
  events, 0 to 3; the design week has 2, the default); `weekStripTop()`,
  `weekGridTop(rows)` and `weekGridBottom(r)` are the strip's and grid's
  edges, and a heading `weekHeading(r, col)`. The last column is wider
  (the remainder to the area's edge), so a test about widths uses the
  first columns. A timed bar sits 2 px in from its column's sides
  (`colW - 4` wide alone, 90% of that where events overlap, split into
  lanes 2 px apart where they start less than 18 px apart); the overlap
  order and lanes are `stackOverlaps(spans, 18)`, pure, in datebook.h (a
  test gives each span's `top`; with no second argument there are no
  lanes), and a bar's title lines
  `wrapWordsUnmarked()` in text_fit.h, tested in
  `test_datebook_week_titles_and_lanes`; the strip, the hours and the
  rules in `test_datebook_week_layout`. A pixel test reads a Mono render
  with `px.at(x, y)` after `r.app.draw(px, r.t)`; the week's
  WeekGeom is private, so tests work its numbers out themselves. Event Details' and Event Time's
  parts are `tapRow(r, i)` (Details: Date, Time, Note; Event Time: Start,
  End, hour or day, minutes or month, year, Up, Down, All day) and
  `tapButton(r, i)`. Event Time and Go to Date draw at Classic's sizes in
  every font, at the places in `src/ui/app_layout.h`, as Set Time does.
  The App loads the events (`ui: events loaded=...`); `main.cpp` no longer
  does.
- Books, the Reader in code ([docs/reader.md](docs/reader.md)): the book side is
  `src/book/` (inflate, ZIP, XML, EPUB, the card's books), tested by
  `test_book` with EPUBs built from strings in `test/host/epub_builder.h`;
  the pages are `src/ui/reader_layout.cpp` (`test_reader_layout`); the app
  is `src/ui/app_reader.cpp`, the library's covers
  `src/ui/app_reader_library.cpp`, what it keeps in flash
  `src/ui/reader_files.h`, and what is beside and over a page
  `src/ui/app_reader_bars.cpp` (`test_ui_reader.h`, whose books and card are
  a `ReaderCard` over the model card, and `test_ui_reader_book.h`; alone with
  `PXOS_UI_READER=1 .pio/host/test_ui`). Its source files are in the lists
  of `host_test.sh`, `sim_build.sh` and `draw_bench.sh`. The sim's
  `ui-reader` cases need a book on the model card: `sim_test.sh` makes one
  with `tools/books/make_sample_epub.py` and passes `--card-dir`. No book
  text that is not this project's own goes in tests or renders. Reading a
  card file at an offset is `CardDriver::readAt` (the model card counts
  them, `readAtCalls`). `./scripts/book_check.sh [--quiet-names]
  [--chapters] DIR-OR-FILE...` builds `tools/books/book_check.cpp` with
  the sanitizers into `.pio/host/book_check` and runs the book code and
  the layout over EPUB files on this computer, a line a book
  ([docs/reader.md](docs/reader.md#checking-real-books)).
- Sync with a desktop ([docs/sync.md](docs/sync.md)) is a probe: the
  firmware's side in `src/store/sync.*`, a Rust desktop in `desktop/`
  (a cargo workspace; Homebrew's rustup is at
  `/opt/homebrew/opt/rustup/bin` if `cargo` is not on PATH), and a shared
  suite in `sync-tests/`. `./scripts/sync_test.sh` (under a minute,
  most of it building) runs the Rust tests and every session script, with
  the simulator as the device. The serial commands `memo add|edit|delete|list`
  and `sync host:port` are how scripts drive the device without taps. A
  change to what either side sends shows in `sync-tests/formats/session-*.txt`,
  which both implementations' tests compare byte for byte.
  The two files depend on each other: after a deliberate change, edit
  `session-device.txt` by hand (or with `PXOS_WRITE_FORMATS=1` on
  `test_sync`), then `PXOS_WRITE_FORMATS=1 cargo test` in `desktop/`
  rewrites `session-desktop.txt` and `noise-session.txt`, and the host
  test must then pass unchanged. A new file in `src/store/` goes in three
  lists: `STORE` in `scripts/host_test.sh`, and both the compile loop and
  the link list in `scripts/sim_build.sh` (and `scripts/draw_bench.sh`).
- The Mac's own calendars ([docs/sync.md](docs/sync.md#outside-calendars)):
  `src/store/outside.*` on the device, `outside.rs` in the desktop,
  `OutsideCalendars.swift` and `EventKitSource.swift` on the Mac.
  `pxos-desktop --data DIR outside set FILE` stands in for EventKit in
  scripts (`sync-tests/outside/`); the Swift tests and renders use
  `FakeCalendarSource`. Never run anything that reads the Mac's real
  calendars headless: the first read needs the owner to answer macOS's
  prompt.
- Wi-Fi (`src/net/`) is only in the device build: the simulator links
  `sim/wifi_model.cpp` and `sim/sync_link.cpp` instead (listed in every
  runner's objects in `scripts/sim_build.sh`, since `sim.cpp` checks the
  radio at QUIT), and the host tests link neither. Never echo a serial
  line starting `wifi`: it may hold a password. `store compact` and the
  session step `device compact` force a compaction for the sync tests.
  A scenario's `#` comments must not hold `;`, which splits steps.
- Preferences > Wi-Fi ([docs/wifi.md](docs/wifi.md)): the panel is
  `src/ui/app_wifi.cpp` over the `ui::Wifi` interface (`src/ui/wifi.h`);
  the device's service and worker are `src/net/wifi_service.*` and
  `src/net/wifi_worker*`, the simulator's worker `sim/wifi_worker.cpp`.
  `test/host/test_wifi.cpp` tests the service with a fake radio;
  `test_wifi_panel` in `test_ui.cpp` the panel with a fake `ui::Wifi`.
  Scenarios type on the keyboard by tapping key centres: upright, the
  letter rows are at y 494, 556 and 618 and Space at 217,680 (QWERTY,
  `keyboard::keyHit`); Shift (41,618) capitalizes one letter. Keys typed
  anywhere log `ui: kb key=*`: no log line has the owner's own words
  ([docs/serial-log.md](docs/serial-log.md#what-is-not-in-it)), and
  `collect()` in `test_ui.cpp` fails a test whose line does. What a
  scenario typed is read back with `SERIAL:memo list`. A scenario's taps
  that follow each other without a WAIT need their own times (300, 600, 900…), since a
  step's time counts from the last WAIT; equal times can drop taps.
- The Sync app ([docs/sync-app.md](docs/sync-app.md)): the screen is
  `src/ui/app_sync.cpp`, the session `syncAppSession()` in `src/main.cpp`
  (on the main loop, with `net::setWaitHook()` reading taps while the
  radio waits), the lookup `net::findMacs()`. The simulator's model finds
  the Macs named by `--mac NAME=HOST:PORT`; `sync-tests/run_sync_app.py`
  (from `sync_test.sh`) runs `sim/scenarios/ui-sync-app-*.txt` against a
  real pxos-desktop and writes `dist/sync-app/`. The simulator's
  `InputManager::update()` also runs the script's due steps, so a scenario
  can WAIT, SHOT and TAP inside one long `loop()` (a session). A new app also moves the App > Category dialog's rows
  (`appCatRowTop` in `test_ui_launcher.h`).
- The sync version is `kSyncProtocolVersion` (`src/store/sync.h`) and
  `SYNC_VERSION` (`desktop/.../protocol.rs`); change both together, with
  the golden session files. Hello lines in `test_sync_secure.cpp`,
  `pairing_and_sealed_sessions.rs`, `shared_format_files.rs` and
  `pxos-desktop-c/check/check.c` say the version too, and
  `noise-session.txt` is rewritten from them (below). After a change to
  what the device sends, `PXOS_WRITE_FORMATS=1` on `test_sync` (from the
  repo's root) rewrites `session-device.txt`; `session-desktop.txt` is
  edited by hand, and the Rust test `the_shared_session` checks it.
- The whole device's backup (step 6 of a session, [docs/sync.md](docs/sync.md#the-backup))
  is a card snapshot's files made in memory (`snapshotFilesOf` in
  `src/store/backups.h`); the Mac checks them and keeps them in
  `backups/<store>/<received UTC>/` (`desktop/.../backups.rs`). Session scripts
  see it as `backup=` on the device's `ui: sync` line and the desktop's
  `session` line, and `pxos-desktop backups` lists what is kept; `sync
  device-cut=6` and `desktop-cut=6` cut a backup, and leave the memos
  synced. A restore from the Mac (step 7, [docs/sync.md](docs/sync.md#restore-from-the-mac))
  is `Backups::restoreFrom` on the device, applied in the session through
  `DeviceSyncOptions::restoreApply` (`syncRestoreApply` in `main.cpp`, which
  checks the battery and applies the settings through
  `App::applyRestoredSettings`); the Mac's choice is `restore.txt`
  (`backups.rs`). In session scripts, `desktop restore newest` chooses one,
  `sync restore[=settings]` has the device take whatever is offered (the
  serial command's `restore`), `battery=N` runs the simulator at N
  percent, `desktop-cut=7` cuts the transfer, and `expect restore` reads
  the device's `ui: sync restore result=` line. The desktop's answer names the library's
  version (the workspace `version` in `desktop/Cargo.toml`), so bumping
  it changes `sync-tests/formats/session-desktop.txt` too. The desktop's
  folder has its own format number (`FOLDER_FORMAT`), refused when it
  differs. In wire lines a category's `name=` is last and runs to the
  end of the line.
- Pairing and sealed sessions ([docs/sync.md](docs/sync.md#pairing-and-sealed-sessions)):
  the device's side is `src/store/sync_secure.*` (EC J-PAKE and Noise over
  mbedTLS), the desktop's `pairing.rs`, `secure.rs` and `jpake.rs` (snow,
  RustCrypto, and mbedTLS's J-PAKE through `jpake_shim.c`). Builds on this
  computer take mbedTLS from `third_party/mbedtls/` (3.6.6, the device's
  version): `scripts/build_mbedtls_host.sh` makes
  `.pio/mbedtls/libpxos_mbedtls.a` for `host_test.sh` and `sim_build.sh`,
  whose compiles get `-Ithird_party/mbedtls/include -Ithird_party/mbedtls
  -DMBEDTLS_CONFIG_FILE="pxos_mbedtls_config.h"`; `build.rs` compiles the
  same files for the Rust library; the firmware uses ESP-IDF's.
  mbedTLS 3.6's `constant_time.h` needs an `extern "C"` around it from
  C++. The device's GCM is ESP-IDF's hardware port, which refuses a
  null input or output even for zero bytes; `sync_secure.cpp`'s GCM
  wrappers refuse a null on a computer too, so pass a real buffer for an
  empty message (`kNoBytes`). `failSyncCryptoForTests()` makes them fail as
  the device would, for the `crypto` reason's tests. A module not in `pxos_mbedtls_config.h` is not built; add it there
  and to `update-vendored-mbedtls.sh`'s list. Every session pairs first:
  the simulator takes `--pair-code NNNNNN` (and `--keep-nvs` to keep the
  pairing between runs), the desktop `listen --pair-code NNNNNN`
  (without it, it reads the code from standard input); the serial `sync`
  command pairs only with the simulator's code, and `sync forget` forgets.
  `sync-tests/formats/noise-session.txt` is written by the Rust test
  `the_shared_noise_session`: after a deliberate change, `PXOS_WRITE_FORMATS=1
  cargo test -p pxos-desktop-sync --test pairing_and_sealed_sessions`.
  The Sync app scenarios tap Preferences' first screen by place (Screen at
  `TAP:200,275`, Wi-Fi at `TAP:200,187` upright); `run_sync_app.py` checks that the code never reaches the log.
- The desktop's folder is shared by two processes through
  `SharedStore` (`desktop/pxos-desktop-sync/src/shared_store.rs`): change
  it with `update`, never by saving a `DesktopStore` read earlier, or an
  edit from the other process is lost. The C interface is
  `desktop/pxos-desktop-c`, its header written by hand in `include/`:
  a new function goes in both. `desktop/pxos-desktop-c/check/check.sh`
  builds the static library and calls it from C and from Swift (needs
  `swift` and `xcodebuild`, else the Swift half is skipped); the
  XCFramework it makes in `desktop/swift-check/` is ignored by git.
- The Mac programs are the Swift package `desktop/mac/` ([docs/mac-programs.md](docs/mac-programs.md)).
  Run its scripts, not bare `swift`: `scripts/build-rust.sh` must first make
  `build/PxOSDesktopC.xcframework`, the binary target `Package.swift` names.
  `scripts/test.sh`, `scripts/e2e.sh` (the simulator's device syncing through the
  Swift core), `scripts/render.sh` (PNGs in `desktop/mac/build/renders/`, sample
  memos, no window) and `scripts/bundle.sh` (`build/PxOS Desktop.app`, launches
  nothing). Never launch the programs or open a window on this Mac: the owner works
  on it. In Swift the C interface's `PXOS_` codes import as `Int`, the functions
  return `Int32`. An offscreen render does not draw a list's selected row: the
  sidebar's is drawn by hand there (`drawsSidebarSelection`). A test's static that a
  `@Test(.enabled(if:))` reads must be `nonisolated` in a `@MainActor` suite.
  PxOS Sync's menu bar icon cannot be shown either: `render.sh` draws its states to
  `menu-bar-icon.png`, and `render-icon.sh` copies it to `desktop/mac/docs/`. The
  sync panel takes its switches as bindings, so renders pass constants and never touch
  `SMAppService`; `SyncModel(advertise: false, computerName:)` keeps renders and tests
  off the network and shows a placeholder name.
  Never change an `NSWindow` from SwiftUI's update or layout (an `NSViewRepresentable`'s
  `updateNSView` or `viewDidMoveToWindow`): SwiftUI owns the window's toolbar and
  title, and a fight over them ended PxOS Desktop on screen. The title bar is SwiftUI's
  (`standardTitleBar`, `standardTitleBarStyle`). `Tests/PxOSUITests/WindowLayoutTests`
  hosts each window's root as a scene does, in a window never shown, and fails if its
  toolbar is set more than once or removed; `render.sh` draws whole windows, title bar
  included (`*-window-*.png`).

### WxOS

WxOS, the second shell ([docs/wxos.md](docs/wxos.md)), is `src/wx/`: `shell.cpp`
(Home's cards, four a page, the launcher, Memos' and Tasks' lists, a memo
open to read and to type in, saved as it is typed with `saveIfDue()`
called from the glue's loop and `saveMemo()`, input), `menu.cpp` (the popover and its layers), `parts.cpp`
(the black status line, app line, an open record's two-line bar in
`recordLine()`, rows, scroll bar, a card's close box in `closeBox()`),
`dialog.cpp` (the dialog box, drawn with the menu's `menuBox()` and
`boxTitle()`), `keyboard.cpp` (the on-screen keyboard, docked at the area's foot, on PxOS's
layouts from `ui/keyboard_keys.h`, which PxOS's `ui/keyboard.h` shares),
`thumbnail.cpp` (a card's picture made smaller) and `wx_main.cpp`, its
firmware glue in place of `src/main.cpp`. It shares the store, storage,
power, the log, `src/picture/` (the sleep pictures in
`sleep_pictures.cpp`: three patterns drawn by code, and the art in
`sleep/`, made by `scripts/sleep_picture.py`; and the decoders PxOS's
Reader uses),
`ui/gfx`, `ui/marks` (the thin scroll bar and the light stipple, also PxOS's) and
`ui/memos`, `ui/tasks` and `store/categories` for the apps' data, and
`ui/text` (`wrapText()`) for a memo's lines; it never
includes `ui/app.h` or `ui/chrome.h`. `store/littlefs_files.h` holds the flash
files both glues mount, `ui/border.h` the black border both shells draw (PxOS's
chrome takes it from there), `ui/settings_nvs.h` where PxOS's settings record
sits in NVS, which both glues read and write through, `ui/splash.h` the
splash both show at a restart, given the shell's name, the border and
whether it is dark (docs/wxos.md, "The splash screen"), `ui/dark.h` dark
mode's drawing rule (PxOS's chrome takes `dark()` from there), and
`power/frontlight.h` the light set on the board, which both glues call.
- The glue's loop (`wx_main.cpp`, docs/wxos.md "Refreshing in the
  background") gives each contact to the shell as it is read, draws what
  changed with `drawFrame()` (ahead of the panel while it is busy) and
  starts a refresh with `refreshPanel()` once the panel is free; only the
  sleep screen blocks. Anything new that changes the screen outside a
  contact sets `changed` (or `full`) in `loop()` before the draw, and
  anything that must not run during a refresh waits for `busy` false, as
  `saveIfDue()` and sleep do.
- Layout: every WxOS screen draws in `wx::Area` (`parts.h`), the screen inside
  the black border, in the area's own coordinates. Parts along its right and
  bottom are `Area` functions (`textRight()`, `footRuleY()`, `rowsPerPage()`,
  ...), so with no border every number is the design's. `Shell::draw()` sets the
  surface's shift and clip to the area and draws the border last; a contact is
  moved into the area in `press()` and `release()`.

- Host tests and renders: `./scripts/host_test.sh dist/screens` runs `test_wx`
  with the rest and writes `wx-*.png` beside PxOS's; `.pio/host/test_wx dist/wx`
  reruns it alone (about a second). The fonts are fixed (`src/wx/type.h`), so the
  `--family` passes do not change WxOS's renders. `menu().layer(i)` is a
  reference into the menu's layers: it dangles once the menu closes or
  another layer opens (AddressSanitizer reports a heap-use-after-free), so
  a test copies what it needs of a layer (its box) before tapping on.
- Simulator: `./scripts/sim_build.sh` builds `.pio/sim/x4sim-wx`;
  `sim/scenarios/wx-shell.txt` is its case, which `sim_test.sh` runs into
  `dist/sim/wx/` and checks against `test_wx`'s `wx-seeded-*` renders byte for
  byte. Log lines start `wx: `; `wx: shown screen=...` is what to wait on.
  Places to tap are the shell's `cardRect(place)` and `closeBoxTap(place)`
  (Home's places 0 to 3 of the page shown; `homeCard()` says which card is
  at one), `favouriteRect()`, `launcherMark()`,
  `launcherCell()`, `launcherClose()`, `area().ellipsisTap()`,
  `area().recordBackTap()` and `recordEllipsisTap()` (an open memo's bar),
  `searchField()`, `searchRow()`, `keyboard().keyRect()`,
  `dialog().buttonRect()` (area coordinates; `test_simulator_battery`
  prints the OK button's screen place), and
  `Menu::rowRect()`, all in the area's coordinates (the screen's with no
  border). A scenario's steps are split at `;` as well as at newlines, a
  comment line's too, so a `;` in a comment makes a bad step and the run
  exits 2. `wx-sleep` (the power button), `wx-sleep-deep-1` and `-2`,
  `wx-memo` (a memo open, on a blank flash folder that must stay blank),
  `wx-memo-type-1` with PxOS's `wx-memo-type-2` (typing in a memo and a
  new one on a flash PxOS wrote, a power cut after a letter not saved, and
  PxOS reading the text back), `wx-fast-typing-1` with PxOS's
  `wx-fast-typing-2` ("hello world" typed faster than the panel refreshes,
  every key kept; also run by `x4sim-wx-blocking`, which keeps 3),
  `wx-search` (the keyboard and the launcher's search), `wx-battery-low-1`
  and `-2` (the alert at 10%, the battery's deep sleep at 3% and the wake
  refused, with `--battery` and `BATTERY:` steps),
  `wx-pxos-store` and `wx-store-tidy` (a flash PxOS wrote, which must come
  out byte for byte as it went in when WxOS changes no record, and whose
  cut-off rewrite WxOS's load tidies as PxOS's does), and `wx-edges-1` and `-2` with PxOS's
  `ui-border-from-wxos` (the border written into PxOS's settings record, run
  with `--keep-nvs`), `wx-sleep-picture-1` and `-2` (the sleep picture
  chosen, kept in WxOS's own namespace and read back), `wx-light-1` and `-2`
  with PxOS's `ui-light-dark-from-wxos` (the light and dark mode, in PxOS's
  record), and `wx-splash` and
  `wx-splash-edges` (run with `--splash`) are its other cases
  ([docs/simulator.md](docs/simulator.md)). Shuffle's pick depends on the
  simulator's `esp_random()`, so `sim_test.sh` reads it from the log (`wx:
  sleep_picture shown=KEY`) and compares the screen with `wx-sleep-KEY.png`.
  A row added to the device's menu moves the taps of every scenario that
  opens a row below it or a layer from one: `test_wx` prints the places
  the scenarios use (`test_device_menu`, `test_sleep_picture_menu`,
  `test_light_menu`, `test_dark_mode`), and a layer from a lower row
  starts lower, so its rows move by the same amount.
- Dark mode: `Shell::draw()` sets `ui::DarkDrawing` and turns over what it
  drew below the status line (docs/wxos.md, "Dark mode"). A part with a
  rule of its own for dark checks `ui::dark()` and draws as paper what
  must come out black (the menu's shadow, `menu.cpp`). `test_wx`'s
  `darkOf()` checks a dark screen against its light one pixel for pixel,
  the menus' shadows from `shadowMask()`.
- Device: `build.sh` builds `x4pro-wx` with PxOS and Drive, `package.sh` puts it
  in `dist/wx/` (same partition table, fits app0, loop stack chain under 12 KB),
  and `./scripts/flash.sh --wxos --backup-dir DIR` writes it to app0 in PxOS's
  place with PxOS's checks and backup; the same command without `--wxos` goes
  back. `scripts/test_flash.py` covers both ways. `env:x4pro` leaves `src/wx/` out.
- WxOS writes the data partition as PxOS does: `wx_main.cpp`'s store
  files are PxOS's `store::LittleFsStoreFiles`, so every save is PxOS's
  append, sync and check, a rewrite is PxOS's temp and rename, compaction
  runs at PxOS's moments (`store::QuietCompaction`: after the sleep screen,
  after a minute untouched) and `/store/sync.txt` is read at boot for the
  deletions a desktop has not had (docs/wxos.md, "The data partition"). It
  mounts the partition without formatting it, so a blank one stays blank
  and WxOS keeps the first run's placeholders in memory there; a scenario
  that types into the store runs on a flash PxOS wrote first
  (`ui-memo-persist-1`). It writes NVS, each setting only when it
  changes: the black border, the frontlight and dark mode into PxOS's
  settings record (`storeSettings()`, which replaces the one setting and
  writes the record back; docs/wxos.md, "Screen edges", "Light", "Dark
  mode"), and the sleep picture into WxOS's own namespace `wxos`, which
  PxOS never reads (`storeSleepPicture()`; docs/wxos.md, "Sleep"). Sleep is
  PxOS's `src/power/`, with the glue's own `sleepNow()`; what it takes and
  leaves is in docs/wxos.md, "Sleep". The light is set with
  `power::setLight()` (`src/power/frontlight.h`), as PxOS sets it, at boot,
  at a wake and after each change; the power button's 2 s hold toggles it
  (`Shell::toggleLight()`).

## Hardware

The Xteink X4 Pro is an ESP32-S3 device (16 MB flash, 8 MB PSRAM, 800x480
e-paper panel, GT911 touch). It is a different device from the ESP32-C3
Xteink X4. Firmware for the X4 does not run on the Pro.

## Status

Hello world and the portrait touch probe have run on one X4 Pro, with the
stock firmware retained in `app0` and the probe in `app1`. Two hardware touch
passes scored 5/5; the owner confirmed the layout and crosshair alignment.
The headless simulator runs the same application and rendering code, with
scripted tests and PNG screenshots. See the journals above for evidence and
limitations.

The v0.1 shell has run on the device. The v0.2 shell runs in the
simulator, in 1-bit and in 4-level gray, and builds as firmware; it has not
run on the device yet. The launcher shows which build is running, beside the
battery. Memos and its keyboard ran on the device in a first typing session
(2026-11-29), with refreshes in the background, which is now the default.
The microSD card check and Preferences > Storage run in the simulator and
build as firmware; they have not run on the device. Neither have the power
button, sleep and Auto-sleep ([docs/power.md](docs/power.md)): a press of
the power button sleeps, light first and deep after an hour, and a press
wakes it to where it was.

The record store, its card copy, and moving the old memo files into it
run in the simulator and the host tests and build as firmware; they have
not run on the device. Sync with a desktop over Wi-Fi, driven by serial
commands, builds as firmware and runs in the simulator over a socket on
the same computer; the radio has never been turned on on the device
([docs/sync.md](docs/sync.md#trying-it-on-the-device)).

The organizer's clock is the BM8563 clock chip's, read at boot, at every
wake and once a minute and written by Set Time and Set Date, and the
launcher's battery icon fills to the level the CW2017 gauge reads (only
read, never written), with a low-battery alert at 10% and a sleep at 3%
([docs/power.md](docs/power.md)). The frontlight has a Preferences >
Light panel, a Light action for any control, and a 2 s hold of the power
button that turns it on or off ([docs/light.md](docs/light.md)).
Preferences > Screen > Black Border can draw a black border along each of the screen's
edges, Off, 4, 8 or 12 px each, the interface laid out inside it ([docs/display.md](docs/display.md)). They
run in the simulator and the host tests and build as firmware; they have
not run on the device.

The firmware now has its own partition layout (`partitions.csv`): app
slots of 3 MB for PxOS and 1 MB for the Drive image, and an 11.83 MiB data
partition for the organizer's records, which it never formats unless every byte of it is erased. Moving
a device to it replaces the stock firmware; the procedure, with the backup
and the rollback, is "Moving to the organizer's layout" in
[docs/x4-pro-bringup.md](docs/x4-pro-bringup.md). It has not been done on
the device yet.

This is experimental bring-up firmware, not a finished organizer. Do not
assume another unit has the same partition layout or panel controller. Take
and verify a full backup before following any flashing procedure.

## License

This project's original code is under the MIT License, in [LICENSE](LICENSE).
Third-party components keep their own licenses. See
[THIRD_PARTY.md](THIRD_PARTY.md), which also says which notices a binary
distribution must carry.
