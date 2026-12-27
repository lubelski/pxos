#!/bin/sh
# Run the simulator's scripted cases and check them. Each case is a script in
# sim/scenarios/ whose WAIT steps are the assertions: a WAIT that never
# matches fails the run. Output goes to dist/sim/ (or the folder given as the
# argument):
#   *.png, *.log      the touch probe's cases (x4sim-probe)
#   mono/, gray4/     the organizer's cases in each render mode (x4sim, x4sim-gray)
#   blocking/,        the organizer built with blocking refreshes, or with
#   window/           windowed line refreshes (x4sim-blocking, x4sim-window)
#   wx/               WxOS's cases (x4sim-wx)
#   host/             the host tests' reference renders
# Screens that have a host-test counterpart must match it byte for byte.
# Headless: no window, no SDL. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=${1:-dist/sim}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

./scripts/sim_build.sh
./scripts/host_test.sh "$OUT/host" >"$OUT/host-tests.txt"

failures=0
# runin DIR BINARY NAME [x4sim options]: run a scenario in OUT/DIR.
runin() {
  dir=$1 bin=$2 name=$3
  shift 3
  mkdir -p "$OUT/$dir"
  if (cd "$OUT/$dir" && "$ROOT/.pio/sim/$bin" --script-file "$ROOT/sim/scenarios/$name.txt" "$@" \
        >"$name.log" 2>"$name.err"); then
    echo "pass  $dir/$name"
  else
    echo "FAIL  $dir/$name (exit $?)"
    sed 's/^/      /' "$OUT/$dir/$name.err"
    failures=$((failures + 1))
  fi
}
run() { runin . x4sim-probe "$@"; }  # the probe's cases, at the top of OUT
same() {  # same SIM_PNG HOST_PNG
  if cmp -s "$OUT/$1" "$OUT/host/$2"; then
    echo "pass  $1 = host $2"
  else
    echo "FAIL  $1 differs from host $2"
    failures=$((failures + 1))
  fi
}
count() {  # count FILE PATTERN EXPECTED
  n=$(grep -c -E "$2" "$OUT/$1" || true)
  if [ "$n" -eq "$3" ]; then
    echo "pass  $1 has $3 line(s) matching $2"
  else
    echo "FAIL  $1 has $n line(s) matching $2, expected $3"
    failures=$((failures + 1))
  fi
}

# expect NAME CODE MESSAGE SCRIPT [x4sim options]: the run must exit CODE and
# print a stderr line matching MESSAGE. Covers rejected input and the
# non-zero exits documented in sim/sim.cpp.
expect() {
  name=$1 code=$2 msg=$3 steps=$4
  shift 4
  set +e
  (cd "$OUT" && "$ROOT/.pio/sim/x4sim-probe" --script "$steps" "$@" >"cli-$name.log" 2>"cli-$name.err")
  got=$?
  set -e
  if [ "$got" -eq "$code" ] && grep -q -E "$msg" "$OUT/cli-$name.err"; then
    echo "pass  cli-$name exits $code"
  else
    echo "FAIL  cli-$name exited $got, expected $code with stderr matching $msg"
    sed 's/^/      /' "$OUT/cli-$name.err"
    failures=$((failures + 1))
  fi
}

run five-hits
run miss
run home-reset
run done-reset
run tap-during-refresh
run mirrored --touch-truth S--

same five-hits-0-start.png probe-0-start.png
same five-hits-2-two-hits.png probe-2-two-hits.png
same five-hits-5-done.png probe-5-done-ok.png
same home-reset-after-home.png probe-0-start.png
same mirrored-5-done.png probe-5-done-mirrored.png

# One full refresh per pass and one fast refresh per accepted tap, nothing else.
count five-hits.err 'quit full_refreshes=1 fast_refreshes=5$' 1
count home-reset.err 'quit full_refreshes=2 fast_refreshes=3$' 1
count done-reset.err 'quit full_refreshes=2 fast_refreshes=6$' 1
count tap-during-refresh.err 'quit full_refreshes=1 fast_refreshes=2$' 1
count tap-during-refresh.log '^probe: (tap|ignored) ' 3
count five-hits.log '^probe: boot board=xteink_x4_pro controller=6 promoted=1 panel=800x480 portrait=480x800$' 1
count five-hits.log '^probe: touch gt911_ack=0x5d sdk_map=S-Y .*matches_de19f15=1 ' 1

BOOT='0:WAIT:^probe: session n=1 why=boot'
expect tap-not-a-number 2 'bad TAP' '0:TAP:1x,2'
expect tap-negative 2 'bad TAP' '0:TAP:-1,5'
expect tap-u32-max 2 'TAP off the screen' '0:TAP:4294967295,5'
expect tap-past-u32 2 'bad TAP' '0:TAP:4294967296,5'
expect tap-hold-past-u32 2 'bad TAP' '0:TAP:5,5,99999999999999999999'
expect tap-x-off 2 'TAP off the screen' '0:TAP:480,0'
expect tap-y-off 2 'TAP off the screen' '0:TAP:0,800'
expect time-past-u32 2 'bad step' '99999999999999999999:QUIT'
expect home-not-a-number 2 'bad HOME' '0:HOME:+80'
expect max-ms-too-big 2 'bad --max-ms' '0:QUIT' --max-ms 2147483648
expect wait-timeout-not-a-number 2 'bad --wait-timeout-ms' '0:QUIT' --wait-timeout-ms 12a
expect due-overflow 2 'step 2 due time passes' "$BOOT;4294967295:QUIT"
expect release-overflow 2 'step 2 release time passes' "$BOOT;0:TAP:10,10,4294967295"
expect invalid-regex 2 'bad WAIT pattern' '0:WAIT:('
expect wait-timeout 1 'WAIT timed out' "$BOOT;0:WAIT:^never$" --wait-timeout-ms 1000
expect no-quit 3 'no QUIT before --max-ms' "$BOOT" --max-ms 5000
expect key-unknown 2 'bad KEY' '0:KEY:UP'
expect flick-three-numbers 2 'bad FLICK' '0:FLICK:1,2,3'
expect flick-y-off 2 'FLICK off the screen' '0:FLICK:1,2,3,800'
expect flick-zero-ms 2 'bad FLICK' '0:FLICK:1,2,3,4,0'
expect key-hold-not-a-number 2 'bad KEY' '0:KEY:LEFT,x'

# --- The organizer, in both render modes -------------------------------------

for mode in mono gray4; do
  bin=x4sim
  [ "$mode" = gray4 ] && bin=x4sim-gray
  runin $mode $bin ui-launcher
  runin $mode $bin ui-menu
  runin $mode $bin ui-keyboard
  runin $mode $bin ui-prefs
  runin $mode $bin ui-text
  runin $mode $bin ui-refresh
  runin $mode $bin ui-buttons
  runin $mode $bin ui-memo-edit
  runin $mode $bin ui-memo-new-delete
  runin $mode $bin ui-keyboard-options
  runin $mode $bin ui-full-refresh
  runin $mode $bin ui-turned
  runin $mode $bin ui-memo-prefs
  runin $mode $bin ui-tasks
  # Tasks' empty list is the host test's, byte for byte.
  same "$mode/tasks-empty.png" "ui-$mode-tasks-empty.png"
  runin $mode $bin ui-datebook
  # Datebook's empty Sunday is the host test's, byte for byte.
  same "$mode/datebook-empty.png" "ui-$mode-datebook-empty.png"
  runin $mode $bin ui-calc
  # Calc as it first opens is the host test's, byte for byte.
  same "$mode/calc.png" "ui-$mode-calc.png"
  runin $mode $bin ui-clock
  # Clock as it opens is the host test's 9:41 face, byte for byte.
  same "$mode/clock.png" "ui-$mode-clock.png"
  # Timer as it first opens is the host test's, byte for byte. Its full
  # case (ui-timer) runs in Mono, below.
  runin $mode $bin ui-timer-open
  same "$mode/timer.png" "ui-$mode-timer.png"
  # Fonts: its grid, é enlarged in Classic and in Compact, as the host
  # test draws them.
  runin $mode $bin ui-fonts
  same "$mode/fonts.png" "ui-$mode-fonts-characters.png"
  same "$mode/fonts-glyph.png" "ui-$mode-fonts-glyph.png"
  same "$mode/fonts-glyph-compact.png" "ui-$mode-fonts-glyph-compact.png"
  same "$mode/fonts-test-card-compact.png" "ui-$mode-fonts-test-card-compact.png"
  # Drive: the app, and Share refused, since the simulator has no Drive
  # image in app1 (docs/drive.md). Both are the host test's, byte for byte.
  runin $mode $bin ui-drive
  same "$mode/drive.png" "ui-$mode-drive.png"
  same "$mode/drive-refused.png" "ui-$mode-drive-refused-no_image.png"
  # The Reader (docs/reader.md): the sample book on the model card, then a
  # restart that opens it where it was left (NVS kept beside the flash).
  rm -rf "$OUT/$mode/reader-card" "$OUT/$mode/reader-flash" "$OUT/$mode/reader-flash.nvs"
  mkdir -p "$OUT/$mode/reader-card/pxos/books"
  python3 tools/books/make_sample_epub.py "$OUT/$mode/reader-card/pxos/books/the-keepers-year.epub"
  READER="--card-dir $OUT/$mode/reader-card --flash-dir $OUT/$mode/reader-flash --keep-nvs"
  # shellcheck disable=SC2086
  runin $mode $bin ui-reader $READER
  # shellcheck disable=SC2086
  runin $mode $bin ui-reader-restart $READER
  # The book's file is as it was: the Reader only reads.
  if python3 tools/books/make_sample_epub.py "$OUT/$mode/reader-sample.epub" &&
     cmp -s "$OUT/$mode/reader-sample.epub" "$OUT/$mode/reader-card/pxos/books/the-keepers-year.epub"; then
    echo "pass  $mode/reader-card's book unchanged"
  else
    echo "FAIL  $mode/reader-card's book changed"
    failures=$((failures + 1))
  fi
  count "$mode/ui-reader-restart.log" '^ui: reader list ' 1
  count "$mode/ui-reader.log" '^ui: reader chapter spine=[0-9]+/3 .* result=ok$' 7
  # The sample book has no cover: marked so, once, in the Reader's cache,
  # the one place on the card it writes.
  count "$mode/ui-reader.log" '^ui: reader cover book=[0-9a-f]{8} is=none ' 1
  count "$mode/ui-reader-restart.log" '^ui: reader cover ' 0
  # The library's covers: the sample book with its cover picture, made once
  # and kept on the card as a BMP.
  rm -rf "$OUT/$mode/covers-card" "$OUT/$mode/covers-flash"
  mkdir -p "$OUT/$mode/covers-card/pxos/books"
  python3 tools/books/make_sample_epub.py --cover "$OUT/$mode/covers-card/pxos/books/the-keepers-year.epub"
  runin $mode $bin ui-reader-covers --card-dir "$OUT/$mode/covers-card" --flash-dir "$OUT/$mode/covers-flash"
  count "$mode/ui-reader-covers.log" '^ui: reader cover ' 1
  if ls "$OUT/$mode/covers-card/pxos/cache/covers/"*-*x*.bmp >/dev/null 2>&1; then
    echo "pass  $mode/covers-card has the cover's picture in pxos/cache/covers"
  else
    echo "FAIL  $mode/covers-card has no cover picture in pxos/cache/covers"
    failures=$((failures + 1))
  fi
  # The sleep screen's Book cover: the same book, its cover at the panel's
  # size, made once before the sleep and kept beside the library's.
  rm -rf "$OUT/$mode/sleep-cover-card" "$OUT/$mode/sleep-cover-flash"
  mkdir -p "$OUT/$mode/sleep-cover-card/pxos/books"
  python3 tools/books/make_sample_epub.py --cover "$OUT/$mode/sleep-cover-card/pxos/books/the-keepers-year.epub"
  runin $mode $bin ui-sleep-book-cover --card-dir "$OUT/$mode/sleep-cover-card" --flash-dir "$OUT/$mode/sleep-cover-flash"
  count "$mode/ui-sleep-book-cover.log" '^ui: sleep_cover ' 1
  # The gray pass: the Mono build's alone, once; the gray build's sleep
  # screen is gray already. Its cover's 2-bit picture kept beside the 1-bit.
  if [ "$mode" = mono ]; then
    count "$mode/ui-sleep-book-cover.log" '^ui: sleep_gray mode=absolute base=separate planes_ms=[0-9]+ gray_ms=[0-9]+ cleanup_ms=[0-9]+$' 1
  else
    count "$mode/ui-sleep-book-cover.log" '^ui: sleep_gray ' 0
  fi
  if ls "$OUT/$mode/sleep-cover-card/pxos/cache/covers/"*-480x800-gray.bmp >/dev/null 2>&1; then
    echo "pass  $mode/sleep-cover-card has the sleep screen's gray cover in pxos/cache/covers"
  else
    echo "FAIL  $mode/sleep-cover-card has no gray sleep screen cover in pxos/cache/covers"
    failures=$((failures + 1))
  fi
  if ls "$OUT/$mode/sleep-cover-card/pxos/cache/covers/"*-480x800.bmp >/dev/null 2>&1; then
    echo "pass  $mode/sleep-cover-card has the sleep screen's cover in pxos/cache/covers"
  else
    echo "FAIL  $mode/sleep-cover-card has no sleep screen cover in pxos/cache/covers"
    failures=$((failures + 1))
  fi
  # Pictures in a book's text: the sample book with --pictures, the
  # harbour and the plate each made once at its box's size and kept on the
  # card; the harbour on the whole screen, gray in the Mono build's pass
  # alone (the gray build's screen is gray already), and back to the page
  # as it was, to the pixel.
  rm -rf "$OUT/$mode/pictures-card" "$OUT/$mode/pictures-flash"
  mkdir -p "$OUT/$mode/pictures-card/pxos/books"
  python3 tools/books/make_sample_epub.py --pictures "$OUT/$mode/pictures-card/pxos/books/the-keepers-year.epub"
  runin $mode $bin ui-reader-pictures --card-dir "$OUT/$mode/pictures-card" --flash-dir "$OUT/$mode/pictures-flash"
  count "$mode/ui-reader-pictures.log" '^ui: reader picture spine=[0-9]+ n=[0-9]+ page=[a-z]+ is=made ' 2
  # Each handed to the covers' worker once, and its page drawn once with it.
  count "$mode/ui-reader-pictures.log" '^ui: reader picture_job queued ' 2
  count "$mode/ui-reader-pictures.log" '^ui: reader picture_job (cancelled|stopped) ' 0
  count "$mode/ui-reader-pictures.log" '^ui: reader pictures drawn ' 2
  if [ "$mode" = mono ]; then
    count "$mode/ui-reader-pictures.log" '^ui: picture_gray mode=absolute base=separate planes_ms=[0-9]+ gray_ms=[0-9]+ cleanup_ms=[0-9]+$' 1
  else
    count "$mode/ui-reader-pictures.log" '^ui: picture_gray ' 0
  fi
  n=$(ls "$OUT/$mode/pictures-card/pxos/cache/pictures/" 2>/dev/null | grep -c -E '^[0-9a-f]{8}-[0-9a-f]{8}-[0-9]+x[0-9]+\.bmp$' || true)
  if [ "$n" -eq 2 ]; then
    echo "pass  $mode/pictures-card has the two pictures in pxos/cache/pictures"
  else
    echo "FAIL  $mode/pictures-card has $n pictures in pxos/cache/pictures, not 2"
    failures=$((failures + 1))
  fi
  if cmp -s "$OUT/$mode/reader-pictures.png" "$OUT/$mode/reader-pictures-back.png"; then
    echo "pass  $mode/reader-pictures-back.png = reader-pictures.png"
  else
    echo "FAIL  $mode/reader-pictures-back.png differs from reader-pictures.png"
    failures=$((failures + 1))
  fi
  # Screens whose state matches a host-test render exactly.
  for shot in launcher-page1 launcher-Main launcher-System launcher-Utilities launcher-picker app-category \
              launcher-Main-with-Fonts memos memo-long-page2 memos-menu-record \
              launcher-menu-app prefs-index prefs-date-time set-time prefs-text text-default-font-popup \
              launcher-menu-options launcher-display-options launcher-wide \
              prefs-floating-bar floating-bar-popup prefs-floating-bar-six prefs-floating-bar-four \
              memo-read memo-keyboard memo-keyboard-shift memo-new \
              prefs-keyboard lowercase-popup prefs-keyboard-on memo-keyboard-lowercase \
              memo-keyboard-lowercase-shift launcher-keyboard memos-keyboard \
              prefs-index-keyboard prefs-buttons-keyboard \
              memo-bar-full-refresh memos-menu-options memos-prefs \
              memos-prefs-font-popup memos-prefs-edited memos-compact memo-compact; do
    same "$mode/$shot.png" "ui-$mode-$shot.png"
  done
  # The Text panel in Thin, and the launcher in Thin, are the host tests'
  # (the Text panel's and the run in Thin's); Default brings back Classic's
  # panel.
  same "$mode/prefs-text-thin.png" "ui-$mode-prefs-text-other-font.png"
  same "$mode/launcher-thin.png" "thin/ui-$mode-launcher-page1.png"
  same "$mode/text-default-classic.png" "ui-$mode-prefs-text.png"
  # Full refresh redraws the screen as it was.
  same "$mode/memo-bar-full-refresh-after.png" "ui-$mode-memo-bar-full-refresh.png"
  # Turned, the simulator saves the screen as the reader holds it, 800 x 480,
  # and it equals the host test's turned render.
  for shot in turned-prefs-screen turned-launcher-page1 turned-launcher-Main turned-memos \
              launcher-floating-bar-turned; do
    same "$mode/$shot.png" "ui-$mode-$shot.png"
  done
