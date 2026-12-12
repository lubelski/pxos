# Card apps

A card app is a small app of your own for PxOS: a folder of text files on
the microSD card. There is nothing to build or flash. This page is all you
need to write one, and all an AI assistant needs: give it this page and say
what the app should do.

There are two kinds:

- **[A list of records](#a-list-of-records):** contacts, expenses, books
  lent. You write which fields a record has, and PxOS makes the list, the
  pages, the forms and the categories, and keeps the records. It needs no
  programming.
- **[A script](#a-script):** a screen of your own, with a value, words,
  buttons and menus, in Lua.

## Where it goes

Each app is a folder in `pxos/apps` on the card:

| File | Is |
|---|---|
| `pxos/apps/loans/app.txt` | What the app is called, and its fields if it is a list. |
| `pxos/apps/loans/main.lua` | Its script. A list need not have one. |
| `pxos/apps/loans/icon.txt` | [Its icon](#an-icon), if you draw one. |

The folder's name is 1 to 16 of `a` to `z`, `0` to `9` and `-`. PxOS knows
the app by it, so choose it once. Each file is plain text, at most 16 KB.

To get it there, either open Drive on the launcher, which shows the card on a
computer as a USB drive; or choose Eject in Preferences > Storage, put the
card in a computer, and choose Use card when it is back. The app is then on
the launcher, A to Z among PxOS's own.

In [apps/](../apps) are three to start from: Contacts and Expenses, which
are lists, and Counter, a script. Copy a folder, rename it, and change it.

## A list of records

This is a whole app, the file `pxos/apps/loans/app.txt`:

```
pxos-app: 1
name: Loans
category: Main

one: loan
field: book text
field: to text "Lent to"
field: since date today
field: back yes-no "Given back"
field: note note

title: book
list: back, title, to
sort: back, since
```

It has a list with New, a page for each loan, a form to change it, and
Delete.

### Fields

Each `field:` line is a key, a type, and a label in quotes if the key will
not do as one. The key is small letters, figures and `-`, and it is what the
field is called wherever the record is kept, so get it right at the start.

| Type | Is | On the form |
|---|---|---|
| `text` | Words, on one line. | Typed. |
| `phone` | The same. | Typed, with the keyboard on its numbers. |
| `number` | A number. `number 2 decimals` shows it with two. | Typed, with the keyboard on its numbers. |
| `date` | A day. `date today` starts a new record with today's. | Today, Choose date… or No date. |
| `choice Meal, Travel, Other` | One of 2 to 16 words. A new record has the first. | A list. |
| `yes-no` | Yes or no. A new record has no. In the list it is a box, ticked there. | No and Yes. |
| `note` | Text of any length. One at most. | The memo editor. |

### The other lines

| Line | Says |
|---|---|
| `one: expense` | The word for one record: New Expense, Delete Expense…. Without it, "record". |
| `categories: Trips, Office` | The records have categories, starting with these. A person can then add, rename and delete them, so later changes to this line do nothing. `categories:` alone starts with none. |
| `title: last, first or company` | What a record is called: these fields, joined by commas. After `or` is what to use when those are empty. Without the line, the first field. |
| `list: claimed, date, title, amount` | The list's columns, up to five, left to right. The title takes the room the rest leave. `mobile or work` is a column with the first of those that is not empty. Without the line, the title alone. |
| `sort: date reverse, title` | The list's order: by the first, and by the next where two are the same. Records with nothing there come last. Without the line, the order they were made in. |

### Using it

A tap on a record opens its page. A tap on anything there opens the form at
that field, and Edit opens the whole form. There is no Save: a record is
saved whichever way it is left. A new one left as it began is not kept.

A list with no records says so in the middle: "Nothing in Contacts", by the
app's name, or "Nothing in Work" with a category shown. That is PxOS's doing.
An app that is a script draws its own screen, and says so itself.

### A line at the list's foot

If the folder also has a `main.lua`, its function `footer()` gives a line of
text that goes beside New, asked for again when the list changes. Expenses
has one much like this:

```lua
function footer()
  local sum = 0
  for r in records() do sum = sum + (r.amount or 0) end
  return string.format("Total %.2f", sum)
end
```

`records()` goes over the records on the list, in its order. Each has its
fields by their keys: a number is a number, or nil when it is empty; a
yes-no is true or false; and the rest are text, a date being "2026-12-05".
A key with a `-` is read as `r["paid-to"]`.

### Changing it later

Records are kept on the device, apart from the app, so change `app.txt`
whenever you like:

- **A field added** is empty in the records there are. **One taken out** is
  no longer shown, but is kept, and shows again if it is put back.
- **A field renamed** must say what it was, or its records will look empty:
  `field: mobile was cell phone` is the field that used to be `cell`.
- **A choice taken out** stays in the records that have it.
- **The folder renamed** is another app, with no records. Rename it back and
  they are there.

### Its records on a computer

They are with your memos and tasks in the device's own memory, and get what
those get: a text file each on the card, in `pxos/card-loans` for Loans;
snapshots and Restore; Import; and the Mac's backup. Taking the card out, or
deleting the app, loses none of them.

You can make one there too. It is a text file with the record's fields, and
a blank line before its note if it has one:

```
book: A Field Guide to Placeholders
to: Ada Example
since: 2026-12-05

She has the second edition too.
```

Preferences > Storage > Import… brings it in.

## A script

Counter is `pxos/apps/counter`. Its `app.txt`:

```
pxos-app: 1
name: Counter
category: Utilities
preference: step "Step" 1, 5, 10
```

and its `main.lua`, in [Lua 5.4](https://www.lua.org/manual/5.4/):

```lua
state.n = state.n or 0

local function add(sign)
  return function() state.n = state.n + sign * tonumber(pref.step) end
end

local function reset() state.n = 0 end

function view()
  return screen {
    menus = { { "Options", { "Reset", reset } } },
    big { state.n },
    buttons { { "−", add(-1) }, { "+", add(1) } },
  }
end
```

PxOS runs the file when the app is opened, then calls `view()` for what to
show: at the start, after each button and menu item, and as the minute
changes. When the app is left, all of it is gone from memory but `state`.

**Parts.** `view()` returns a `screen`, which holds these in its order, down
the middle of the screen. They have no sizes, places or fonts to set. What
does not fit is left off.

| Part | Shows |
|---|---|
| `big { value, unit = "am", caption = "words" }` | A value in large figures, a unit beside it and a line under it. `big(5)` will do. |
| `text "words"` | Words, wrapped. |
| `buttons { { "Label", function }, … }` | Buttons in the lower left. A tap calls the function. |
| `screen { …, menus = { { "Title", { "Item", function }, … }, … } }` | Menus. PxOS adds Preferences… and About to Options, and an Options to a screen that has none. |

**What else there is,** here and in a list's script:

| | |
|---|---|
| `state` | A table kept from one opening to the next, and through a sleep or a restart: text, numbers, and true or false, by name. Anything else in it is an error. |
| `pref.step` | The word chosen for the preference `step`, as text. |
| `clock()` | The time, or nil while the clock is not set: `time` on the device's clock ("9:41" on the 12-hour clock, "21:41" on the 24-hour one), `ampm` ("am" or "pm" on the 12-hour clock, nil on the 24-hour one), `date` ("Sunday, 29 November 2026"), and as numbers `year`, `month`, `day`, `hour` (0 to 23), `minute` and `weekday` (0 for Sunday). |
| `records()` | [A list's records](#a-line-at-the-lists-foot). |
| Lua's own | `string`, `table` and `math`, and plain functions such as `pairs` and `tostring`. |

There is no reading of files, no network, no loading of other code, and no
`pcall`, `setmetatable`, `print`, `table.move` or `string.dump`.

## app.txt, for either kind

The first line is `pxos-app: 1`, the format. The rest can come in any order,
and a line that starts with `#` is a comment.

| Line | Says |
|---|---|
| `name:` | What the app is called. Without one it goes by its folder. |
| `category:` | The launcher's category it starts in. Without one, or with one the launcher does not have, it is Unfiled. App > Category… on the launcher moves it, and from then on this line is not asked. |
| `preference:` | A choice for its Preferences: a key (small letters and figures), a label in quotes if the key is not it, and two to eight choices, the first its default. |
| `field:`, `one:`, `categories:`, `title:`, `list:`, `sort:` | A [list of records](#a-list-of-records). |

## An icon

`icon.txt` is a picture in text: 60 lines of 60, a `#` for each black pixel
and a `.` for each white one. Without it the app has a card with its first
letter. These are the first 20 lines of Contacts':

```
............................................................
............................................................
............................................................
............................................................
............................................................
............................................................
............................................................
............................................................
........############################################........
......################################################......
.....##################################################.....
....####################################################....
....####............................................####....
...####..............................................####...
...####..............................................####...
...####..............................................####...
...####............####..............................####...
...####..........########............................####...
...####.........##########...........................####...
...####.........##########.........#.#.#.#.#.#.#.....####...
```

PxOS's own icons are drawn on the same 60 by 60. To look like one of them,
draw lines 4 pixels wide with rounded outer corners, about 50 pixels across,
in the middle. Make one part gray, which is `#` and `.` by turns, offset on
every other line, and keep solid black for small marks. The easiest start is
a copy of one in [apps/](../apps).

## When something is wrong

- **The app does not open, or it stops.** An alert on the launcher names the
  file, the line, and what is wrong with it. The rest of PxOS goes on, and
  what the app had kept is as it was. Fix the file and open it again.
- **A list's script is wrong.** An alert says so, and the list goes on
  without its foot until it is next opened.
- **The icon is still a letter.** Choose About in the app's Options menu: it
  says what is wrong with `icon.txt`, and the line.
- **The app is not on the launcher.** Is the card in (Preferences >
  Storage)? Does the launcher show another category? Is the folder in
  `pxos/apps`, with a name as [above](#where-it-goes), and is its file
  `app.txt`, not `app.txt.txt` or `app.rtf`? If the card was just pulled out
  and put back, press the power button twice: PxOS looks at it when it wakes.

## Trying one without the device

With this repository on a Mac, `./scripts/run_card_app.sh apps/counter`
opens the app in the simulator, saves its screen and the launcher's in
`dist/card-app/`, and says what is wrong if anything is. A file of steps
after it goes on from there ([simulator.md](simulator.md)):

```
200:TAP:227,676
0:WAIT:^ui: shown screen=card:
0:SHOT:after-plus.png
```

In [Developer mode](developer-mode.md) an app also goes to the device over
the cable:

```
python3 scripts/card_apps_steps.py apps/counter > steps.txt
.pio-core/penv/bin/python scripts/device.py --steps steps.txt
```

Then `dev open counter` opens it, `dev apps` lists those found, `dev apps
remove counter` takes one off, and `dev apps forget counter` deletes its
state and preferences, never its records. An app that is open when its files
change goes on as it was until it is opened again.

## Limits

| | At most |
|---|---|
| Apps on the launcher | 16 |
| A file | 16 KB |
| An app's name | 24 characters |
| Preferences | 8, of 8 choices |
| Fields | 24 |
| What is typed in a field | 200 characters |
| A note | 4,000 characters |
| On a script's screen | 8 parts, one of them `big`; 6 buttons; 4 menus of 6 items; 200 bytes in each text |
| `state` | 4,000 bytes |
| A script's memory | 256 KB |
| A script's turn (`view()`, a button, `footer()`) | 2 seconds, or a million steps |

## How it works

The rest is for those who work on PxOS.

**When the card is read.** The launcher's first screen has the apps and
icons as they last were, from the device's own memory: the list in NVS
(`card-apps`), the icons in `/store/app-icons.bin`. So a boot does not wait
for the card, and nothing moves unless the card has changed. The card is
read after that, an app a pass of the loop; after the card has been checked
at a wake, the launcher staying as it was until then; and when the card
comes or goes, as PxOS finds it has. An app open when the card goes stays
open. Nothing on the card is listed, read or named for this but `pxos/apps`,
and in it those three files.

**Through a sleep.** What an app keeps, the record on show, and where it is
(`as-card` in NVS) are saved as the device goes to sleep. A wake is back
there, from a deep sleep too ([power.md](power.md#back-to-a-card-app)). If
the card is then out, or the app gone or broken, it is to the launcher, and
nothing is said.

**What is kept.** An app's records are the collection `card-<folder>`
([storage.md](storage.md#card-apps-records)). Its `state` and preferences
are a record in the collection `app-state`, so they are in the text copy on
the card (`pxos/app-state`), snapshots, Restore and the Mac's backup. They
are written when the app is left, when the device sleeps, and when its
Preferences closes with OK:

```
app: counter
pref-step: 5

n = 12
```

A card app's launcher category is filed under `card-<folder>`, so its
folder's name can never be one of PxOS's own apps'. One with the same name
as another is beside it, PxOS's own first. One written for a later format is
on the launcher like any other, and opening it says it needs a newer PxOS.

**Lua** runs on a task of its own, with a 96 KB stack in PSRAM and one 256 KB
block of PSRAM for memory, made when an app is opened and given back whole.
The UI's task waits for each call. So a script can use up neither the UI's
stack nor the device's memory. Steps and time are counted in Lua's loops and,
by the patches in `third_party/lua/VENDORED.md`, in its library's. A call
none of that stops would be ended with its task after four seconds. Nothing
known gets there, so in Developer mode a script has `stuck()`, which does,
and `test/apps/bad-stuck` tries it.

Leaving an app logs the longest any call into it took, the most memory it
had and how much of its stack it never used:

```
ui: card app=counter closed why=left longest_ms=7 lua_peak=20103 stack_free=94872
```

| Piece | Where |
|---|---|
| The apps on the card, app.txt and icon.txt | `src/ui/card_apps.*` |
| What app.txt says of fields, and records as an app shows them | `src/ui/card_fields.*` |
| The list, a record's page and its form | `src/ui/app_records.cpp` |
| Where records are kept | `src/store/card_records.*` |
| The script: Lua, its limits, what it can call | `src/ui/script_vm.*`, over `third_party/lua/` |
| What an app keeps | `src/ui/card_state.*` |
| The launcher's list, opening, leaving, preferences, and through a sleep | `src/ui/app_cards.cpp` |
| The screen: laying out, drawing, taps | `src/ui/app_script.cpp` |
| `dev apps put` and `remove` | `src/dev/dev_apps.*` |
| Tests | `test/host/test_ui_cards.h`, `test_ui_records.h` and `test_card_records.cpp`, `sim/scenarios/ui-card-*.txt`, the broken apps in `test/apps/` |
