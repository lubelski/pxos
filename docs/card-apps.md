# Card apps

Small apps that live on the microSD card as text files. PxOS finds them,
puts them on the launcher among its own, draws what they say to draw, and
keeps what they ask to have kept. Nothing needs to be built or flashed: an
app is a folder of one or two files, written in any text editor.

There are two kinds:

- **A list of records:** contacts, expenses, books lent. You write which
  fields a record has, and PxOS makes the list, the pages, the forms and
  the categories, and keeps the records ([A list of
  records](#a-list-of-records)). It needs no programming.
- **A script:** a screen of your own, with a value, words, buttons and
  menus ([A script](#a-script)).

Either way an app is a folder in `pxos/apps` on the card. Its name is 1 to
16 of `a` to `z`, `0` to `9` and `-`. Each of its files is at most 16 KB, and
the launcher shows 16 apps. Three to start from are in [apps/](../apps):
Contacts and Expenses, which are lists, and Counter, a script.

## A list of records

Contacts is the folder `pxos/apps/contacts`, with one file in it, `app.txt`:

```
pxos-app: 1
name: Contacts
category: Main

one: contact
categories: Personal, Work

field: first text "First name"
field: last text "Last name"
field: company text
field: mobile phone
field: work phone
field: home phone
field: email text
field: street text
field: city text
field: note note

title: last, first or company
list: title, mobile or work or home
sort: title
```

That is the whole app: a list with a category picker and New, a page for
each contact, a form to change it, and Delete.

### Fields

Each `field:` line is a key, a type, and a label in quotes if the key will
not do as one. The key is small letters, figures and `-`. It is what the
field is called in the record's file, so it is worth getting right at the
start. An app has up to 24 fields.

| Type | Is | On the form |
|---|---|---|
| `text` | Words, on one line, up to 200 characters. | Typed. |
| `phone` | The same. | Typed, with the keyboard on its numbers. |
| `number` | A number. `number 2 decimals` shows it with two. | Typed, with the keyboard on its numbers. |
| `date` | A day. `date today` starts a new record with today's. | Today, Choose date… or No date. |
| `choice Meal, Travel, Other` | One of 2 to 16 words. A new record has the first. | A list. |
| `yes-no` | Yes or no. A new record has no. In the list it is a box, ticked there. | No and Yes. |
| `note` | Text of any length, up to 4,000 characters. One at most. | The memo editor. |

### The other lines

| Line | Says |
|---|---|
| `one: expense` | The word for one record: New Expense, Delete Expense…. Without it, "record". |
| `categories: Trips, Office` | The records have categories, starting with these. A person can then add, rename and delete them, so later changes to this line do nothing. `categories:` alone starts with none. |
| `title: last, first or company` | What a record is called: these fields, joined by commas. After `or` is what to use when those are empty. Without the line, the first field. |
| `list: claimed, date, title, amount` | The list's columns, up to five, left to right. The title takes the room the rest leave. `mobile or work` is a column with the first of those that is not empty. Without the line, the title alone. |
| `sort: date reverse, title` | The list's order: by the first, and by the next where two are the same. Records with nothing there come last. Without the line, the order they were made in. |

### How it is used

A tap on a record opens its page, which shows what is in it. A tap on
anything there opens the form at that field, and Edit opens the whole form.
Done goes back to the list. Everything is saved when the record is left,
whichever way that is. A new record left as it began is not kept.

With the keyboard open over the list, a letter goes to the first record
that begins with it. Up and Down turn pages, and the 5-way navigator moves
over the list.

### A total, or another line at the list's foot

If the folder also has a `main.lua`, its function `footer()` gives a line
of text that goes beside New. `records()` is for going over the records on
the list, in its order. Expenses, in [apps/expenses](../apps/expenses):

```lua
function footer()
  local sum = 0
  for r in records() do sum = sum + (r.amount or 0) end
  return string.format("Total %.2f", sum)
end
```

Each `r` has the record's fields by their keys: a number field is a number,
or nil when it is empty; a yes-no is true or false; and the rest are text,
a date being "2026-12-05". A key with a `-` is read as `r["paid-to"]`. The
line is asked for again when the list changes. The rest of [what a script
can use](#what-a-script-can-use) is there too, but for the parts of a
screen.

If the script goes wrong an alert says where, and the app goes on without
it until it is next opened.

### Changing one later

Records are kept apart from the app, so its `app.txt` can be changed at any
time:

- **A field added** is empty in the records there are.
- **A field taken out** is no longer shown. What records have in it is
  kept, and shows again if the field is put back.
- **A field renamed** needs to say what it was, or its records will look
  empty: `field: mobile was cell phone` is the field that used to be
  `cell`. Each record is written under the new key when it is next changed.
- **A choice taken out** stays in the records that have it, until they are
  given another.
- **The folder renamed** is another app, with no records. Rename it back and
  they are there.

### Where the records are

In the device's own memory, as memos and tasks are, and not on the card
with the app. So they get what memos and tasks get: a text file each on the
card, in `pxos/card-contacts` for Contacts; snapshots and Restore; Import of
files changed or made on a computer; and the Mac's backup. Taking the card
out, or deleting the app, loses none of them
([storage.md](storage.md#card-apps-records)).

A record made on a computer is a text file in that folder with its fields,
and a blank line before its note if it has one:

```
first: Ada
last: Example
mobile: 555-0142
category: Work

Prefers a letter to a call.
```

Preferences > Storage > Import… brings it in.

## A script

Counter is `pxos/apps/counter`, and holds two files.

`app.txt` says what it is:

```
pxos-app: 1
name: Counter
category: Utilities
preference: step "Step" 1, 5, 10
```

`main.lua` says what it does, in [Lua 5.4](https://www.lua.org/manual/5.4/):

```lua
-- Counter: a number, and buttons that change it by Preferences' step.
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
changes. It draws the screen, and nothing is drawn when nothing on it
changed. When the app is left, all of it is gone from memory.

## app.txt

The first line is `pxos-app: 1`, the format. The other lines can come in any
order. A line that starts with `#` is a comment.

| Line | Says |
|---|---|
| `name:` | What the app is called, up to 24 characters. Without one it goes by its folder. |
| `category:` | The launcher's category it starts in. Without one, or with one the launcher does not have, it is Unfiled. App > Category… moves it, as any app, and from then on this line is not asked. |
| `preference:` | A choice for its Preferences: a key (small letters and figures), a label in quotes if the key is not it, and two to eight choices, the first its default. Up to eight such lines. |
| `field:`, `one:`, `categories:`, `title:`, `list:`, `sort:` | A [list of records](#a-list-of-records). |

An app written for a later format is on the launcher like any other, and
opening it says it needs a newer PxOS.

## What a script can use

**Parts.** `view()` returns a `screen`, which holds these in its order, down
the middle of the screen. Each text is at most 200 bytes, and what does not
fit on the screen is left off.

| Part | Shows |
|---|---|
| `big { value, unit = "am", caption = "words" }` | A value in large figures, a unit beside it and a line under it. `big(5)` will do. One at most. |
| `text "words"` | Words, wrapped. |
| `buttons { { "Label", function }, … }` | Up to six buttons in the lower left. A tap calls the function. |
| `screen { …, menus = { { "Title", { "Item", function }, … }, … } }` | Up to four menus of six items. PxOS adds Preferences… and About to Options, and an Options to a screen that has none. |

Parts have no sizes, places or fonts to set: they follow the font the person
chose, held any way.

**State.** `state` is a table that is kept from one opening to the next, and
through a restart. It holds text, numbers, and true or false, by name, 4,000
bytes in all: `state.n = 12`.

**Preferences.** `pref.step` is the word chosen for the preference `step`,
as text.

**Records.** `records()` goes over those on the list, in an app that has
some ([above](#a-total-or-another-line-at-the-lists-foot)).

**The clock.** `clock()` gives the device's time as a table, or nil while
the clock is not set: `time` ("9:41"), `ampm`, `date` ("Sunday, 29 November
2026"), and as numbers `year`, `month`, `day`, `hour` (0 to 23), `minute` and
`weekday` (0 for Sunday).

**Lua's own** `string`, `table` and `math`, and the plain functions such as
`pairs` and `tostring`. There is no reading of files, no network and no
loading of other code, and no `pcall`, `setmetatable`, `print`, `table.move`
or `string.dump`.

## When one goes wrong

It ends, with an alert on the launcher that names the file and, when there
is one, the line. The rest of PxOS goes on, and what the app had kept is as
it was. So it goes for a mistake in either file, for a part given something
it does not take ("big has no 'units'"), for a script that runs for more than
two seconds or a million steps, and for one that takes more than 256 KB.
An app that is a list does not open while its app.txt is wrong, and goes on
without its script when that is. Its records are safe either way.

## What it keeps, and where

An app's records are [above](#where-the-records-are). Its `state` and its preferences are in the device's store, not on the card, one
record per app in the collection `app-state`
([storage.md](storage.md)). So they are in the text copy on the card
(`pxos/app-state`), in snapshots and Restore, and in the Mac's backup, and
taking the card out or deleting the app loses none of it. An app put back
goes on from where it was. They are written when the app is left, when the
device sleeps, and when Preferences closes with OK.

```
app: counter
pref-step: 5

n = 12
```

## On the launcher

A card app is among PxOS's own, A to Z, in its category. It has no icon yet,
so it gets a card with its first letter. One with the same name as another is
beside it, PxOS's own first: PxOS never takes one for the other, since what
it knows a card app by is its folder.

The list of apps is read from the card:

- **at boot,** once the first screen is up. That screen has the apps as they
  last were, from the device's own memory, so boot does not wait for the card
  and nothing moves unless the card has changed;
- **at every wake,** once the card has been checked, the launcher staying as
  it was until then;
- **when the card comes or goes,** as PxOS finds it has: Eject and Use card
  in Preferences > Storage, or a check that finds it in or out. Nothing tells
  PxOS that a card has been pulled or put in, so either way a sleep and a wake
  is what makes it look;
- **after Drive,** which comes back by a restart.

An app that is open when the card goes stays open.

PxOS lists, reads and names nothing on the card for this but `pxos/apps`, and
in it only those two files.

## Trying one

**In the simulator**, no device: `./scripts/run_card_app.sh apps/counter`
opens the app and saves its screen in `dist/card-app/`. A file of steps after
it goes on from there ([simulator.md](simulator.md)):

```
200:TAP:227,676
0:WAIT:^ui: shown screen=card:
0:SHOT:after-plus.png
```

**On the device**, by putting the card in a computer, or by Drive, or over
the cable in [Developer mode](developer-mode.md):

```
python3 scripts/card_apps_steps.py apps/counter > steps.txt
.pio-core/penv/bin/python scripts/device.py --steps steps.txt
```

Then `dev open counter` opens it. `dev apps` lists those found, `dev apps
remove counter` takes one off, and `dev apps forget counter` deletes its
state and preferences, never its records. An app that is open when its files change goes on as it was until it is
opened again.

Opening one logs `ui: open card_app=counter`, and leaving it logs the longest
any call into it took, the most memory it had and how much of its stack it
never used:

```
ui: card app=counter closed why=left longest_ms=7 lua_peak=20103 stack_free=94872
```

## How it is built

| Piece | Where |
|---|---|
| The apps on the card, and app.txt | `src/ui/card_apps.*` |
| What app.txt says of fields, and records as an app shows them | `src/ui/card_fields.*` |
| The list, a record's page and its form | `src/ui/app_records.cpp` |
| Where records are kept | `src/store/card_records.*` ([storage.md](storage.md#card-apps-records)) |
| The script: Lua, its limits, what it can call | `src/ui/script_vm.*`, over `third_party/lua/` |
| What an app keeps | `src/ui/card_state.*` |
| The launcher's list, opening, leaving, preferences | `src/ui/app_cards.cpp` |
| The screen: laying out, drawing, taps | `src/ui/app_script.cpp` |
| `dev apps put` and `remove` | `src/dev/dev_apps.*` |
| Tests | `test/host/test_ui_cards.h`, `test_ui_records.h` and `test_card_records.cpp`, `sim/scenarios/ui-card-apps.txt` and `ui-card-records-*.txt`, the broken apps in `test/apps/` |

Lua runs on a task of its own, with a 96 KB stack in PSRAM and one 256 KB
block of PSRAM for memory, made when an app is opened and given back whole.
The UI's task waits for each call. So a script can use up neither the UI's
stack nor the device's memory. Steps and time are counted in Lua's loops and,
by the patches in `third_party/lua/VENDORED.md`, in its library's. A call
none of that stops would be ended with its task after four seconds. Nothing
known gets there, so in Developer mode a script has `stuck()`, which does,
and `test/apps/bad-stuck` tries it.

A card app's category is filed under `card-<folder>` in the launcher's
categories, so its folder's name can never be one of PxOS's own apps'.

Asleep in a card app, the device wakes to it, except from deep sleep, which
wakes to the launcher.