done
# Files (docs/files.md), on a card of made-up names: looked round, slept in,
# taken out and put back; then the wake from a deep sleep in it, with the
# hidden files hidden again.
rm -rf "$OUT/files"
mkdir -p "$OUT/files/sd/Quixotic/Zephyrine"
printf 'Wobbegong.\n' > "$OUT/files/sd/Quixotic/Balderdash.txt"
printf 'Wobbegong.\n' > "$OUT/files/sd/Quixotic/Zephyrine/Flummery.epub"
printf 'Wobbegong.\n' > "$OUT/files/sd/Kerfuffle.jpg"
printf 'Wobbegong.\n' > "$OUT/files/sd/.Xanthic"
cp -R "$OUT/files/sd" "$OUT/files/was"
FILES="--card-dir $OUT/files/sd --flash-dir $OUT/files/flash --keep-nvs"
# shellcheck disable=SC2086
runin files x4sim ui-files $FILES --wait-timeout-ms 4000000 --max-ms 4000000
# shellcheck disable=SC2086
runin files x4sim ui-files-wake $FILES --slept-ms 7200000
same files/files-no-card.png ui-mono-files-no_card.png
# The card is as it was, but for the project's own folder. No name on it was
# logged, or kept in flash or NVS, or in what PxOS wrote on the card.
if diff -r -x pxos "$OUT/files/was" "$OUT/files/sd" >/dev/null; then
  echo "pass  files: the card unchanged"
else
  echo "FAIL  files: the card changed"
  failures=$((failures + 1))
fi
if grep -raliE 'quixotic|zephyrine|balderdash|wobbegong|flummery|kerfuffle|xanthic' \
   "$OUT"/files/*.log "$OUT"/files/*.err "$OUT"/files/flash* "$OUT/files/sd/pxos"; then
  echo "FAIL  files: a name on the card is in the files above"
  failures=$((failures + 1))
else
  echo "pass  files: no name off the screen"
fi
# Scrolling by dragging near the right edge (docs/scrolling.md), in a folder
# of eight pages: seven lifts, and two drags that something else ended.
rm -rf "$OUT/scroll"
mkdir -p "$OUT/scroll/sd/Flummery"
for i in $(seq 101 160); do printf 'Wobbegong.\n' > "$OUT/scroll/sd/Flummery/Balderdash $i.txt"; done
runin scroll x4sim ui-scroll --card-dir "$OUT/scroll/sd"
count scroll/ui-scroll.log '^ui: scroll end why=lift ' 7
count scroll/ui-scroll.log '^ui: scroll end why=(key|sleep) ' 2
count scroll/ui-scroll.log '^ui: scroll tap ' 1
count scroll/ui-scroll.log '^ui: shown .* overlay=none refresh=full .* drawn=bar ' 0
count scroll/ui-scroll.log 'Flummery|Balderdash' 0
# A flick anywhere on a paged list turns a page (docs/scrolling.md), in
# the same folder: three page turns, and a tap taken at its lift and one
# taken by keeping still.
runin flick x4sim ui-flick-content --card-dir "$OUT/scroll/sd"
count flick/ui-flick-content.log '^ui: page to=' 3
count flick/ui-flick-content.log '^ui: contact .* reason=flick$' 4
count flick/ui-flick-content.log '^ui: dialog open name=file_details$' 2
count flick/ui-flick-content.log 'Flummery|Balderdash' 0
# Preferences > Storage, once per model microSD card (x4sim --sd-card).
for card in fat32 none exfat read-fail write-fail; do
  runin storage-$card x4sim ui-storage --sd-card $card
  same storage-$card/storage.png ui-mono-storage-$card.png
  same storage-$card/storage-tested.png ui-mono-storage-$card-tested.png
done
runin storage-gray4 x4sim-gray ui-storage
same storage-gray4/storage.png ui-gray4-storage-fat32.png
same storage-gray4/storage-tested.png ui-gray4-storage-fat32-tested.png
# Cards that would hold boot up: the check gives up at its 2 s limit.
runin storage-stall x4sim ui-storage --sd-card stall
runin storage-slow-fat x4sim ui-storage --sd-card slow-fat
same storage-slow-fat/storage.png ui-mono-storage-slow-fat.png
# Restart in Preferences > Storage ends the run the way the device restarts.
runin mono x4sim ui-restart
same mono/restart-alert.png ui-mono-storage-restart-alert.png
# A data partition that is not blank and does not mount is left alone.
runin unreadable x4sim ui-storage-unreadable --flash-unreadable
same unreadable/unreadable-alert.png ui-mono-storage-unreadable-alert.png
runin blocking x4sim-blocking ui-tap-during-refresh
# These two are compared in Mono only: until the device bar went, Gray4's
# longer refreshes had moved its clock on to 9:42 by then.
same mono/memo-menu-record.png ui-mono-memo-menu-record.png
same mono/memo-delete-alert.png ui-mono-memo-delete-alert.png
# Memos survive a restart: two runs on one simulated flash partition, with
# Restart from Preferences between them.
rm -rf "$OUT/mono/flash"
runin mono x4sim ui-memo-persist-1 --flash-dir "$OUT/mono/flash"
runin persist x4sim ui-restart --flash-dir "$OUT/mono/flash"
runin mono x4sim ui-memo-persist-2 --flash-dir "$OUT/mono/flash"
# A flash with no room: no save gets there, and no memo goes.
runin mono x4sim ui-flash-full-1 --flash-dir "$OUT/mono/flash"
runin mono x4sim ui-flash-full-2 --flash-dir "$OUT/mono/flash"
same mono/memo-not-saved-home.png ui-mono-memo-not-saved-home.png
# Each app reopens where it was left: two NVS writes, one per app whose
# place changed, none when it was left as it was.
runin mono x4sim ui-reopen
count mono/ui-reopen.log '^ui: app state written ' 2
count mono/ui-reopen.log '^ui: app state save .* changed=0 ' 1
# Tasks: one task saved on Return, then on each of the tick and Details;
# the note once; the new task left empty is not saved. Tasks' preferences
# written once, its place not at all (left as it was).
count mono/ui-tasks.log '^ui: task saved id=0000000a ' 3
count mono/ui-tasks.log '^ui: task saved ' 3
count mono/ui-tasks.log '^ui: note saved id=0000000a bytes=4 ok=1$' 1
count mono/ui-tasks.log '^ui: app prefs saved app=tasks ' 1
count mono/ui-tasks.log '^ui: app state written app=tasks ' 0
count mono/ui-tasks.log '^ui: store save app=tasks ' 4
# Datebook: the event saved on Return and on Details' OK; the event store
# written for each; its place written once, on Home.
count mono/ui-datebook.log '^ui: event saved id=[0-9a-f]{8} ' 2
count mono/ui-datebook.log '^ui: store save app=events ' 2
count mono/ui-datebook.log '^ui: app state written app=datebook ' 1
# Calc: where it was left written once, on Home.
count mono/ui-calc.log '^ui: app state written app=calc key=as-calc bytes=38 ok=1$' 1
# Card apps: one found on the card at the first boot, Counter put there over
# serial, and what Counter kept in the store, the text copy and nowhere else.
rm -rf "$OUT/cards"
mkdir -p "$OUT/cards/sd/pxos/apps"
cp -R test/apps/bad-error "$OUT/cards/sd/pxos/apps/"
python3 scripts/card_apps_steps.py apps/counter |
  sed -e 's/^send /0:SERIAL:/' -e 's/^wait-line /0:WAIT:/' -e '/^0:WAIT:/s/ [0-9]*$//' > "$OUT/cards/counter-steps.txt"
sed -e "/^@COUNTER@\$/r $OUT/cards/counter-steps.txt" -e '/^@COUNTER@$/d' sim/scenarios/ui-card-apps.txt \
  > "$OUT/cards/steps.txt"
if (cd "$OUT/cards" && "$ROOT/.pio/sim/x4sim" --script-file steps.txt --flash-dir flash --card-dir sd >ui-card-apps.log 2>ui-card-apps.err); then
  echo "pass  cards/ui-card-apps"
else
  echo "FAIL  cards/ui-card-apps (exit $?)"
  sed 's/^/      /' "$OUT/cards/ui-card-apps.err"
  failures=$((failures + 1))
fi
same cards/cards-counter.png ui-mono-cards-counter.png
count cards/ui-card-apps.log '^ui: card state saved app=counter ' 2
count cards/ui-card-apps.log '^ui: category member new app=launcher member=card-' 2
if [ -z "$(ls "$OUT/cards/sd/pxos/apps")" ] && ! grep -rqai counter "$OUT/cards/flash/store/memos.db" "$OUT/cards/sd/pxos/memos"; then
  echo "pass  cards: both taken off, and nothing of theirs among the memos"
else
  echo "FAIL  cards: something of theirs left"
  failures=$((failures + 1))
fi
# Card apps' records (docs/card-apps.md, docs/storage.md): the first one
# Contacts ever has, saved and copied; then a boot with the app taken off
# the card, and one with the card out, which have it all the same.
rm -rf "$OUT/records"
mkdir -p "$OUT/records/sd/pxos/apps"
cp -R apps/contacts "$OUT/records/sd/pxos/apps/"
sed '/^@COUNTER@$/,$d' sim/scenarios/ui-card-apps.txt | cat - sim/scenarios/ui-card-records-1.txt > "$OUT/records/ui-card-records-1.txt"
for n in 2 3; do cp "sim/scenarios/ui-card-records-$n.txt" "$OUT/records/"; done
records() {  # records N [x4sim options]: run N, its log in records/
  n=$1
  shift
  if (cd "$OUT/records" && "$ROOT/.pio/sim/x4sim" --script-file "ui-card-records-$n.txt" --flash-dir flash --card-dir sd "$@" >"ui-card-records-$n.log" 2>err.txt); then
    echo "pass  records/ui-card-records-$n"
  else
    echo "FAIL  records/ui-card-records-$n (exit $?)"
    sed 's/^/      /' "$OUT/records/err.txt"
    failures=$((failures + 1))
  fi
}
records 1
same records/records-empty.png ui-mono-records-contacts-empty.png
count records/ui-card-records-1.log '^ui: store save app=card-contacts mode=rewrite why=new records=1 ' 1
rm -rf "$OUT/records/sd/pxos/apps"
records 2
records 3 --sd-card none
if grep -qx 'first: aj' "$OUT"/records/sd/pxos/card-contacts/*.txt &&
   grep -qx 'first: aj' "$OUT"/records/sd/pxos/backups/*/card-contacts.txt; then
  echo "pass  records: on the card and in a snapshot, the app gone"
