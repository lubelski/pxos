# Calc

Calc is a pocket calculator in the spirit of Palm OS's Calculator: a
display over a keypad of big keys, chained operations, a memory, and
Recent Calculations. There was no design round for it: the owner asked for
"basic version" of it and left the calls to the build (2026-11-30). The
renders in its pull request are the review.

The screens are written by the host tests as `ui-mono-calc*.png` and
`ui-gray4-calc*.png` (`./scripts/host_test.sh dist/screens`), and by the
simulator's `ui-calc` case in `dist/sim/mono/` and `dist/sim/gray4/`.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| The arithmetic | `src/ui/calc.h`, `calc.cpp` | `Calc`: the keys, chaining, repeat =, %, the memory, Error, rounding to 12 digits, the display's number, the tape, the saved state. No drawing. |
| The screen | `src/ui/app_calc.cpp` | The display and keypad, upright and turned, the docked keyboard's keys, Recent Calculations, where Calc was left (`as-calc`). |
| Fonts | `src/ui/fonts.h` ([fonts.md](fonts.md)) | Bold for the keys (Large Bold until 2026-12-03), Digits Medium for the display, Standard for Recent Calculations. Until 2026-12-01, cuts of Inter. |
| Tests | `test/host/test_ui_calc.h` (part of `test_ui.cpp`), `sim/scenarios/ui-calc.txt` | |

## What it does

- **The display** is a framed field across the top, the number at its
  right in Digits Medium (until 2026-12-01, Inter Bold 48). An "M" at its top left while the memory is not
  0, and the operation waiting for its second number at its lower left
  (`+`, `−`, `×`, `÷`). A number too wide for it (a long negative
  number turned beside the keyboard) is drawn in the keys' Bold, as is the
  waiting operation.
- **The keypad**, four across and six down upright, as Palm's had them:
  MC MR M− M+, then C CE % ÷, then 7 8 9 ×, 4 5 6 −, 1 2 3 +, and
  0 . +/− =. Each key fills its cell less 4 px each side, outlined, with
  = filled black as the main key. The whole cell is the key's: a tap in
  the gap between two keys is the key whose cell it is in. Each key that
  changes the display is one fast refresh; one that changes nothing (a
  thirteenth digit, a second point) asks for none.
