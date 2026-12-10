# Card apps

Small apps that live on the microSD card as text files. PxOS finds them,
puts them on the launcher among its own, draws what they say to draw, and
keeps what they ask to have kept. Nothing needs to be built or flashed: an
app is a folder of two files, written in any text editor.

So far an app can show a value, some words and some buttons, with menus and
preferences. Apps that keep a list of records come next.

## Making one

An app is a folder in `pxos/apps` on the card. Its name is 1 to 16 of `a`
to `z`, `0` to `9` and `-`. Counter, in [apps/counter](../apps/counter) here,
is `pxos/apps/counter`, and holds two files.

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

Each of the two files is at most 16 KB, and the launcher shows 16 apps.

## app.txt

The first line is `pxos-app: 1`, the format. The other lines can come in any
order. A line that starts with `#` is a comment.

| Line | Says |
|---|---|
| `name:` | What the app is called, up to 24 characters. Without one it goes by its folder. |
| `category:` | The launcher's category it starts in. Without one, or with one the launcher does not have, it is Unfiled. App > Category… moves it, as any app, and from then on this line is not asked. |
| `preference:` | A choice for its Preferences: a key (small letters and figures), a label in quotes if the key is not it, and two to eight choices, the first its default. Up to eight such lines. |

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

## What it keeps, and where

`state` and the preferences are in the device's store, not on the card, one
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
remove counter` takes one off, and `dev apps forget counter` deletes what it
kept. An app that is open when its files change goes on as it was until it is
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
| The script: Lua, its limits, what it can call | `src/ui/script_vm.*`, over `third_party/lua/` |
| What an app keeps | `src/ui/card_state.*` |
| The launcher's list, opening, leaving, preferences | `src/ui/app_cards.cpp` |
| The screen: laying out, drawing, taps | `src/ui/app_script.cpp` |
| `dev apps put` and `remove` | `src/dev/dev_apps.*` |
| Tests | `test/host/test_ui_cards.h`, `sim/scenarios/ui-card-apps.txt`, the broken apps in `test/apps/` |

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