else
  echo "FAIL  records: not on the card, or in no snapshot"
  failures=$((failures + 1))
fi
# A deep sleep in a card app: the wake is to what was being typed, in the one
# draw; with the card out, to the launcher; and a restart's first screen has
# the apps' icons.
rm -rf "$OUT/wake"
mkdir -p "$OUT/wake/sd/pxos"
cp -R apps "$OUT/wake/sd/pxos/apps"
sed -e '/^@COUNTER@$/,$d' -e 's/found=1\$/found=3$/' sim/scenarios/ui-card-apps.txt |
  cat - sim/scenarios/ui-card-wake-1.txt > "$OUT/wake/ui-card-wake-1.txt"
for n in 2 3 4; do cp "sim/scenarios/ui-card-wake-$n.txt" "$OUT/wake/"; done
cardwake() {  # cardwake N FLASH [x4sim options]: run N, its log in wake/
  n=$1
  flash=$2
  shift 2
  if (cd "$OUT/wake" && "$ROOT/.pio/sim/x4sim" --script-file "ui-card-wake-$n.txt" --flash-dir "$flash" --keep-nvs --card-dir sd "$@" >"ui-card-wake-$n.log" 2>err.txt); then
    echo "pass  wake/ui-card-wake-$n"
  else
    echo "FAIL  wake/ui-card-wake-$n (exit $?)"
    sed 's/^/      /' "$OUT/wake/err.txt"
    failures=$((failures + 1))
  fi
}
cardwake 1 flash --wait-timeout-ms 4000000 --max-ms 4000000
cp -R "$OUT/wake/flash" "$OUT/wake/flash-out"
for f in rtc-memory nvs; do cp "$OUT/wake/flash.$f" "$OUT/wake/flash-out.$f"; done
count wake/ui-card-wake-1.log '^ui: card icons saved bytes=1406 ok=1$' 1
cardwake 2 flash --splash --slept-ms 7200000
count wake/ui-card-wake-2.log '^ui: sd ' 1
count wake/ui-card-wake-2.log '^ui: shown ' 2
cardwake 3 flash-out --slept-ms 7200000 --sd-card none
count wake/ui-card-wake-3.log '^ui: shown ' 1
count wake/ui-card-wake-3.log '^ui: alert open' 0
cardwake 4 flash
same wake/icons-launcher.png ui-mono-cards-icons-launcher.png
count wake/ui-card-wake-4.log '^ui: shown ' 1
# Clock: one minute turned, one fast refresh for it, no full one.
count mono/ui-clock.log '^ui: clock minute ' 1
runin mono x4sim ui-timer --wait-timeout-ms 100000
# Timer: 24 blinks in its minute, then one for the serial timer before its
# OK; each the light on at full (it is off in Preferences), then off.
count mono/ui-timer.log '^ui: timer blink n=' 25
count mono/ui-timer.err ' light cool=511 warm=512 held=0$' 25
count mono/ui-timer.log '^ui: timer blink stop why=timeout blinks=24$' 1
count mono/ui-timer.log '^ui: timer dismissed why=ok ' 2
# Through light sleep: woken by the timer, a little early, and it goes off
# awake.
runin mono x4sim ui-timer-light-sleep --wait-timeout-ms 200000
count mono/ui-timer-light-sleep.log '^ui: timer sleep_arm stage=light left_ms=88585 wake_in_ms=85817$' 1
count mono/ui-timer-light-sleep.log '^ui: wake stage=light cause=timer ' 1
# Through deep sleep: armed after the hour of light sleep, beside the
# button; the next run is woken by it, reads the timer from as-timer (the
# simulator keeps NVS next to --flash-dir with --keep-nvs) and it goes off in the first
# refresh.
rm -rf "$OUT/timer-deep/flash" "$OUT/timer-deep/flash".*
runin timer-deep x4sim ui-timer-deep-sleep-1 --flash-dir "$OUT/timer-deep/flash" --keep-nvs --wait-timeout-ms 4000000 \
  --max-ms 4000000
count timer-deep/ui-timer-deep-sleep-1.err ' deep_sleep timer_wake_ms=93943 ' 1
count timer-deep/ui-timer-deep-sleep-1.log '^ui: timer sleep_arm stage=deep left_ms=96973 wake_in_ms=93943$' 1
runin timer-deep x4sim ui-timer-deep-sleep-2 --flash-dir "$OUT/timer-deep/flash" --keep-nvs --slept-ms 100000
count timer-deep/ui-timer-deep-sleep-2.log '^ui: wake stage=deep cause=timer ' 1
count mono/ui-clock.err 'quit full_refreshes=1 fast_refreshes=6 async_refreshes=7$' 1
# Typing fast while the panel refreshes, in the background and blocking.
runin mono x4sim ui-fast-typing
runin blocking x4sim-blocking ui-fast-typing
runin blocking x4sim-blocking ui-memo-edit
runin window x4sim-window ui-memo-edit
runin window x4sim-window ui-memo-prefs
# Turned, a line refresh is a band along the panel's own x axis.
runin mono x4sim ui-turned-typing
runin window x4sim-window ui-turned-typing

# A full refresh at boot, on leaving an app, and on every 5th closed menu,
# popup or dialog since the last full one; one fast refresh per other
# change; two for an app opened from its icon. Every one in the background.
count mono/ui-launcher.err 'quit full_refreshes=2 fast_refreshes=16 async_refreshes=18$' 1
count mono/ui-menu.err 'quit full_refreshes=2 fast_refreshes=16 async_refreshes=18$' 1
count mono/ui-keyboard.err 'quit full_refreshes=2 fast_refreshes=20 async_refreshes=22$' 1
count mono/ui-keyboard.log '^ui: kb key=hide$' 1
count mono/ui-keyboard.log '^ui: keyboard close why=hide_key$' 1
count mono/ui-prefs.err 'quit full_refreshes=2 fast_refreshes=17 async_refreshes=19$' 1
count mono/ui-text.err 'quit full_refreshes=3 fast_refreshes=14 async_refreshes=17$' 1
count mono/ui-refresh.err 'quit full_refreshes=3 fast_refreshes=17 async_refreshes=20$' 1
count mono/ui-buttons.err 'quit full_refreshes=3 fast_refreshes=26 async_refreshes=29$' 1
count mono/ui-memo-edit.err 'quit full_refreshes=1 fast_refreshes=25 async_refreshes=26$' 1
count mono/ui-memo-new-delete.err 'quit full_refreshes=2 fast_refreshes=29 async_refreshes=31$' 1
# Full refresh: at boot, on leaving Preferences, then once from the
# floating bar's Refresh and once from the left button, on the same screen.
count mono/ui-full-refresh.err 'quit full_refreshes=4 fast_refreshes=10 async_refreshes=14$' 1
# Turned: at boot, on choosing Right edge up, and on going home.
count mono/ui-turned.err 'quit full_refreshes=3 fast_refreshes=9 async_refreshes=12$' 1
# Gray4 shows each frame as a 1-bit base plus one 4-level pass.
count gray4/ui-launcher.err 'quit full_refreshes=2 fast_refreshes=16 gray_passes=18$' 1
count gray4/ui-prefs.err 'quit full_refreshes=2 fast_refreshes=17 gray_passes=19$' 1
count gray4/ui-refresh.err 'quit full_refreshes=3 fast_refreshes=17 gray_passes=20$' 1
# The simulator's build id is a fixed "sim".
count mono/ui-launcher.log '^ui: boot board=xteink_x4_pro controller=6 promoted=1 panel=800x480 render=mono settings=defaults build="sim"$' 1
count gray4/ui-launcher.log '^ui: boot .* render=gray4 settings=defaults build="sim"$' 1
# The launcher's category is written at each change: four Home steps and
# the picker's Main.
count mono/ui-launcher.log '^ui: app state written app=launcher key=as-launcher bytes=14 ok=1$' 5
# Three settings changes saved in ui-prefs, two in ui-text (Default font,
# Default), seven in ui-buttons, nothing elsewhere.
count mono/ui-prefs.log '^ui: settings saved bytes=53 ok=1$' 3
count mono/ui-text.log '^ui: settings saved bytes=53 ok=1$' 2
# The launcher's Display Options saved once, under its own key.
count mono/ui-text.log '^ui: app prefs saved app=launcher key=ap-launcher ' 1
count mono/ui-buttons.log '^ui: settings saved bytes=53 ok=1$' 7
count mono/ui-keyboard-options.log '^ui: settings saved bytes=53 ok=1$' 1
count mono/ui-menu.log '^ui: settings saved' 0
count mono/ui-refresh.log '^ui: settings saved' 0
# Full refresh on the floating bar and the left button: one change saved
# (the left button's), and one line for each time it was asked for.
count mono/ui-full-refresh.log '^ui: settings saved bytes=53 ok=1$' 1
count mono/ui-full-refresh.log '^ui: full refresh asked$' 2
# The floating bar: four slots after the count's change, its Keyboard
# slots each logged, and no hold taken as Home.
count mono/ui-buttons.log '^ui: floating_bar open slots=4$' 2
count mono/ui-buttons.log '^ui: floating_bar slot=[12] action="Keyboard"$' 2
count mono/ui-menu.log '^ui: key bottom action=' 1
# Reading saves nothing; each edit is one memo record written: Done after
# typing, and the floating bar's Keyboard after one more letter.
count mono/ui-launcher.log '^ui: memo saved' 0
count mono/ui-memo-edit.log '^ui: memo saved' 2
count mono/ui-memo-edit.log 'refresh=line ' 7
count blocking/ui-memo-edit.log '^ui: memo saved' 2
count blocking/ui-memo-edit.log 'refresh=line ' 7
# A line refresh draws only the line's band; nothing else does.
count mono/ui-memo-edit.log 'refresh=line .* drawn=line ' 7
count mono/ui-memo-edit.log 'drawn=line ' 7
# The windowed runner shows those seven as windowed refreshes, the rest fast.
count window/ui-memo-edit.err 'quit full_refreshes=1 fast_refreshes=18 window_refreshes=7 async_refreshes=19$' 1
count mono/ui-turned-typing.log 'refresh=line .*drawn=line ' 3
# The windowed refreshes of the text's band leave the glass as the fast
# refreshes of the whole screen do.
if cmp -s "$OUT/window/turned-typing.png" "$OUT/mono/turned-typing.png"; then
  echo "pass  window/turned-typing.png = mono/turned-typing.png"
else
  echo "FAIL  window/turned-typing.png differs from mono/turned-typing.png"
  failures=$((failures + 1))
fi
count window/ui-turned-typing.err ' window_refreshes=3 ' 1
# Fast typing: in the background every tap is kept, drawn while the panel
# is still busy; blocking, taps that start during a refresh are lost (8 of
# 11 here).
count mono/ui-fast-typing.log '^ui: memo saved id=0000000a index=10 bytes=11 ok=1$' 1
count mono/ui-fast-typing.log '^ui: memo id=0000000a .* text="hello world"$' 1
count mono/ui-fast-typing.log '^ui: kb key=' 11
count mono/ui-fast-typing.log '^ui: drawn ahead inputs=[0-9]+ refresh=line$' 11
count mono/ui-fast-typing.log '^ui: shown screen=memo:10/10 .*refresh=line .*drawn=line ' 4
count mono/ui-fast-typing.log '^ui: batch inputs=[0-9]+ refresh=line$' 3
count blocking/ui-fast-typing.log '^ui: kb key=' 3
count blocking/ui-fast-typing.log '^ui: memo saved id=0000000a index=10 bytes=3 ok=1$' 1
count blocking/ui-fast-typing.log '^ui: memo id=0000000a .* text="h d"$' 1
# A tap during a refresh is lost: 4 presses, 4 taps or ignores, 5 refreshes,
# and one menu, the first tap's.
count blocking/ui-tap-during-refresh.log '^ui: (tap|ignored) ' 4
count blocking/ui-tap-during-refresh.log '^ui: shown ' 5
count blocking/ui-tap-during-refresh.log '^ui: menu open ' 1
count blocking/ui-tap-during-refresh.err 'quit full_refreshes=1 fast_refreshes=4$' 1