- **Turned, and above the keyboard,** the keys are six across and four
  down, the digits as a numeric keypad with the memory column on its
  left and C, CE, % and = on its right: whichever of the two arrangements
  gives the bigger keys by their shorter side is used, so turned (beside
  the bar, or beside the keyboard's strip) and upright above the
  keyboard are six by four, and upright with the keyboard closed four by
  six. Upright the keys are 106 x 83 px; above the keyboard 68 x 66;
  turned 108 x 72; beside the strip 66 x 72. The display is 88 px tall
  upright and 76 px where the area is short.

## The arithmetic

As a pocket calculator, not as an algebraic one:

- **Left to right.** `2 + 3 × 4 =` is 20: the waiting `2 + 3` is worked
  out when `×` is pressed, and the display shows 5. An operation pressed
  right after another replaces it (`2 + × 3 =` is 6).
- **= repeats** the last operation: `2 + 3 = =` is 8. A number typed after
  = and then = again repeats it on that number (`2 + 3 = 7 =` is 10). An
  operation with no second number takes the first again: `5 + =` is 10.
  A digit after = starts a new calculation.
- **%** is a share of the first number with + and −: `200 + 10 %` shows
  20, and = makes 220. With × and ÷ it is the number over 100
  (`50 × 10 % =` is 5); alone, the number over 100.
- **+/−** changes the sign of the number being typed, or of the number
  shown, which then becomes the second number (`5 + +/− =` is 0).
- **C** clears everything but the memory. **CE** clears the number being
  typed, to 0, keeping what waits (`5 + 3 CE 4 =` is 9).
- **The memory.** M+ adds the number shown to it, M− takes it away, MR
  brings it back as the number being entered, MC clears it. After M+ or
  M− the next digit starts a new number.
- **Error.** Division by zero, or a result of 1e100 or more, shows
  "Error". Every key but C then does nothing, as the coordinator's brief
  asked; C keeps the memory.
- **Twelve digits.** A number is typed with at most 12 digits, and every
  result is rounded to 12 significant digits before it is kept, so
  `0.1 + 0.2 =` is 0.3 (not 0.30000000000000004), `1 ÷ 3 × 3 =` is 1, and
  the roundings do not add up along a chain. Inside, numbers are IEEE
  doubles; the rounding goes through `printf`'s `%.11e` and back.
- **The display holds twelve digits**, as a 12-digit pocket calculator's
  does. A number below 1 spends a digit on each zero after the point:
  `1 ÷ 3` shows 0.33333333333, `1 ÷ 7 ÷ 1000` 0.00014285714. From 12
  digits before the point (1e12), or below 0.00001, it shows an exponent
  and 8 significant digits: `1.2345679e12`, `2.5e−8`.

## Menus

- **Options:** Recent Calculations… and About. No Preferences…: Calc has
  no preferences of its own.
- **Recent Calculations…** shows the last ten calculations, one line per
  =, as they were keyed (`12 + 7 × 3 = 57`, `8 ÷ 0 = Error`), the newest
  at the bottom, right-aligned as a tape. The dialog is as tall as its
  lines (at least three), standing where every dialog does
  ([layout.md](layout.md#dialogs)), and shows as many as fit. A line too long for it
  loses its start to an ellipsis. OK closes it. The tape is kept in
  memory only: a restart or a deep sleep empties it.
- **No Edit menu.** The coordinator's brief asked for Copy and Paste "if
  there is a clipboard". There is none: Memos' Edit items all opened "Not
  implemented" (and went on 2026-12-01). A Copy that only Calc could paste would be a clipboard of
  one app, so Edit is left out until the organizer has one.

## The docked keyboard

The Keyboard control opens it on Calc as on any screen, and on Calc it
opens on its numbers. The keypad is laid out again above it (six by
four). What it types: the digits; `.` and `,` as the point; `+`, `-`,
`*` (and `x`), `/`, `=`, `%`; Return as =; Delete as the last digit typed
away (Back, which the keypad has no key for); and `c` as C. Other keys do
nothing. Turned, the strip types the same.

## Where Calc was left

Calc keeps its place as the other apps do
([launcher.md](launcher.md#where-each-app-was-left)), in `as-calc`, 38
bytes: seven 32-bit words, `Calc::save()`.

| Word | What |
|---|---|
| 0, 1 | The number shown, as the 64 bits of a double. |
| 2, 3 | The first number while an operation waits; else the second number = repeats. |
| 4, 5 | The memory. |
| 6 | The operation waiting (bits 0 to 2), the one = repeats (3 to 5), whether a number was being typed (6), whether the number shown is a new second number (7), whether the last key was = (8), Error (9). |

It is written when Calc is left (Home, another app, sleep, Restart) and
only when it changed, and read when Calc opens: from the launcher, and
after a deep sleep's wake (screen 8 in the sleep record). A number being
typed goes on being typed from its digits, though a point typed last
("12.") comes back as 12. The tape is not kept.

## Log lines

| Line | When |
|---|---|
| `ui: calc key=7 display="7" pending=none memory=0 from=tap` | Each key, from the keypad (`from=tap`) or the docked keyboard (`from=keyboard`). Keys are named `0` to `9`, `point`, `plus`, `minus`, `times`, `divide`, `equals`, `c`, `ce`, `negate`, `percent`, `mc`, `mr`, `m_plus`, `m_minus`, `back`. |
| `ui: calc tape "12 + 7 * 3 = 57"` | Each line Recent Calculations gains. |
| `ui: dialog open name=calc_tape lines=3` | Recent Calculations…. |
| `ui: app state load app=calc display="4" pending=plus memory=5` | Calc opens. |
| `ui: app state save app=calc ... changed=1 why=home` | Calc is left. |

## Where it departs from the brief

- **No Edit menu** (above).
- **Six by four keys** turned and above the keyboard, not only turned:
  four by six above the keyboard would make the keys 48 px tall.
- **CE does nothing in Error**, as the brief's "Error until C" says; on
  some calculators CE clears it too.

## Limits

- None of this has run on the device. The host tests and the simulator
  run the same code.
- The keys draw no pressed state: a key's press is shown by the display
  changing, in one fast refresh. An inverted key first would cost a second
  refresh per key, as a launcher icon does.
- No square root, no constants, no history kept across a restart.
- The number shown uses Digits Medium, whose figures are all one width,
  so a result's digits no longer shift as it changes (with Inter's
  proportional digits, until 2026-12-01, they did).

## What to try on the device

- Launcher > Calc: `12 + 7 × 3 =` (`ui: calc tape "12 + 7 * 3 = 57"`),
  `0.1 + 0.2 =`, `8 ÷ 0 =` then a digit (nothing) and C.
- Whether the keys are big enough and whether a fast refresh per key keeps
  up with quick tapping (`ui: shown screen=calc ... refresh=fast`).
- The memory's M and the waiting sign in the display: whether they read
  at that size.
- Options > Recent Calculations….
- The Keyboard control on Calc: the numbers, Return as =.
- Turned: the six-by-four keypad.
- Leave Calc mid-calculation, Home, back: it is where it was. After a
  restart too (`ui: app state read app=calc key=as-calc bytes=38
  result=loaded`).