# The card at boot, and Test card. A check that finds no usable card is
# made again by Test card, so those runs log two "ui: sd present" lines.
count mono/ui-launcher.log '^ui: sd present=1 mount=ok reason=none fs=FAT32 ' 1
count storage-fat32/ui-storage.log '^ui: sd present=1 mount=ok reason=none fs=FAT32 size_mb=30425 free_mb=29196 root_entries=3 mount_ms=273 card_mb=30436 attempts=1 err=0x0 gave_up=none$' 1
count storage-fat32/ui-storage.log '^ui: sd test pass=1 reason=none bytes=65536 write_ms=165 read_ms=55 write_kbps=387 read_kbps=1163$' 1
count storage-none/ui-storage.log '^ui: sd present=0 mount=fail reason=no_card fs=none .* attempts=4 err=0x0 gave_up=attempts$' 2
count storage-none/ui-storage.log '^ui: sd test pass=0 reason=no_card ' 1
count storage-exfat/ui-storage.log '^ui: sd present=1 mount=fail reason=exfat_unsupported fs=exFAT ' 2
count storage-exfat/ui-storage.log '^ui: sd test pass=0 reason=not_mounted ' 1
count storage-read-fail/ui-storage.log '^ui: sd present=1 mount=fail reason=read_failed .* attempts=4 err=0x107 gave_up=attempts$' 2
count storage-read-fail/ui-storage.log '^ui: sd test pass=0 reason=not_mounted ' 1
# A card that takes no writes: the boot check, then the card copy's check
# after its first failed write; Test card's check after its failed write,
# and the catch-up's after its first. Each copy stops at its second failure.
count storage-write-fail/ui-storage.log '^ui: sd present=1 mount=ok ' 4
count storage-write-fail/ui-storage.log '^ui: card catchup app=memos .* failed=2 pending=9 mounted=1 ' 2
count storage-write-fail/ui-storage.log '^ui: sd test pass=0 reason=write ' 1
# A run without Test card checks the card once, at boot.
count mono/ui-launcher.log '^ui: sd ' 1
# A card that never finishes initializing: one attempt, then the limit.
# Test card checks it again, under the same limit.
count storage-stall/ui-storage.log '^ui: sd present=0 mount=fail reason=no_card fs=none .* mount_ms=1701 .* attempts=1 err=0x107 gave_up=time$' 2
count storage-stall/ui-storage.log '^ui: sd test pass=0 reason=no_card ' 1
# A free-space count cut at the limit: mounted, size not read; Test card
# runs without the limit and passes.
count storage-slow-fat/ui-storage.log '^ui: sd present=1 mount=ok reason=none fs=FAT32 size_mb=0 free_mb=0 root_entries=-1 mount_ms=2000 .* gave_up=time$' 1
count storage-slow-fat/ui-storage.log '^ui: sd test pass=1 ' 1

# The data partition (partitions.csv). A fresh one is erased flash: read
# through, formatted, mounted. One that mounts is used as it is.
count mono/ui-launcher.log '^ui: storage blank_check blank=1 read_ok=1 scanned=12402688 size=12402688 first_data=0x0 ' 1
count mono/ui-launcher.log '^ui: storage formatted reason=blank$' 1
count mono/ui-launcher.log '^ui: storage mount=ok formatted=1 store_dir=1 total=12402688 used=[0-9]+ reason=formatted_blank partition=data offset=0x410000 size=0xbd4000$' 1
count mono/ui-launcher.log '^ui: flash app=app0 app_offset=0x10000$' 1
count mono/ui-memo-persist-2.log '^ui: storage blank_check' 0
count mono/ui-memo-persist-2.log '^ui: storage mount=ok formatted=0 store_dir=1 .* reason=none ' 1
# Not blank, does not mount: nothing formatted (x4sim would exit 5), the
# alert, memos in memory only.
count unreadable/ui-storage-unreadable.log '^ui: storage formatted' 0
count unreadable/ui-storage-unreadable.log '^ui: memo saved' 0
# Restart: the dialog's close is shown, then the device restarts (Restart… on
# Storage's second page, one page down).
count mono/ui-restart.log '^ui: restart$' 1
count mono/ui-restart.err 'restart full_refreshes=1 fast_refreshes=8 async_refreshes=9$' 1
count persist/ui-restart.err ' restart ' 1

# --- The power button, sleep and wake (docs/power.md) ------------------------

# A press sleeps and a press wakes, back to the same screen, in both render
# modes. The sleep screen is the host test's, and the launcher after the
# wake is its Main category, byte for byte.
for mode in mono gray4; do
  bin=x4sim
  [ "$mode" = gray4 ] && bin=x4sim-gray
  runin $mode $bin ui-sleep-launcher
  same "$mode/sleep-screen.png" "ui-$mode-sleep.png"
  same "$mode/after-wake.png" "ui-$mode-launcher-Main.png"
  runin $mode $bin ui-auto-sleep-picker --wait-timeout-ms 200000 --max-ms 1200000
  same "$mode/auto-sleep-picker.png" "ui-$mode-auto-sleep-picker.png"
done
count mono/ui-sleep-launcher.log '^ui: sleep cause=button press=long ' 0
count mono/ui-sleep-launcher.log '^ui: sleep cause=button press=short held_ms=80 stage=light ' 2
count mono/ui-sleep-launcher.log '^ui: sleep cause=button press=short held_ms=80 stage=light idle_ms=5 from="screen=launcher page=1/1 overlay=none category=1" battery=87 charging=0 clock_chip=2026-11-29T09:41:02 clock=2026-11-29T09:41:02 t=2430$' 1
count mono/ui-sleep-launcher.log '^ui: wake stage=light cause=button reset=none slept_ms=7000 slept_from=chip light_ms=5000 touch_ms=0 battery=87 clock_chip=2026-11-29T09:41:09 clock=2026-11-29T09:41:09 ms_to_screen=1615 t=10657$' 1
count mono/ui-sleep-launcher.log '^ui: wake stage=light cause=button reset=none .* ms_to_screen=1615 ' 2
# The last sleep and wake lines, printed again after the alive line: the
# same fields as the lines they repeat.
same_fields() {  # same_fields LOG ORIGINAL REPEATED: the last ORIGINAL line, as REPEATED, is in LOG
  want=$(grep "^ui: $2 " "$OUT/$1" | tail -n 1 | sed "s/^ui: $2 /ui: $3 /")
  if [ -n "$want" ] && grep -qxF "$want" "$OUT/$1"; then
    echo "pass  $1 repeats its last ui: $2 line as ui: $3"
  else
    echo "FAIL  $1 does not repeat its last ui: $2 line as ui: $3"
    failures=$((failures + 1))
  fi
}
same_fields mono/ui-sleep-launcher.log sleep last_sleep
same_fields mono/ui-sleep-launcher.log wake last_wake
# The wake press does not count as a press: three presses (the long one
# turned the light on), two sleeps. The light: on, held off through the
# sleep, on again at the wake.
count mono/ui-sleep-launcher.log '^ui: input power ' 3
count mono/ui-sleep-launcher.err ' light cool=184 warm=184 held=0$' 2
count mono/ui-sleep-launcher.err ' light cool=0 warm=0 held=1$' 2
count mono/ui-sleep-launcher.log '^ui: sleep cause=' 2
# Typing, then the power button: saved, the keyboard closed, the memo back.
runin mono x4sim ui-sleep-memo
same mono/memo-sleep-screen.png ui-mono-sleep.png
same mono/memo-after-wake.png ui-mono-memo-after-wake.png
count mono/ui-sleep-memo.log '^ui: memo saved id=0000000a index=10 bytes=4 ok=1$' 1
# Auto-sleep: 2 minutes after the last press (a side button at 100 s), not
# after boot.
runin mono x4sim ui-auto-sleep --wait-timeout-ms 200000
count mono/ui-auto-sleep.log '^ui: sleep cause=auto press=none held_ms=0 stage=light idle_ms=120000 .* t=220000$' 1
count mono/ui-auto-sleep.log '^ui: sleep ' 1
# The picker's 1 minute is acted on, and Never holds through 11 minutes.
count mono/ui-auto-sleep-picker.log '^ui: sleep cause=auto .* idle_ms=60000 ' 1
count mono/ui-auto-sleep-picker.log '^ui: sleep ' 1
count mono/ui-auto-sleep-picker.log '^ui: settings saved bytes=53 ok=1$' 2
# Charging holds auto-sleep off.
runin charging x4sim ui-auto-sleep-charging --charging
count charging/ui-auto-sleep-charging.log '^ui: charging=1 ' 1
count charging/ui-auto-sleep-charging.log '^ui: sleep ' 0
# No gauge and no clock chip: no battery line, the timer's time asleep.
runin nogauge x4sim ui-sleep-no-gauge --battery none --clock-chip none
same nogauge/sleep-screen-no-gauge.png ui-mono-sleep-no-battery.png
# Deep sleep after an hour of light sleep, then the boot it wakes to, two
# hours later: straight back to the memo, the clock moved on by the clock
# chip's three hours, and the card checked in the background once the
# screen is up (the boot's own check is skipped).
rm -rf "$OUT/deep/flash" "$OUT/deep/flash.rtc-memory"
runin deep x4sim ui-sleep-deep-1 --flash-dir "$OUT/deep/flash" --wait-timeout-ms 4000000 --max-ms 4000000
count deep/ui-sleep-deep-1.err 'deep_sleep full_refreshes=2 fast_refreshes=7 async_refreshes=8$' 1
count deep/ui-sleep-deep-1.log '^ui: sleep stage=deep after_ms=3600000 wake=timer ' 1
# A copy of the flash and its sleep record, the record damaged: one byte too
# many. The wake from it is not a restart either, so no splash.
rm -rf "$OUT/deep/bad" "$OUT/deep/bad.rtc-memory"
cp -R "$OUT/deep/flash" "$OUT/deep/bad"
{ cat "$OUT/deep/flash.rtc-memory"; printf 'x'; } >"$OUT/deep/bad.rtc-memory"
runin deep x4sim ui-splash-bad-record --splash --flash-dir "$OUT/deep/bad" --slept-ms 7200000
count deep/ui-splash-bad-record.log '^ui: splash ' 0
count deep/ui-splash-bad-record.err 'quit full_refreshes=1 fast_refreshes=0 async_refreshes=1$' 1
runin deep x4sim ui-sleep-deep-2 --splash --flash-dir "$OUT/deep/flash" --slept-ms 7200000
count deep/ui-sleep-deep-2.log '^ui: splash ' 0
count deep/ui-sleep-deep-2.log '^ui: power reset=deepsleep resumed=1 ' 1
count deep/ui-sleep-deep-2.log '^ui: sd ' 1
count deep/ui-sleep-deep-2.log '^ui: card catchup app=memos records=10 ok=0 written=10 ' 1
count deep/ui-sleep-deep-2.log '^ui: restore screen=memo:10/10 page=1/1 overlay=none kb=off$' 1
count deep/ui-sleep-deep-2.log '^ui: wake stage=deep cause=button reset=deepsleep slept_ms=10802000 slept_from=chip battery=87 clock_chip=2026-11-29T12:41:07 clock=2026-11-29T12:41:07 ms_to_screen=1615 t=1615$' 1
# The sleep's line from part 1 is kept through deep sleep and printed again
# after the wake. A power-on boot has none to print.
count deep/ui-sleep-deep-1.log '^ui: last_' 0
want=$(grep '^ui: sleep cause=' "$OUT/deep/ui-sleep-deep-1.log" | sed 's/^ui: sleep /ui: last_sleep /')
if [ -n "$want" ] && grep -qxF "$want" "$OUT/deep/ui-sleep-deep-2.log"; then
  echo "pass  deep/ui-sleep-deep-2.log repeats part 1's sleep line as ui: last_sleep"
else
  echo "FAIL  deep/ui-sleep-deep-2.log does not repeat part 1's sleep line as ui: last_sleep"
  failures=$((failures + 1))
fi
same_fields deep/ui-sleep-deep-2.log wake last_wake
# The RTC memory is cleared once read: the next boot is an ordinary one.
if [ -e "$OUT/deep/flash.rtc-memory" ]; then
  echo "FAIL  deep/flash.rtc-memory is still there after the wake"
  failures=$((failures + 1))
else
  echo "pass  deep/flash.rtc-memory cleared by the wake"
fi
expect power-not-a-number 2 'bad POWER' '0:POWER:x'
expect card-not-in-or-out 2 'bad CARD' '0:CARD:sideways'
expect battery-out-of-range 2 'bad --battery' '0:QUIT' --battery 101
expect battery-step-out-of-range 2 'bad BATTERY' '0:BATTERY:101'
expect charging-step-not-on-or-off 2 'bad CHARGING' '0:CHARGING:yes'
expect clock-chip-unknown 2 'takes none or unset' '0:QUIT' --clock-chip broken

# --- The clock chip and the battery (docs/power.md) --------------------------

# The boot reads the clock chip: the simulator's starts at 9:41:00, the
# design's time, so every screen above matches its host render. Without a
# chip, the time last set.
count mono/ui-launcher.log '^ui: clock boot read=good chip=2026-11-29T09:41:00 clock=2026-11-29T09:41:00 source=chip$' 1
count nogauge/ui-sleep-no-gauge.log '^ui: clock boot read=no_answer chip=none clock=2026-11-29T09:41:00 source=settings$' 1
count nogauge/ui-sleep-no-gauge.log '^ui: gauge answered=0$' 1
count mono/ui-launcher.log '^ui: gauge answered=1 version=0x0d mode=0x00 config=0x80 update_flag=1 soc=87 vcell_mv=[0-9]+ has_profile=1 profile_nonzero=80 ' 1
count mono/ui-launcher.log '^ui: battery percent=87 source=gauge soc=87 mv=[0-9]+ volt_percent=87 charging=0 why=boot ' 1
# Set Time writes the chip, and the minute's re-read then finds no
# difference worth a line.
# The clock's 12-hr or 24-hr (Preferences > Date and Time): chosen, saved, and
# kept through a restart; the tap on the one already chosen changes nothing.
rm -rf "$OUT/clock-format"
runin clock-format x4sim ui-clock-format-1 --flash-dir "$OUT/clock-format/flash" --keep-nvs
runin clock-format x4sim ui-clock-format-2 --flash-dir "$OUT/clock-format/flash" --keep-nvs
count clock-format/ui-clock-format-2.log '^ui: toggle name=clock' 1
# The appearance (Preferences > Screen): Dark chosen, shown with a full
# refresh, saved, and kept through a restart, where the first screen is
# dark; each is the host test's render, byte for byte. Light goes back.
rm -rf "$OUT/appearance"
runin appearance x4sim ui-appearance-1 --flash-dir "$OUT/appearance/flash" --keep-nvs
runin appearance x4sim ui-appearance-2 --flash-dir "$OUT/appearance/flash" --keep-nvs
same appearance/dark-prefs-screen.png ui-mono-dark-prefs-screen.png
same appearance/dark-launcher.png ui-mono-dark-launcher.png
same appearance/dark-launcher-boot.png ui-mono-dark-launcher.png
count appearance/ui-appearance-2.log '^ui: toggle name=appearance' 1
runin mono x4sim ui-clock-set
count mono/ui-clock-set.log '^ui: clock chip_write ok=1 ' 1
count mono/ui-clock-set.log '^ui: clock sync' 0
# A chip without a good time: the first start asks for the time and the
# date, then writes it; the next boot takes it from the chip.
rm -rf "$OUT/clock/flash" "$OUT/clock/flash.clock-chip"
runin clock x4sim ui-clock-unset-1 --clock-chip unset --flash-dir "$OUT/clock/flash"
runin clock x4sim ui-clock-unset-2 --clock-chip unset --flash-dir "$OUT/clock/flash"
same clock/first-set-time.png ui-mono-first-set-time.png
runin gray4 x4sim-gray ui-clock-unset-1 --clock-chip unset
same gray4/first-set-time.png ui-gray4-first-set-time.png
count clock/ui-clock-unset-1.log '^ui: clock chip_write ' 1
count clock/ui-clock-unset-2.log '^ui: dialog open' 0
# A gauge without a profile: the voltage's level. The charging mark comes
# and goes with the STAT line, drawn as the host test draws it.
runin battery x4sim ui-battery-voltage --gauge-profile none --battery 55
same battery/launcher-charging.png ui-mono-launcher-battery-charging.png
# The battery running down: one alert at 10%, none at 9%; at 3%, confirmed
# 5 s later, a deep sleep at once; a wake refused while still low; the
# wake once charging.
rm -rf "$OUT/battery/flash" "$OUT/battery/flash.rtc-memory"
runin battery x4sim ui-battery-low-1 --battery 12 --flash-dir "$OUT/battery/flash" --wait-timeout-ms 70000
same battery/low-battery-alert.png ui-mono-low-battery-alert.png
count battery/ui-battery-low-1.log '^ui: alert open title="Battery"$' 1
count battery/ui-battery-low-1.log '^ui: battery low ' 1
count battery/ui-battery-low-1.log '^ui: battery critical percent=3 ' 1
count battery/ui-battery-low-1.log '^ui: sleep cause=battery press=none held_ms=0 stage=deep .* battery=3 charging=0 ' 1
count battery/ui-battery-low-1.log '^ui: shown screen=sleep page=1/1 overlay=none refresh=full ' 1
count battery/ui-battery-low-1.err ' deep_sleep ' 1
# --splash, and none shown: the wake goes straight back to sleep.
runin battery x4sim ui-battery-low-2 --splash --battery 2 --flash-dir "$OUT/battery/flash"
count battery/ui-battery-low-2.log '^ui: splash ' 0
count battery/ui-battery-low-2.log '^ui: wake refused reason=battery battery=2 charging=0$' 1
count battery/ui-battery-low-2.log '^ui: shown ' 0
count battery/ui-battery-low-2.err ' deep_sleep full_refreshes=0 fast_refreshes=0' 1
runin battery x4sim ui-battery-low-3 --battery 2 --charging --flash-dir "$OUT/battery/flash"
count battery/ui-battery-low-3.log '^ui: alert open' 0

# --- The splash screen (docs/power.md) ----------------------------------------

# At a restart, upright, with the host test's drawing; then the launcher
# as any boot shows it.
runin splash x4sim ui-splash --splash
same splash/splash.png ui-mono-splash-sim.png
same splash/after-splash.png ui-mono-launcher-page1.png
count splash/ui-splash.err 'quit full_refreshes=1 fast_refreshes=1 async_refreshes=2$' 1
# Turned, as Preferences kept it.
rm -rf "$OUT/splash/flash" "$OUT/splash/flash.nvs"
runin splash x4sim ui-turned --flash-dir "$OUT/splash/flash" --keep-nvs
runin splash x4sim ui-splash-turned --splash --flash-dir "$OUT/splash/flash" --keep-nvs
same splash/turned-splash.png ui-mono-turned-splash-sim.png
# Where every refresh blocks.
runin splash x4sim-blocking ui-splash-blocking --splash
count splash/ui-splash-blocking.err 'quit full_refreshes=1 fast_refreshes=1$' 1
runin splash-gray4 x4sim-gray ui-splash-blocking --splash
count splash-gray4/ui-splash-blocking.err 'quit full_refreshes=1 fast_refreshes=1 gray_passes=1$' 1

# --- The frontlight (docs/light.md) ------------------------------------------

# Preferences > Screen > Frontlight: each choice lights the model at once, as the host
# renders show the panel. (The simulator's NVS lasts one run, so the light
# kept through a restart is the host tests' settings round trip.)
runin light x4sim ui-light
same light/prefs-screen-frontlight.png ui-mono-prefs-screen-frontlight.png
same light/prefs-screen-light-on.png ui-mono-prefs-screen-light-on.png
count light/ui-light.err ' light cool=184 warm=184 held=0$' 1
count light/ui-light.err ' light cool=511 warm=512 held=0$' 1
count light/ui-light.err ' light cool=0 warm=1023 held=0$' 1
runin gray4 x4sim-gray ui-light
same gray4/prefs-screen-frontlight.png ui-gray4-prefs-screen-frontlight.png
same gray4/prefs-screen-light-on.png ui-gray4-prefs-screen-light-on.png
# The Light action on the floating bar: on, off, with a refresh only for
# the bar going.
runin light x4sim ui-light-action
same light/memos-floating-bar.png ui-mono-memos-floating-bar.png
count light/ui-light-action.log '^ui: shown ' 7
count light/ui-light-action.err ' light cool=184 warm=184 held=0$' 1

# --- The record store and its card copy (docs/storage.md) --------------------

# check_card DIR: every file in the card's memos folder is one of ours: no
# temp left, its first line names it, and no file the store did not write.
check_card() {
  dir=$OUT/$1/pxos/memos
  bad=0
  for f in "$dir"/*; do
    name=$(basename "$f")
    case $name in
      *.txt) [ "$(head -n 1 "$f")" = "id: ${name%.txt}" ] || bad=1 ;;
      *) bad=1 ;;
    esac
  done
  if [ "$bad" -eq 0 ]; then
    echo "pass  $1: every card file is a record's, under its own id"
  else
    echo "FAIL  $1: a card file that is not a record's, or a temp left over"
    failures=$((failures + 1))
  fi
}
# has_file PATH TEXT: the file exists and holds TEXT (a fixed string).
has_file() {
  if [ -f "$OUT/$1" ] && grep -q -F -- "$2" "$OUT/$1"; then
    echo "pass  $1 holds \"$2\""
  else
    echo "FAIL  $1 is missing or lacks \"$2\""
    failures=$((failures + 1))
  fi
}
no_file() {
  if [ -e "$OUT/$1" ]; then
    echo "FAIL  $1 is still there"
    failures=$((failures + 1))
  else
    echo "pass  $1 is not there"
  fi
}
files_in() {  # files_in DIR EXPECTED
  n=$(find "$OUT/$1" -type f | wc -l | tr -d ' ')
  if [ "$n" -eq "$2" ]; then
    echo "pass  $1 holds $2 file(s)"
  else
    echo "FAIL  $1 holds $n file(s), expected $2"
    failures=$((failures + 1))
  fi
}

# Memos with the card in, taken out and put back, then a restart.
rm -rf "$OUT/card/flash" "$OUT/card/sd"
runin card x4sim ui-card-copy-1 --flash-dir "$OUT/card/flash" --card-dir "$OUT/card/sd"
runin card x4sim ui-card-copy-2 --flash-dir "$OUT/card/flash" --card-dir "$OUT/card/sd"
files_in card/sd/pxos/memos 9
check_card card/sd
has_file card/sd/pxos/store.txt 'id: 5eed0001'
# Snapshots: the first boot's, of the nine placeholders, and the one after
# Test card found the card again, with the edit and the deletion.
has_file card/sd/pxos/backups/0001-2026-11-29/snapshot.txt 'memos: 9 records'
has_file card/sd/pxos/backups/0002-2026-11-29/memos.txt 'milk '
has_file card/sd/pxos/backups/0002-2026-11-29/settings.txt 'floating-bar-slot-1: Menu'
count card/ui-card-copy-2.log '^ui: snapshot reason=boot taken=0 why=unchanged newest=2 ' 1
no_file card/sd/pxos/memos/00000002.txt
no_file card/sd/pxos/card-test.bin
has_file card/sd/pxos/memos/0000000a.txt 'rev: 2'
has_file card/sd/pxos/memos/0000000a.txt 'milk '
has_file card/sd/pxos/memos/00000001.txt 'Grocery list'
has_file card/sd/pxos/memos/00000001.txt 'created: 2026-11-29T09:41:00'
count card/ui-card-copy-1.log '^ui: card copy ' 2
count card/ui-card-copy-2.log '^ui: store save ' 0

# A card and flash as a build before the rename to PxOS left them: the
# card case's, with the folder named /x4-pro-organizer and the first lines
# that name the project as they were. The boot check renames the folder;
# the old first lines still read (docs/sd-card.md, "The card's folder and
# the rename to PxOS").
rm -rf "$OUT/rename"
mkdir -p "$OUT/rename/sd"
cp -R "$OUT/card/flash" "$OUT/rename/flash"
cp -R "$OUT/card/sd/pxos" "$OUT/rename/sd/x4-pro-organizer"
python3 - "$OUT/rename" <<'PY'
import os, sys
for top in ("flash", "sd"):
    for d, _, names in os.walk(os.path.join(sys.argv[1], top)):
        for n in names:
            p = os.path.join(d, n)
            b = open(p, "rb").read()
            if b.startswith(b"pxos "):
                open(p, "wb").write(b"x4-pro-organizer " + b[5:])
PY
has_file rename/flash/store/store.txt 'x4-pro-organizer store'
runin rename x4sim ui-card-folder-move --flash-dir "$OUT/rename/flash" --card-dir "$OUT/rename/sd"
no_file rename/sd/x4-pro-organizer
files_in rename/sd/pxos/memos 9
check_card rename/sd
# Two snapshots of memos, tasks, events, settings and categories, and each one's manifest.
files_in rename/sd/pxos/backups 14
has_file rename/sd/pxos/store.txt 'x4-pro-organizer store'
has_file rename/sd/pxos/backups/0001-2026-11-29/memos.txt 'x4-pro-organizer snapshot: memos, 9 records'
# categories.txt is written again, with the new first line.
has_file rename/sd/pxos/categories.txt 'pxos categories'
count rename/ui-card-folder-move.log '^ui: sd folder ' 1
count rename/ui-card-folder-move.log '^ui: store id unreadable' 0

# The first boot of this build on memos in the old format: the fixture is
# three old memo files, one damaged, and the old book record, written as
# the old firmware wrote them (docs/memos.md, "The old format").
rm -rf "$OUT/migrate"
mkdir -p "$OUT/migrate/flash/memos"
echo "simulated littlefs partition" >"$OUT/migrate/flash/.littlefs-formatted"
python3 - "$OUT/migrate/flash/memos" <<'PY'
import struct, sys, zlib
d = sys.argv[1]
def memo(i, text):
    b = b"X4MO" + bytes([1]) + struct.pack("<II", i, len(text)) + text
    open(f"{d}/memo-{i:08x}", "wb").write(b + struct.pack("<I", zlib.crc32(b)))
memo(1, b"First")
memo(3, b"Third\nmade third")
memo(12, b"Typed by the owner\nkeep me")
open(f"{d}/memo-00000063", "wb").write(b"\x01\x02\x03")
book = b"X4MB" + bytes([1]) + struct.pack("<I", 13)
open(f"{d}/memos", "wb").write(book + struct.pack("<I", zlib.crc32(book)))
PY
runin migrate x4sim ui-migrate --flash-dir "$OUT/migrate/flash" --card-dir "$OUT/migrate/sd"
# Only the damaged file is left, where it was.
files_in migrate/flash/memos 1
no_file migrate/flash/memos/memo-00000001
has_file migrate/sd/pxos/memos/0000000c.txt 'Typed by the owner'
files_in migrate/sd/pxos/memos 3
check_card migrate/sd

# Snapshots, Eject and Use card, Import and Restore (docs/storage.md): part
# 1, then the card's folder changed as a person on a computer would, then
# part 2.
rm -rf "$OUT/backups"
runin backups x4sim ui-backups-1 --flash-dir "$OUT/backups/flash" --card-dir "$OUT/backups/sd"
has_file backups/sd/pxos/store.txt 'id: 5eed0001'
has_file backups/sd/pxos/backups/0001-2026-11-29/memos.txt 'pxos snapshot: memos, 9 records'
has_file backups/sd/pxos/backups/0001-2026-11-29/snapshot.txt 'memos: 9 records'
has_file backups/sd/pxos/backups/0001-2026-11-29/settings.txt 'auto-sleep: 2 minutes'
memos_dir=$OUT/backups/sd/pxos/memos
python3 - "$memos_dir" <<'PY'
import sys
d = sys.argv[1]
p = f"{d}/00000001.txt"
t = open(p, "rb").read().replace(b"Milk, eggs, bread", b"Milk, eggs, bread, butter")
open(p, "wb").write(t)
open(f"{d}/shopping.txt", "wb").write(b"Shopping\r\nApples\r\nPears\r\n")
open(f"{d}/._shopping.txt", "wb").write(b"\x00\x05\x16\x07\x00\x02\x00\x00Mac OS X")
open(f"{d}/.DS_Store", "wb").write(b"\x00\x00\x00\x01Bud1")
open(f"{d}/photo.jpg", "wb").write(b"\xff\xd8\xff\xe0")
PY
runin backups x4sim ui-backups-2 --flash-dir "$OUT/backups/flash" --card-dir "$OUT/backups/sd"
# The new file became the new memo's, with our header; the Mac's files
# and the photo are as they were.
no_file backups/sd/pxos/memos/shopping.txt
has_file backups/sd/pxos/memos/._shopping.txt 'Mac OS X'
has_file backups/sd/pxos/memos/.DS_Store 'Bud1'
has_file backups/sd/pxos/memos/photo.jpg ''
# Restore put the first memo back as it was, and removed the imported one,
# which the snapshot taken first keeps.
has_file backups/sd/pxos/memos/00000001.txt 'rev: 3'
has_file backups/sd/pxos/memos/00000001.txt 'Milk, eggs, bread'
if grep -q 'butter' "$memos_dir/00000001.txt"; then
  echo "FAIL  backups: the restored memo still has the imported edit"
  failures=$((failures + 1))
else
  echo "pass  backups: the restored memo is as the snapshot held it"
fi
has_file backups/sd/pxos/backups/0002-2026-11-29/memos.txt 'butter'
has_file backups/sd/pxos/backups/0002-2026-11-29/memos.txt 'Shopping'
files_in backups/sd/pxos/memos 12
count backups/ui-backups-2.log '^ui: snapshot ' 3

# Categories (docs/memos.md, docs/tasks.md): the names on the card, and
# each record's file naming its category, after a rename and a move.
rm -rf "$OUT/categories"
runin categories/mono x4sim ui-categories --flash-dir "$OUT/categories/mono/flash" --card-dir "$OUT/categories/mono/sd"
runin categories/gray4 x4sim-gray ui-categories --flash-dir "$OUT/categories/gray4/flash" \
  --card-dir "$OUT/categories/gray4/sd"
C=categories/mono/sd/pxos
has_file $C/categories.txt 'pxos categories'
has_file $C/categories.txt 'memos: Job'
has_file $C/categories.txt 'memos: Travel'
has_file $C/categories.txt 'tasks: Work'
has_file $C/memos/0000000a.txt 'category: Personal'
has_file $C/tasks/0000000b.txt 'category: Work'
has_file $C/backups/0001-2026-11-29/categories.txt 'memos: Work'
has_file $C/backups/0001-2026-11-29/snapshot.txt 'categories: yes'
# The rename wrote the memo's file again at the same revision.
count categories/mono/ui-categories.log '^ui: card copy app=memos id=0000000a rev=1 written=1 ' 2
# The task's copy, which comes before or after its screen as the panel's
# speed has it.
count categories/mono/ui-categories.log '^ui: card copy app=tasks id=0000000b rev=1 written=1 verified=1 ' 1
count categories/gray4/ui-categories.log '^ui: card copy app=tasks id=0000000b rev=1 written=1 verified=1 ' 1
# The seeds (one write per app: Memos, Tasks, the launcher), New and Rename.
count categories/mono/ui-categories.log '^ui: store save app=categories ' 5

# The bench, over serial: nothing of it is left, and the memos are as they
# were.
rm -rf "$OUT/bench"
runin bench x4sim ui-bench --flash-dir "$OUT/bench/flash" --card-dir "$OUT/bench/sd"
no_file bench/sd/pxos/bench
no_file bench/flash/store/bench.db
# memos.db and store.txt, and categories.db (the categories, seeded at the
# first boot).
files_in bench/flash/store 3
files_in bench/sd/pxos/memos 9

# Wi-Fi over serial: kept in NVS, never echoed, the radio off after a probe
# and a sync, and a sync that finds no network.
rm -rf "$OUT/wifi"
runin wifi x4sim ui-wifi --flash-dir "$OUT/wifi/flash"
count wifi/ui-wifi.log "secret" 0
count wifi/ui-wifi.log "Placeholder Net" 0
count wifi/ui-wifi.log "^ui: wifi off " 2
runin wifi x4sim ui-wifi-no-network --wifi no-network --flash-dir "$OUT/wifi/flash-2"
count wifi/ui-wifi-no-network.log "^ui: store save app=memos mode=append" 0

# Preferences > Wi-Fi: a scan, a wrong password and the right one, a network
# by name, then after a restart the network remembered, Forget, and the panel
# turned. No password, and no network's name, in any log.
rm -rf "$OUT/wifi-prefs"
runin wifi-prefs x4sim ui-wifi-prefs-1 --flash-dir "$OUT/wifi-prefs/flash" --keep-nvs
runin wifi-prefs x4sim ui-wifi-prefs-2 --flash-dir "$OUT/wifi-prefs/flash" --keep-nvs
runin wifi-prefs x4sim ui-wifi-no-network-prefs --wifi no-network --flash-dir "$OUT/wifi-prefs/flash-2"
for f in ui-wifi-prefs-1 ui-wifi-prefs-2 ui-wifi-no-network-prefs; do
  for secret in secre office upstairs Placeholder "Back Office" "Corner Cafe" Nowhere; do
    count "wifi-prefs/$f.log" "$secret" 0
  done
done
count wifi-prefs/ui-wifi-prefs-1.log "^ui: wifi join done ok=1 " 2
count wifi-prefs/ui-wifi-prefs-1.log "^ui: wifi join done ok=0 reason=refused " 1
# Nor where the keys were tapped (docs/serial-log.md): each tap on the
# keyboard, and its release, logs kb=1 for its place; the network's row
# keeps its place.
count wifi-prefs/ui-wifi-prefs-1.log "^ui: tap seq=[0-9]+ kb=1 t=" 31
count wifi-prefs/ui-wifi-prefs-1.log "^ui: up seq=[0-9]+ held_ms=[0-9]+ kb=1$" 31
count wifi-prefs/ui-wifi-prefs-1.log "^ui: tap seq=[0-9]+ x=240 y=382 t=" 2
count wifi-prefs/ui-wifi-prefs-2.log "^ui: wifi forgotten" 1
count wifi-prefs/ui-wifi-no-network-prefs.log "^ui: wifi join done ok=0 reason=timeout disconnect_reason=201 " 1

# A web fetch over serial (docs/web.md): the model sites' pages to the card
# in /pxos/web/, gzip and identity, chunked, redirects, every failure the
# models give, the refusals that keep the radio to one user, and the card
# taken out. The URL's path, the password and the network's name are never
# logged, and each fetch that joined turns the radio off.
rm -rf "$OUT/web"
runin web x4sim ui-web-fetch --flash-dir "$OUT/web/flash" --card-dir "$OUT/web/card"
runin web x4sim ui-web-fetch-no-network --wifi no-network --flash-dir "$OUT/web/flash-2" --card-dir "$OUT/web/card-2"
for f in ui-web-fetch ui-web-fetch-no-network; do
  for secret in secret "Placeholder Net" /article /chunked /missing; do
    count "web/$f.log" "$secret" 0
  done
done
count web/ui-web-fetch.log "^ui: web fetch done ok=1 " 7
count web/ui-web-fetch.log "^ui: web fetch done ok=0 " 8
count web/ui-web-fetch.log "^ui: wifi off " 15
count web/ui-web-fetch-no-network.log "^ui: wifi off " 1
# The same page sent gzipped and sent in chunks, written the same: the
# placeholder article whole (test/host/web_pages.h, 3,241 bytes).
web=$OUT/web/card/pxos/web
if cmp -s "$web/pages.example.test-article.html" "$web/pages.example.test-chunked.html" &&
    [ "$(wc -c <"$web/pages.example.test-article.html" | tr -d ' ')" = 3241 ] &&
    head -c 15 "$web/pages.example.test-article.html" | grep -q '^<!DOCTYPE html>' &&
    tail -n 1 "$web/pages.example.test-article.html" | grep -q '</html>$'; then
  echo "pass  web pages written whole, gzipped and chunked alike"
else
  echo "FAIL  web pages not written whole, or gzipped and chunked differ"
  failures=$((failures + 1))
fi
# A fetched page opened in the Browser (ui-web-open): its sidecar beside it,
# with where it came from and where it ended up.
runin web x4sim ui-web-open --flash-dir "$OUT/web/flash-3" --card-dir "$OUT/web/card-3"
for secret in secret "Placeholder Net" /story /links; do
  count web/ui-web-open.log "$secret" 0
done
meta=$OUT/web/card-3/pxos/web/pages.example.test-story.html.meta
if [ -f "$meta" ] && head -n 1 "$meta" | grep -q '^pxos-web-page 1$' &&
    grep -q '^url: https://pages.example.test/story$' "$meta" &&
    grep -q '^final-url: https://pages.example.test/lamps$' "$meta" &&
    grep -q '^title: A short history of lighthouse lamps | Placeholder Notes$' "$meta"; then
  echo "pass  web page sidecar written, with its URL, final URL and title"
else
  echo "FAIL  web page sidecar missing or wrong: $meta"
  failures=$((failures + 1))
fi
# The Browser (ui-browser): an address typed and fetched, the page kept in
# Recent on the card, a link followed and its copy opened again, and no
# address's path or query, the password or the network's name in the log.
runin web x4sim ui-browser --flash-dir "$OUT/web/flash-4" --card-dir "$OUT/web/card-4"
count web/ui-browser.log '^ui: web fetch start ' 2
for secret in secret "Placeholder Net" /links "id=101"; do
  count web/ui-browser.log "$secret" 0
done
recent=$OUT/web/card-4/pxos/web/recent.list
if [ -f "$recent" ] && head -n 1 "$recent" | grep -q '^pxos-web-list 1$' &&
    grep -q '^pages.example.test.html	[0-9]*	https://pages.example.test/	Placeholder News' "$recent" &&
    grep -q '^pages.example.test-item-id-101.html	0	https://pages.example.test/item?id=101	A short history' "$recent"; then
  echo "pass  browser Recent written: the list and the linked article, each with its place, address and title"
else
  echo "FAIL  browser Recent missing or wrong: $recent"
  failures=$((failures + 1))
fi
# Instapaper (ui-instapaper, docs/instapaper.md): the placeholder token
# left on the card taken at boot and its file removed, checked against the
# model's Instapaper and accepted, another typed, saved, checked and not
# accepted, then cleared. Neither token, nor the account's name, nor the
# API's path is in the log, and each authorized fetch says only auth=1.
mkdir -p "$OUT/web/card-5/pxos"
printf 'test-token-not-real\r\n' >"$OUT/web/card-5/pxos/instapaper-token.txt"
runin web x4sim ui-instapaper --flash-dir "$OUT/web/flash-5" --card-dir "$OUT/web/card-5"
for secret in test-token-not-real reader@example.test rongtoken RONGTOKEN /api/2 Bearer secret "Placeholder Net"; do
  count web/ui-instapaper.log "$secret" 0
done
count web/ui-instapaper.log '^ui: web fetch start host=www\.instapaper\.com tls=1 .* auth=1$' 2
count web/ui-instapaper.log ' auth=sent$' 2
# Nor where its keys were tapped: the ten that typed it each kb=1.
count web/ui-instapaper.log '^ui: tap seq=[0-9]+ kb=1 t=' 10
count web/ui-instapaper.log '^ui: instapaper check ended result=accepted ' 1
count web/ui-instapaper.log '^ui: instapaper check ended result=not_accepted ' 1
if [ -e "$OUT/web/card-5/pxos/instapaper-token.txt" ]; then
  echo "FAIL  the card's Instapaper token file was not removed"
  failures=$((failures + 1))
else
  echo "pass  the card's Instapaper token file removed once taken"
fi
# Instapaper's list in the Browser (ui-instapaper-list): fetched by itself
# the first time, newest first, kept on the card; an article from it made
# into its page and kept with its own address; one with no text offered
# as its own page; Refresh. No token, title, author or API path in the log.
mkdir -p "$OUT/web/card-6/pxos"
printf 'test-token-not-real\n' >"$OUT/web/card-6/pxos/instapaper-token.txt"
runin web x4sim ui-instapaper-list --flash-dir "$OUT/web/flash-6" --card-dir "$OUT/web/card-6"
for secret in test-token-not-real "keeper's year" "page with no text" tides "A. Placeholder" /api/2 Bearer /lamps \
    secret "Placeholder Net"; do
  count web/ui-instapaper-list.log "$secret" 0
done
count web/ui-instapaper-list.log '^ui: web fetch start host=www\.instapaper\.com tls=1 .* auth=1$' 4
count web/ui-instapaper-list.log '^ui: browser instapaper list entries=3 total=3 left=0$' 2
count web/ui-instapaper-list.log '^ui: web shape ok=1 ' 1
ip=$OUT/web/card-6/pxos/web
if head -n 2 "$ip/instapaper.list" | tail -n 1 | grep -q '^instapaper_1001.html	0	https://pages.example.test/lamps	' &&
    [ "$(grep -c '^instapaper_' "$ip/instapaper.list")" = 3 ] &&
    grep -q '^url: https://pages.example.test/lamps$' "$ip/instapaper_1001.html.meta" &&
    grep -q '^title: The lamp keeper' "$ip/instapaper_1001.html.meta" &&
    grep -q '<h1>The lamp keeper' "$ip/instapaper_1001.html" &&
    grep -q '^instapaper_1001.html	' "$ip/recent.list" && [ ! -e "$ip/instapaper_1002.html" ]; then
  echo "pass  Instapaper's list, its article's page and sidecar, and Recent written"
else
  echo "FAIL  Instapaper's list or article missing or wrong: $ip"
  failures=$((failures + 1))
fi
if ls "$OUT/web/card/pxos/web/" | grep -q '\.tmp$'; then
  echo "FAIL  a temporary file was left in web/card/pxos/web/"
  failures=$((failures + 1))
else
  echo "pass  no temporary file left in web/card/pxos/web/"
fi

# --- Developer mode (docs/developer-mode.md) ----------------------------------

# Off, every command but status is refused. On, they drive the interface,
# and each screenshot sent over serial, read back by scripts/device.py, is
# the simulator's own SHOT of the same moment pixel for pixel, upright and
# turned, in both render modes. The panel's screens are the host tests'.
# device.py refuses a folder inside the repository, so it writes to one
# made for the check and removed after.
for mode in mono gray4; do
  bin=x4sim
  [ "$mode" = gray4 ] && bin=x4sim-gray
  rm -rf "$OUT/dev-$mode"
  runin "dev-$mode" $bin ui-developer-mode
  same "dev-$mode/prefs-developer.png" "ui-$mode-prefs-developer.png"
  same "dev-$mode/prefs-developer-mode-on.png" "ui-$mode-prefs-developer-mode-on.png"
  count "dev-$mode/ui-developer-mode.log" '^ui: dev shot end ' 2
  count "dev-$mode/ui-developer-mode.log" '^ui: dev shot aborted ' 0
  # A computer on the cable held auto-sleep off past its 2 minutes.
  count "dev-$mode/ui-developer-mode.log" '^ui: developer_mode sleep_hold (on why=usb|off why=battery)$' 2
  count "dev-$mode/ui-developer-mode.log" '^ui: sleep cause=auto ' 0
  shots=$(mktemp -d)
  if python3 -I scripts/device.py --from-log "$OUT/dev-$mode/ui-developer-mode.log" --out "$shots" >/dev/null &&
     python3 -I - "$shots" "$OUT/dev-$mode" <<'PY'
import sys
sys.path.insert(0, "scripts")
from compare_renders import read_png
shots, sim = sys.argv[1:]
for got, want in (("shot-1.png", "dev-sync.png"), ("shot-2.png", "dev-sync-turned.png")):
    if read_png(shots + "/" + got) != read_png(sim + "/" + want):
        sys.exit("%s differs from %s" % (got, want))
PY
  then
    echo "pass  dev-$mode screenshots over serial match the simulator's"
  else
    echo "FAIL  dev-$mode screenshots over serial differ from the simulator's"
    failures=$((failures + 1))
  fi
  rm -rf "$shots"
done
python3 -I scripts/test_device.py -q || failures=$((failures + 1))

# --- WxOS (docs/wxos.md) -------------------------------------------------------

# The second shell on a blank flash: Home, the launcher, Memos, its menu
# and Category layer, and Home with Memos' card, each screen test_wx's.
runin wx x4sim-wx wx-shell
for f in home-empty launcher-empty seeded-memos seeded-memos-category seeded-home; do
  same "wx/wx-$f.png" "wx-$f.png"
done
same wx/wx-home-empty-again.png wx-home-empty.png
count wx/wx-shell.log '^wx: refresh n=' 8

# The splash at a restart, --splash: test_wx's render, a full refresh in
# the background, then Home with a fast one, also in the background; and in
# the boot summary.
runin wx x4sim-wx wx-splash --splash
same wx/wx-splash.png wx-splash-sim.png
same wx/wx-after-splash.png wx-home-empty.png
count wx/wx-splash.err 'quit full_refreshes=1 fast_refreshes=1 async_refreshes=2$' 1
python3 -I scripts/serial_command.py --from-file "$OUT/wx/wx-splash.log" --boot-summary >"$OUT/wx/wx-splash-summary.txt"
has_file wx/wx-splash-summary.txt 'splash:  shown 1612 ms, 1612 of them waiting'

# The power button: a short press sleeps and a press wakes it to the same
# screen, a long press does nothing, and 2 minutes untouched it sleeps.
# Each sleep shows the picture Shuffle picked (test_wx's wx-sleep-<key>),
# a different one the second time.
runin wx x4sim-wx wx-sleep --wait-timeout-ms 200000
shown=$(sed -n 's/^wx: sleep_picture shown=\([a-z0-9-]*\) choice=shuffle$/\1/p' "$OUT/wx/wx-sleep.log")
first=$(echo "$shown" | sed -n 1p) second=$(echo "$shown" | sed -n 2p)
same wx/wx-sleep.png "wx-sleep-$first.png"
if [ -n "$second" ] && [ "$second" != "$first" ]; then
  echo "pass  wx/wx-sleep.log: Shuffle showed $first, then $second"
else
  echo "FAIL  wx/wx-sleep.log: Shuffle showed \"$first\", then \"$second\""
  failures=$((failures + 1))
fi
same wx/wx-after-wake.png wx-seeded-memos.png
count wx/wx-sleep.log '^wx: sleep cause=' 2
count wx/wx-sleep.log '^wx: wake stage=light ' 2
# An hour of light sleep, then deep sleep. The wake is a boot, to Home. The
# flash folder was blank and stays so: WxOS never formats it.
rm -rf "$OUT/wx/deep-flash" "$OUT/wx/deep-flash.rtc-memory"
runin wx x4sim-wx wx-sleep-deep-1 --flash-dir "$OUT/wx/deep-flash" --wait-timeout-ms 4000000 --max-ms 4000000
count wx/wx-sleep-deep-1.err ' deep_sleep ' 1
runin wx x4sim-wx wx-sleep-deep-2 --splash --flash-dir "$OUT/wx/deep-flash" --slept-ms 7200000
# A wake from deep sleep is no restart: no splash, even with --splash.
count wx/wx-sleep-deep-2.log '^wx: splash ' 0
python3 -I scripts/serial_command.py --from-file "$OUT/wx/wx-sleep-deep-2.log" --boot-summary \
  >"$OUT/wx/wx-sleep-deep-2-summary.txt"
has_file wx/wx-sleep-deep-2-summary.txt 'splash:  none, a wake from deep sleep'
if [ -e "$OUT/wx/deep-flash" ]; then
  echo "FAIL  wx/deep-flash was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/deep-flash is still blank"
fi

# The data partition PxOS wrote, under WxOS, which writes the store only
# when a record changes: PxOS's first run of ui-memo-persist-1 fills a flash
# folder, WxOS reads it, opens Memos, chooses a category, sleeps and wakes,
# and every file is as PxOS left it. Then a temp file beside the memos, as a
# rewrite cut off between its steps leaves one: WxOS's load removes it as
# PxOS's does, and the folder is again as PxOS left it.
tree_sums() { (cd "$1" && find . -type f -exec shasum -a 256 {} + | sort); }
same_tree() {  # same_tree DIR BEFORE
  if [ "$(tree_sums "$OUT/$1")" = "$2" ]; then
    echo "pass  $1 is as it was, file for file"
  else
    echo "FAIL  $1 changed under WxOS"
    failures=$((failures + 1))
  fi
}
rm -rf "$OUT/wx/pxos-flash"
runin wx x4sim ui-memo-persist-1 --flash-dir "$OUT/wx/pxos-flash"
before=$(tree_sums "$OUT/wx/pxos-flash")
runin wx x4sim-wx wx-pxos-store --flash-dir "$OUT/wx/pxos-flash"
same_tree wx/pxos-flash "$before"
count wx/wx-pxos-store.log '^ui: store save ' 0
# flash.sh --wxos's summary of the boot, from the same lines.
python3 -I scripts/serial_command.py --from-file "$OUT/wx/wx-pxos-store.log" --boot-summary \
  >"$OUT/wx/wx-pxos-store-summary.txt"
has_file wx/wx-pxos-store-summary.txt 'storage: mount ok, store folder found, writes on'
has_file wx/wx-pxos-store-summary.txt 'records: 10 memos, 0 tasks, store ok'
cp "$OUT/wx/pxos-flash/store/memos.db" "$OUT/wx/pxos-flash/store/memos.db.tmp"
runin wx x4sim-wx wx-store-tidy --flash-dir "$OUT/wx/pxos-flash"
same_tree wx/pxos-flash "$before"

# Typing in a memo (docs/wxos.md, "Typing in a memo") on a flash PxOS
# wrote: WxOS adds "ab" to the first memo, saved at a pause, then a new
# memo "hi", saved at its pause, and a "c" typed after it when the power
# goes. PxOS then loads all eleven, none torn, and lists them: the first
# ends in "ab", the new one holds "hi" without the "c".
rm -rf "$OUT/wx-type"
runin wx-type x4sim ui-memo-persist-1 --flash-dir "$OUT/wx-type/flash"
runin wx-type x4sim-wx wx-memo-type-1 --flash-dir "$OUT/wx-type/flash"
count wx-type/wx-memo-type-1.log '^wx: memo save id=[0-9]+ why=pause ' 2
count wx-type/wx-memo-type-1.log '^ui: store save app=memos mode=append entries=1 .* ok=1$' 2
count wx-type/wx-memo-type-1.log '^ui: store save ' 2
runin wx-type x4sim wx-memo-type-2 --flash-dir "$OUT/wx-type/flash"
count wx-type/wx-memo-type-2.log '^ui: store load app=memos records=11 deleted=0 damaged=0 torn=0 ' 1
has_file wx-type/wx-memo-type-2.log 'rev=2 category="Unfiled" text="Grocery list\nMilk, eggs, bread\nApples, coffee beans\nRice\nOlive oil\nTea\nOat milk\nBananas, lemons: 6ab"'
count wx-type/wx-memo-type-2.log '^ui: memo id=[0-9a-f]{8} rev=1 category="Unfiled" text="hi"$' 1
count wx-type/wx-memo-type-2.log 'text="hic"' 0

# Typing faster than the panel refreshes (docs/wxos.md, "Refreshing in the
# background"): "hello world" at a tap every 150 ms, each held 60 ms, while
# a fast refresh takes 596 ms. x4sim-wx reads touch while the panel
# refreshes: all 11 keys, 8 of them drawn while the panel was busy, the
# first key's refresh then 3 more showing 4, 4 and 2 keys, and the memo saved
# once typing pauses; PxOS reads it back whole. x4sim-wx-blocking reads touch only between refreshes, as WxOS did
# before: 3 keys, and "h d" saved.
rm -rf "$OUT/wx-fast" "$OUT/wx-fast-blocking"
runin wx-fast x4sim ui-memo-persist-1 --flash-dir "$OUT/wx-fast/flash"
cp -R "$OUT/wx-fast" "$OUT/wx-fast-blocking"
runin wx-fast x4sim-wx wx-fast-typing-1 --flash-dir "$OUT/wx-fast/flash"
count wx-fast/wx-fast-typing-1.log '^wx: kb key=' 11
count wx-fast/wx-fast-typing-1.log '^wx: drawn ahead inputs=1 full=0$' 8
count wx-fast/wx-fast-typing-1.log '^wx: refresh start n=(6|7) mode=fast inputs=4 ' 2
count wx-fast/wx-fast-typing-1.log '^wx: refresh start n=8 mode=fast inputs=2 ' 1
count wx-fast/wx-fast-typing-1.log '^wx: refresh start n=9 ' 0
count wx-fast/wx-fast-typing-1.log '^wx: memo save id=[0-9]+ why=pause bytes=11 ms=[0-9]+ ok=1 new=1$' 1
runin wx-fast x4sim wx-fast-typing-2 --flash-dir "$OUT/wx-fast/flash"
count wx-fast/wx-fast-typing-2.log '^ui: store load app=memos records=11 deleted=0 damaged=0 torn=0 ' 1
count wx-fast/wx-fast-typing-2.log '^ui: memo id=[0-9a-f]{8} rev=1 category="Unfiled" text="hello world"$' 1
runin wx-fast-blocking x4sim-wx-blocking wx-fast-typing-1 --flash-dir "$OUT/wx-fast-blocking/flash"
count wx-fast-blocking/wx-fast-typing-1.log '^wx: kb key=' 3
count wx-fast-blocking/wx-fast-typing-1.log '^wx: drawn ahead ' 0
count wx-fast-blocking/wx-fast-typing-1.log '^wx: memo save id=[0-9]+ why=pause bytes=3 ms=[0-9]+ ok=1 new=1$' 1

# The screen's edges (docs/wxos.md, "Screen edges"), set in WxOS's device
# menu and kept in PxOS's settings record in NVS, the one thing WxOS
# writes. PxOS's ui-clock-format-1 fills a flash folder and saves its
# record (24-hour time) with --keep-nvs; WxOS reads it, chooses top 8 px
# and left 4 px, and writes the record back: the data partition as PxOS
# left it, and the record changed only in its border and its check bytes.
# WxOS then boots inside that border on a blank folder given the same NVS,
# and PxOS boots inside it on its own folder.
nvs_record() {  # nvs_record FILE: organizer/settings's bytes, in hex
  python3 -I - "$1" <<'PY'
import sys
b = open(sys.argv[1], "rb").read()
i = 0
while i < len(b):
    k = b[i]; key = b[i + 1:i + 1 + k].decode(); i += 1 + k
    n = b[i] | b[i + 1] << 8; i += 2
    if key == "organizer/settings":
        print(b[i:i + n].hex())
    i += n
PY
}
rm -rf "$OUT/wx/edges"
mkdir -p "$OUT/wx/edges"
runin wx x4sim ui-clock-format-1 --flash-dir "$OUT/wx/edges/flash" --keep-nvs
before=$(tree_sums "$OUT/wx/edges/flash")
record_before=$(nvs_record "$OUT/wx/edges/flash.nvs")
runin wx x4sim-wx wx-edges-1 --flash-dir "$OUT/wx/edges/flash" --keep-nvs
same_tree wx/edges/flash "$before"
count wx/wx-edges-1.log '^ui: store save ' 0
count wx/wx-edges-1.log '^wx: settings saved record=loaded bytes=53 ok=1 ' 2
record_after=$(nvs_record "$OUT/wx/edges/flash.nvs")
if python3 -I - "$record_before" "$record_after" <<'PY'
import sys
a, b = bytes.fromhex(sys.argv[1]), bytes.fromhex(sys.argv[2])
assert len(a) == len(b) == 53, (len(a), len(b))
# Outside the last four bytes (the check), the border's four alone may
# change: from Off to top 8, bottom 0, left 4, right 0.
diff = [i for i in range(len(a) - 4) if a[i] != b[i]]
at = [i for i in range(len(b) - 7) if b[i:i + 4] == bytes([8, 0, 4, 0]) and a[i:i + 4] == bytes(4)]
assert len(at) == 1 and all(at[0] <= i < at[0] + 4 for i in diff), (diff, at)
PY
then
  echo "pass  wx/edges/flash.nvs: the settings record changed in its border alone"
else
  echo "FAIL  wx/edges/flash.nvs: the settings record changed beyond its border"
  failures=$((failures + 1))
fi
cp "$OUT/wx/edges/flash.nvs" "$OUT/wx/edges/blank.nvs"
runin wx x4sim-wx wx-edges-2 --flash-dir "$OUT/wx/edges/blank" --keep-nvs
same wx/wx-seeded-memos-edges.png wx-seeded-memos-edges.png
if [ -e "$OUT/wx/edges/blank" ]; then
  echo "FAIL  wx/edges/blank was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/edges/blank is still blank"
fi
# The splash inside that border, as test_wx draws it.
runin wx x4sim-wx wx-splash-edges --splash --flash-dir "$OUT/wx/edges/blank" --keep-nvs
same wx/wx-splash-edges.png wx-splash-edges-sim.png
runin wx x4sim ui-border-from-wxos --flash-dir "$OUT/wx/edges/flash" --keep-nvs
if python3 -I - "$OUT/wx/ui-border-from-wxos.png" <<'PY'
import sys
sys.path.insert(0, "scripts")
from compare_renders import read_png
w, h, g = read_png(sys.argv[1])
px = lambda x, y: g[y * w + x]
assert (w, h) == (480, 800), (w, h)
assert all(px(x, y) < 128 for y in range(8) for x in range(w)), "top"
assert all(px(x, y) < 128 for y in range(h) for x in range(4)), "left"
assert any(px(4, y) >= 128 for y in range(8, 700)), "the column inside the left edge"
assert any(px(x, 8) >= 128 for x in range(4, w)), "the row inside the top edge"
assert any(px(w - 1, y) >= 128 for y in range(8, 700)), "right: no border"
PY
then
  echo "pass  wx/ui-border-from-wxos.png: PxOS draws WxOS's border"
else
  echo "FAIL  wx/ui-border-from-wxos.png: PxOS does not draw WxOS's border"
  failures=$((failures + 1))
fi

# The sleep picture (docs/wxos.md, "Sleep"), chosen in the device's menu on
# a blank flash folder with --keep-nvs, kept in WxOS's own NVS namespace
# and read back at the next boot. PxOS's settings record is not written,
# and the data partition stays blank.
rm -rf "$OUT/wx/picture"
mkdir -p "$OUT/wx/picture"
runin wx x4sim-wx wx-sleep-picture-1 --flash-dir "$OUT/wx/picture/flash" --keep-nvs
same wx/wx-sleep-picture-1.png wx-sleep-peacock-skirt.png
runin wx x4sim-wx wx-sleep-picture-2 --flash-dir "$OUT/wx/picture/flash" --keep-nvs
same wx/wx-sleep-picture-2.png wx-sleep-peacock-skirt.png
if python3 -I - "$OUT/wx/picture/flash.nvs" <<'PY'
import sys
b = open(sys.argv[1], "rb").read()
keys, i = {}, 0
while i < len(b):
    k = b[i]; key = b[i + 1:i + 1 + k].decode(); i += 1 + k
    n = b[i] | b[i + 1] << 8; i += 2
    keys[key] = b[i:i + n]; i += n
sys.exit(0 if keys == {"wxos/sleep_picture": b"peacock-skirt"} else 1)
PY
then
  echo "pass  wx/picture/flash.nvs holds wxos/sleep_picture alone"
else
  echo "FAIL  wx/picture/flash.nvs holds more than wxos/sleep_picture, or another value"
  failures=$((failures + 1))
fi
if [ -e "$OUT/wx/picture/flash" ]; then
  echo "FAIL  wx/picture/flash was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/picture/flash is still blank"
fi

# The light and dark mode (docs/wxos.md, "Light" and "Dark mode"), set in
# the device's menu and the power button's hold and kept in PxOS's
# settings record. wx-light-1 starts with no record: the light on, at 5,
# off and on by the hold, then Dark. wx-light-2 boots on that record with
# the splash, both dark and the light on; PxOS then boots on it with the
# light on at 5 and its launcher dark.
rm -rf "$OUT/wx/light"
mkdir -p "$OUT/wx/light"
runin wx x4sim-wx wx-light-1 --flash-dir "$OUT/wx/light/flash" --keep-nvs
same wx/wx-light-1-on.png wx-device-light-on.png
same wx/wx-light-1-home.png wx-home-empty-dark.png
count wx/wx-light-1.log '^wx: settings saved record=(loaded|missing) bytes=53 ok=1 ' 5
count wx/wx-light-1.err ' light cool=184 warm=184 held=0$' 1
count wx/wx-light-1.err ' light cool=511 warm=512 held=0$' 2
count wx/wx-light-1.log '^wx: refresh n=[0-9]+ mode=full ' 2
runin wx x4sim-wx wx-light-2 --splash --flash-dir "$OUT/wx/light/flash" --keep-nvs
same wx/wx-light-2-splash.png wx-splash-dark-sim.png
same wx/wx-light-2-home.png wx-home-empty-dark.png
count wx/wx-light-2.err ' light cool=511 warm=512 held=0$' 1
if [ -e "$OUT/wx/light/flash" ]; then
  echo "FAIL  wx/light/flash was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/light/flash is still blank"
fi
runin wx x4sim ui-light-dark-from-wxos --flash-dir "$OUT/wx/light/flash" --keep-nvs
if python3 -I - "$OUT/wx/ui-light-dark-from-wxos.png" <<'PY'
import sys
sys.path.insert(0, "scripts")
from compare_renders import read_png
w, h, g = read_png(sys.argv[1])
assert (w, h) == (480, 800), (w, h)
# The launcher's area, above the device bar, is mostly black: dark.
area = [g[y * w + x] for y in range(60, 700) for x in range(w)]
assert sum(1 for v in area if v < 128) > 0.8 * len(area)
PY
then
  echo "pass  wx/ui-light-dark-from-wxos.png: PxOS draws dark after WxOS chose it"
else
  echo "FAIL  wx/ui-light-dark-from-wxos.png: PxOS does not draw dark"
  failures=$((failures + 1))
fi

# A memo open to read (docs/wxos.md, "A memo open"): the two-line bar, a
# second page, and the card opening the memo again; on a blank flash
# folder, which must stay blank.
rm -rf "$OUT/wx/memo"
mkdir -p "$OUT/wx/memo"
runin wx x4sim-wx wx-memo --flash-dir "$OUT/wx/memo/flash"
same wx/wx-memo-grocery.png wx-seeded-memo.png
same wx/wx-memo-packing-2.png wx-seeded-memo-page-2.png
same wx/wx-memo-again.png wx-seeded-memo-page-2.png
count wx/wx-memo.log '^ui: store save ' 0
if [ -e "$OUT/wx/memo/flash" ]; then
  echo "FAIL  wx/memo/flash was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/memo/flash is still blank"
fi

# The launcher's search with the keyboard (docs/wxos.md, "Search"): the
# keyboard up, two letters, and a match opened, each screen test_wx's.
runin wx x4sim-wx wx-search
same wx/wx-search-keyboard.png wx-seeded-keyboard.png
same wx/wx-search-me.png wx-seeded-search.png
same wx/wx-search-memos.png wx-seeded-memos.png
count wx/wx-search.log '^wx: refresh n=' 6

# WxOS's low battery (docs/wxos.md, "The low battery"): the alert in the
# dialog box at 10%, once; the battery's sleep at 3%, straight to deep
# sleep, its sleep screen saying why; and the wake refused while the
# battery is still down and not charging. On a blank flash, left blank.
rm -rf "$OUT/wx/battery-flash" "$OUT/wx/battery-flash.rtc-memory"
runin wx x4sim-wx wx-battery-low-1 --battery 12 --flash-dir "$OUT/wx/battery-flash" --wait-timeout-ms 70000
same wx/wx-battery-low.png wx-seeded-battery-low.png
count wx/wx-battery-low-1.log '^wx: dialog open key=low_battery ' 1
count wx/wx-battery-low-1.log '^wx: battery low ' 1
count wx/wx-battery-low-1.log '^wx: battery critical percent=3 ' 1
count wx/wx-battery-low-1.log '^wx: sleep cause=battery press=none held_ms=0 stage=deep .* battery=3 charging=0 ' 1
count wx/wx-battery-low-1.err ' deep_sleep ' 1
runin wx x4sim-wx wx-battery-low-2 --splash --battery 2 --flash-dir "$OUT/wx/battery-flash"
count wx/wx-battery-low-2.log '^wx: splash ' 0
count wx/wx-battery-low-2.log '^wx: wake refused reason=battery battery=2 charging=0$' 1
count wx/wx-battery-low-2.log '^wx: refresh ' 0
count wx/wx-battery-low-2.err ' deep_sleep full_refreshes=0 fast_refreshes=0' 1
if [ -e "$OUT/wx/battery-flash" ]; then
  echo "FAIL  wx/battery-flash was written; WxOS must leave a blank partition blank"
  failures=$((failures + 1))
else
  echo "pass  wx/battery-flash is still blank"
fi

# --- Packaging ----------------------------------------------------------------

# package.sh refuses a build whose id is not the tree's (a stale build).
./scripts/test_check_build_is_current.sh || failures=$((failures + 1))

if [ "$failures" -ne 0 ]; then
  echo "$failures failure(s). Output in $OUT"
  exit 1
fi
echo "all simulator checks passed. Output in $OUT"
