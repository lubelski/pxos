# The record store and its card copy

Every app keeps its items as records in one store: Memos, Tasks and
Datebook's events now, contacts later. Internal flash holds the one authoritative copy,
one file per app. The microSD card holds a plain-text copy of every record,
one file each, that any computer can read, and snapshots of the whole
store, which a computer can read too. The card is read back into the store
only by Import and Restore in Preferences > Storage, and only after the
person has seen what they will do and said yes.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Records | `src/store/record.h` | A record's parts, ids, the content hash, and the card file's format: writing it, and reading its header back. |
| Collections | `src/store/collection.h` | One app's records in one file in flash: loading, saving, deleting, compaction. |
| Memory | `src/store/memory.h` | Where records' text and the store's tables live: PSRAM on the device (see "Memory"). |
| When compaction runs | `src/store/compaction.h` | Before sleep, or after a minute untouched; never inside a save. |
| Files in flash | `src/store/files.h`, `src/main.cpp` (`LittleFsStoreFiles`) | The folder `/store` in the data partition's littlefs. `MemoryFiles` stands in for it in the tests. |
| The card copy | `src/store/card_copy.h` | What to copy and when (the main loop), and the card I/O (the worker). |
| The worker | `src/store/card_worker.h`, `card_worker_esp32.cpp`, `sim/card_worker.cpp` | A FreeRTOS task on the device; the main loop in the simulator. |
| Card apps' records | `src/store/card_records.h` | A collection for each app on the card that has any, found by what is in flash ([Card apps' records](#card-apps-records)). |
| Snapshots | `src/store/snapshot.h` | The folders' and files' names and text, and which snapshots are kept. |
| Import | `src/store/import.h` | What a person's files become: the text normalised, each file sorted into changed, new or skipped. |
| When, and the steps | `src/store/backups.h` | Snapshots, Import and Restore as work the card copy's worker runs; the store id. |
| Eject and Use card | `src/store/card_copy.h` (`eject`, `useCard`) | |
| The bench | `src/store/bench.h` | The measurement, run over serial. |
| Memos on it | `src/ui/memos.h` | `MemoBook`, and moving the old memo files in. |
| Categories | `src/store/categories.h` | Memos', Tasks' and the launcher's categories, and which launcher category each app is in, kept in `/store/categories.db`; the card form that names a record's category on the card; categories.txt. |
| Tasks on it | `src/ui/tasks.h` | `TaskBook`: a task's fields and body, and what Import and Restore make of a task's file (`normaliseTask`, [tasks.md](tasks.md#on-the-card-a-task-as-a-plain-text-file)). |
| Events on it | `src/ui/datebook.h` | `EventBook`: an event's fields and body, what Import and Restore make of an event's file (`normaliseEvent`), and which events touch a day ([datebook.md](datebook.md)). |
| Preferences > Storage | `src/ui/app.cpp` (`drawStorage`, `drawSnapshots`, `followOp`), `src/ui/storage.h` | Each app's records, the card copy's state, the newest snapshot; Import, Restore, Eject and Use card. |
| The settings file | `src/ui/settings.h` (`settingsText`, `applySettingsText`), `src/ui/app_prefs.h` (`appPrefsText`, `applyAppPrefsText`), `App::settingsFileText()` | The device's settings, then each app's own preferences. |
| Tests | `test/host/test_store.cpp`, `test_backups.cpp`, `test_store_memory.cpp`, `test_ui.cpp`, `sim/scenarios/ui-card-copy-*.txt`, `ui-flash-full-*.txt`, `ui-backups-*.txt`, `ui-migrate.txt`, `ui-bench.txt` | |

Everything in `src/store/` but the worker's task is plain C++, and runs in
the host tests and the simulator unchanged.

## A record

A record is what an app gives the store, plus what the store keeps about it:

| Part | What it is |
|---|---|
| id | 8 lowercase hex digits, random (the chip's random number generator), checked against every id the app's collection holds or has deleted and not yet forgotten. Never 0. |
| v | The app's record version, so a later app can read what an older one wrote. Memos are version 1. |
| rev | 1 on the first save, one more on every save after; a deletion is one more again. |
| hash | A 64-bit FNV-1a hash of the app's fields and the body, exactly as the card file holds them after its store lines. |
| created, modified | From the clock chip, seconds since 2000-01-01 in its local time. None when the chip says its time is not good. |
| title | What lists show. For a memo, its first line. |
| fields | The app's own `key: value` lines, in its order. Keys are 1 to 32 of `a-z`, `0-9` and `-`; values are one line. Fields the store does not know about are kept as they are. Memos has `category-number`; Tasks has `priority`, `due`, `done`, `done-on` and `category-number` ([tasks.md](tasks.md#on-the-card-a-task-as-a-plain-text-file)); an event has `start` and `end` ([datebook.md](datebook.md#an-event)). On the card a category is its name ([Categories](#categories)). |
| body | The text. |

The store does not know what a memo is. Lists keep the order records were
made in, from a sequence number the store keeps across all its saves, never
from times: a clock that is wrong reorders nothing. A clock with no good
time gives a record no time rather than a wrong one.

**What reads the time.** The clock chip (a BM8563 at I2C 0x51) is read by
`power::board::readClockChip()`, which sleep and wake already used to
measure time asleep. The store calls it on every save, from the main loop.
The organizer's own clock on screen is still the one set in Preferences; it
does not come from the chip yet.

## In flash: one file per app

Each collection is the file `/store/<app>.db` in the data partition
(`/store/memos.db` for Memos, `/store/tasks.db` for Tasks, new in the
build that added Tasks: created at its first save, and nothing else in the
partition changes; `/store/events.db` for Datebook's events, new in the
build that added them, the same way; `/store/app-state.db` for what card
apps keep ([card-apps.md](card-apps.md#how-it-works)), a record
an app; `/store/card-<app>.db` for the records of a card app that keeps
some ([below](#card-apps-records)); `/store/categories.db` for the categories, new in the
build that added them, written at its first boot). `/store/outside.txt` holds the Mac's own
calendars, read-only, which a sync replaces whole: not a collection, and in
none of the card copy, snapshots, Import or Restore
([sync.md](sync.md#outside-calendars)). `/store/app-icons.bin` holds the card
apps' icons as last read from the card, for the launcher's first screen
([card-apps.md](card-apps.md#how-it-works)), and `/store/reader-places.bin`
and `/store/reader-titles.bin` the Reader's places in its books and their
titles ([reader.md](reader.md#what-it-keeps-in-flash)); none of the three is
in any of those either, nor in a sync.
Boot reads one file per app. That is the
reason for the design: on this device's littlefs, opening many small files
is what is slow. The storage probe measured 0.8 s to scan 100 files, 15 s
for 500 and 57 s for 1,000, while listing them alone is fast.

The file is a header, `X4ST` and format version 1, then entries one after
another. Each entry is one record's state at one save:

| Bytes | Field |
|---|---|
| 4 | `X4RE` |
| 1 | kind: 1 a record, 2 a deletion, 3 a card copy made |
| 1 | flags: bit 0, the card copy is waiting |
| 2 | v |
| 4 | the store's sequence number for this entry |
| 4 | id |
| 4 | rev |
| 4 | born: the sequence number of the record's first save, its place in lists |
| 8 | created, seconds since 2000-01-01, or -1 |
| 8 | modified |
| 8 | hash |
| 2 + 2 | the title's length, then two zero bytes |
| 4 | the fields' length (`key: value\n` lines) |
| 4 | the body's length |
| n | the title, the fields, the body |
| 4 | CRC-32 of everything above |

Integers are little-endian. Loading reads the whole file once, in order; the
entry with the highest sequence number for an id is its state.

**How a save is written: appended.** A save adds one entry, about the
record's size, to the end of the file. Why append: a save then costs about
one record, whatever the size of the store, where rewriting the whole file
costs the whole store every time, and the probe measured littlefs writing
at roughly 100 ms per small file created. Appending is safe on littlefs,
which commits a file when it is closed: the probe's 40 resets in the
middle of saves left every file whole, old or new. Saves happen on Done,
when a memo is left, on a delete and before sleep, never on a keypress.
WxOS, which has no Done, also saves a memo when typing pauses for 2 s
([wxos.md](wxos.md), "When a memo is saved").

**Compaction: before sleep, or after a minute untouched.** The entries
that are no longer current (older revisions, deletions already copied,
card marks) pile up. Once they are more than the current ones and at least
16 KB, compaction is due: the file is written whole, to `memos.db.tmp`,
then renamed over `memos.db`. That costs the whole store: the bench
measured 274 ms for 100 records and 1,386 ms for 500 on the device (main
at `d372e53`), against a median save of 33 ms. Until this build, the save
that crossed the line did it, so one Done in many stalled for over a
second. Now no save does. Compaction runs:

- **before sleep**, after the sleep screen is drawn, for the power button
  and Auto-sleep alike. The person has just put the device down; the
  sleep only starts that much later, and nothing on screen waits on it.
- **after a minute with no touch or button**, when nothing is drawing or
  refreshing. This is for a device that does not sleep on its own:
  Auto-sleep set to Never, or charging, which holds sleep off. It is tried
  once per quiet spell, so a rewrite that fails is not retried until the
  device has been used.

Why these moments and not the others: a rewrite in the background would
mean a second task writing to littlefs while the main loop saves, with
locks around the collections that today only the main loop touches, and a
new way for a save to race a rename. Idle alone would miss a device that
is put down and sleeps after 1 minute; sleep alone would miss one that
never sleeps. Both are on the main loop, between saves, so crash safety is
the rewrite's own: the old file stays whole until the new one is renamed
over it (below). The cost: at 500 records a touch that lands in the
1.4 s of an idle compaction waits for it, or is missed, as a touch during
a blocking refresh is.

Three cases still rewrite inside a save, as before: the file's first
write, a file whose last append was torn, and a ceiling far above "due"
(dead entries more than 4 times the current ones and at least 256 KB), so
a device that is never quiet and never sleeps still has a file of bounded
size. The log line names each (`why=`, under "Log lines").

**When something goes wrong:**

- An entry that fails its CRC or whose lengths are impossible is damaged:
  it is skipped and counted (`damaged=`), and reading goes on from the next
  `X4RE`. The rest load. If the damaged entry was a record's latest, its
  previous revision is what loads.
- An entry cut off by the end of the file is a torn tail: an append that
  failed partway, the partition full for example. It is left out, and the
  next save rewrites the file without it.
- A file that is there but is not a store file, is of a newer format, or
  does not open or read, is left exactly as it is. One is missing only when
  the flash says so: a look that fails some other way counts as there. The app keeps its records in
  memory, every save is refused ("Not saved"), and nothing is written over
  what a person might want to recover.
- A save counts as one only when its bytes are in flash
  (`src/store/flash_files.h`). A full partition may say so only when a file
  is synced, so every write is open, write, sync and close, and each one's
  answer is looked at. A rewrite's temp takes the file's place only when it
  is known to be whole; one that is not is removed, if the file is there.
- A rewrite cut off between its two steps leaves the old file whole and a
  temp file, which the next load removes. If there is no file and the temp
  is whole (a first write cut off before its rename, or, from builds that
  could do it, a rename done as a delete and a rename), the next load takes
  the temp up.
- A temp with no file that is cut off (empty after a power cut or on a
  flash that was full) is a collection's first write, since a
  later one starts with the file there. The next load takes up the records
  it holds whole, if any, and saving goes on (`reason=cut_tmp`). Until this
  build it was taken for a file that does not read, and refused every save
  from then on.
- A save that does not reach flash keeps the change in memory. The next
  save that works writes it too.

**Deletions** are entries of their own (tombstones). The store keeps a
deleted id until the record's card file is removed; the rewrite after that
forgets it.

## Card apps' records

An app on the card that keeps records ([card-apps.md](card-apps.md)) has a
collection of its own, named `card-` and the app's folder: Contacts, in
`pxos/apps/contacts`, has `/store/card-contacts.db`, the copy
`/pxos/card-contacts/` on the card and `card-contacts.txt` in each snapshot
and each backup the Mac keeps. The name is what keeps them apart from
PxOS's own: there is no folder name whose collection could be `memos`, or
`app-state`.

**They outlive the app.** At boot the store makes a collection for every
`card-<app>.db` in flash (`CardRecords::find()`), before anything is copied
or backed up, and never looks at the card to do it. So taking the card out,
deleting the app's folder or breaking its app.txt loses no record, stops
no copy, and leaves none out of a snapshot, an Import, a Restore or a sync.
They go when a person deletes them, or restores a snapshot that says there
were none.

What is different from Memos':

- **The collection is made in the middle of a session,** by the app's first
  record, or by an Import or a Restore that brings some in
  (`CardRecords::open()`). An app opened and left has none.
- **A snapshot from before the app had records** does not name it, and
  restoring it leaves the app's records and its categories as they are, as
  a snapshot from before Tasks leaves the tasks.
- **Restore** makes the collection of an app the snapshot names and the
  store has nothing of. **Import** does for a folder `pxos/card-<app>` with
  files in it.
- **The store knows no more of a record than its fields and body.** It has
  no title, since app.txt says what names one and app.txt may be gone. A
  file a person makes by hand is a record: lines like a card file's
  (`name: Ada Example`) at its start, ended by a blank line, are its
  fields, and the rest its body.
- **Its categories** are the app's own list in `categories.db`, read at
  every boot as well.

Firmware from before 2026-12-09 does not know these files. It leaves them
in flash and on the card as they are, its snapshots and backups have none
of them, and they are there again with firmware that does.

## Moving the old memos in

Until this build each memo was its own file in `/memos`
([memos.md](memos.md), "The old format"). The first boot of this build that
finds any:

1. decodes every old memo file (one that does not decode is counted and
   left where it is);
2. adds them all to the store in one write, with their old ids, in their old
   order, with no times (when they were made is not known);
3. reads the store's file back from flash into a fresh collection;
4. removes each old file whose memo reads back the same, and the old book
   record `/memos/memos` once every memo has.

It logs one line, for example:

```
ui: memos migrate found=9 damaged=0 moved=9 verified=9 removed=10 wrote=1 read_back=1
```

A run cut off partway does it again at the next boot without adding a memo
twice: a memo whose id the store already knows is not added. If the write
fails, nothing is removed. If the old folder held only the book record
(every memo deleted before), no memos come back and the placeholders are not
seeded. A first run is one with no store file and no old memo files: then
the nine placeholders are written as ordinary memos, as before.

## On the card: one text file per record

Every record is a file at `/pxos/<app>/<id>.txt`, for example
`/pxos/memos/3f9a0c12.txt`:

```
id: 3f9a0c12
v: 1
rev: 4
hash: 9e1f20c4b7a85d36
created: 2026-11-29T22:32:05
modified: 2026-11-29T22:40:11

Grocery list
Milk, eggs, bread
```

The store's lines first (id, v, rev, hash, then created and modified when
there is a time), then the app's fields, a blank line, and the body exactly
as stored. Names are 8.3, so any FAT driver reads them. Lines end in a line
feed. The `hash:` line is the hash of what follows the store's lines: a
file edited on a computer no longer matches it, which is how the store tells
an edit from an old copy.

**Writing a file:** `<id>.tmp` is written, flushed and closed; the old
`<id>.txt` is removed; the temp is renamed to `<id>.txt`; and the file is
read back and compared. Until a file reads back right, its record stays
"card copy waiting" in the store. The probe found that a reset on the card
never tore a file, but sometimes left the record missing with a whole temp
file beside it: the gap between the removal and the rename. The catch-up
finishes that.

**When copies are made:**

- After a save or a delete, while the card is mounted: that record's file.
- A save while no card is mounted: the card is checked in the background,
  since it may be back.
- At boot with a card, when a check finds a card where there was none, and
  on Test card: a full catch-up (below).
- After a wake from sleep: the card is checked in the background once the
  screen is up, so a wake never waits for the card. If it is the card that
  was in before the sleep, the copies waiting are written; otherwise a full
  catch-up runs. After a deep-sleep wake, which skips the boot's own check,
  the same.

**A full catch-up** lists the app's folder and, record by record:

| On the card | What happens | Counted as |
|---|---|---|
| The file, exactly right | Nothing. | `ok` |
| No file | Written. | `written` |
| A file of another revision (its rev or hash is not the store's) | Written again. | `replaced` |
| No file, and a temp of exactly the right bytes | The temp is renamed: a write cut off between its delete and its rename. | `finished` |
| No file, and a temp of ours that is not right | Written again. | `replaced` |
| A temp of ours beside the file | Removed. | `removed` |
| Its fields or body changed since it was written (its hash no longer matches) | Left alone, as a person's edit, for Import. If it was of this revision the card counts as holding it; of an older one, the record keeps waiting. | `edited` |
| A deleted record's file, or its temp | Removed, unless a person changed it since: then left, for Import to bring back. | `removed`, or `edited` |
| A file at a record's name that is not ours | Left alone; the record keeps waiting. | `foreign` |
| Any other file in the folder | Left alone. | `left` |

Records go to the worker 24 at a time, so memory holds one batch of files,
not the whole app's. A file that could not be put right marks its record
waiting again.

A save's copy never writes over a person's edit either: the record waits
until Import brings the edit in, or the file says what the store says.
Before this build the copy wrote over an edited file whose revision was
older, which lost an edit made on a computer to a memo also changed on
the device while the card was out.

**What is never touched.** A record's file is written over or removed only
when it begins with our header naming an id the store knows (`parseCardFile`
in `record.h`): an `id:` line first, rev and hash lines, then a blank line.
A temp file counts as ours with just its first line, since a cut-off write
may have left only part of it. Every other file of ours (store.txt and a
snapshot's files) begins with a line starting `pxos `, or
`x4-pro-organizer ` in files older builds wrote (`kOldLinePrefix`), and
only such a file is ever removed. Nothing outside `/pxos/` is
ever asked for: every path is built from `storage::kCardFolder`, the device
driver refuses any other, and the model card in the tests and the simulator
counts any such request (the simulator exits 4). Nothing formats the card.

## Whose card it is: store.txt

The store has an id, 8 hex digits, made at random on its first boot and
kept in internal flash as `/store/store.txt`. The first time the card copy
uses a card, it writes the same text into the card's folder:

```
pxos store
id: 3f9a0c12
```

Builds before the rename to PxOS (2026-12-01) wrote `x4-pro-organizer
store` as the first line, in flash and on the card; it reads the same,
and is left as it is.

From then on the card is this store's. Every use of a card looks at it
first:

- **This store's id:** the card is used as described here.
- **None:** the card becomes this store's. A card used only by builds
  before this one has none, so the owner's card carries on as it was.
- **Another id, or a store.txt that is not ours:** the card is another
  device's. Nothing is copied to it, no snapshot is taken on it, and
  Import and Restore refuse it ("This card holds another device's
  records."). Preferences > Storage says "Other device's card". Records'
  copies wait for a card of this store's.

That is how two devices' records are never mixed: a card belongs to one
store. To use another device's card here, a person renames or removes its
`store.txt` on a computer; the device then takes the card on as its own,
and the other device's files in it are, to this one, files a person put
there (Import offers them, and asks first). The same goes for a card after
this device's internal flash was erased, which gives the store a new id.

A card that has no store.txt and will not take one (it refuses writes)
gets the card copy's writes as before, which fail and are counted; no
snapshot, Import or Restore uses it.

## Snapshots

A snapshot is the whole store and the settings at one moment, in a folder
of its own on the card:

```
/pxos/backups/0007-2026-11-30/
    memos.txt      every memo
    tasks.txt      every task
    events.txt     every event
    app-state.txt  what each card app keeps
    card-contacts.txt  every record of the card app in that folder
    settings.txt   Preferences
    categories.txt every app's categories
    snapshot.txt   written last
```

The number orders the snapshots; it never repeats. The date is the clock
chip's, and is left off (`0007`) when the chip has no good time. Each file
is plain UTF-8 text with line feeds.

**An app's file** holds every record, in list order, each one exactly as
its card file is, after a line that names it and gives its length in
bytes:

```
pxos snapshot: memos, 2 records
taken: 2026-11-30T10:00:00

--- 3f9a0c12, 120 bytes ---
id: 3f9a0c12
v: 1
rev: 4
hash: 9e1f20c4b7a85d36
created: 2026-11-29T22:32:05
modified: 2026-11-29T22:40:11

Grocery list
Milk, eggs, bread
--- 0000000a, 61 bytes ---
...
--- end ---
```

A line break follows each record, so the next `---` line always starts a
line. Reading goes by the length, so a body that holds a line like a
separator reads right; if the file was edited on a computer and a length
no longer fits, reading finds the record's end at the next separator
line. `--- end ---` says the file is whole.

**settings.txt** is Preferences, one line each, in the words the panels
show:

```
pxos settings
auto-sleep: 2 minutes
bar-slots: 5
left-button: Page up
right-button: Page down
bar-slot-1: Menu
...
bottom-button: Home
default-font: Classic
keyboard-layout: QWERTY
lowercase-letters: Off
orientation: Upright
light: Off
light-brightness: 3
light-warmth: Neutral
memos-font: System
memos-sort-by: Created
tasks-font: System
tasks-sort-by: Due date
tasks-completed: In place
tasks-show: All tasks
tasks-due-dates: Shown
tasks-priorities: Shown
tasks-date-done: Not recorded
tasks-categories: Hidden
launcher-spacing: Normal
```

After the device's settings come each app's own preferences
(`src/ui/app_prefs.h`), one `<app>-<key>: <choice>` line each, in the
words its Preferences dialog shows: Memos' Font and Sort by, Tasks'
eight ([tasks.md](tasks.md#preferences)), and the launcher's Display
Options ([launcher.md](launcher.md#display-options)). A file from before
2026-12-01 says `memos-font: Small` or `Medium`, or `Standard`, `Bold`,
`Large` or `Large Bold` (and the same for Tasks); Restore reads each as
Default ([fonts.md](fonts.md#each-apps-font)). An app's
state (an `Unsaved` spec, such as where Memos was left) is never
written here. Since the file is part of
the snapshot's state hash, a change of an app's preferences alone is
enough for a new snapshot.

The clock is not in it: restoring settings never sets the clock back. A
restored orientation turns the screen as choosing it in Preferences does,
and a restored default font draws every screen in it at once. A file
from before the default font says `system-font:` instead (the same day),
which Restore reads as the default font; one from before that has
neither, and Restore leaves the font as it is. A file's
`label-spacing: Wide`, from before the launcher's Display Options, sets
the launcher's Spacing ([launcher.md](launcher.md#launcher-label-text)).

**snapshot.txt** says what the snapshot holds, and is written only after
every other file has been written and read back right:

```
pxos snapshot 7
taken: 2026-11-30T10:00:00
store: 3f9a0c12
state: 5d02a7c3e1f04b96
memos: 9 records
tasks: 12 records
events: 3 records
settings: yes
categories: yes
format: 1
```

`format` is the snapshot's files' format (`kSnapshotFormat`; a manifest
without the line is 1): Restore refuses a snapshot of a format newer than
the firmware reads, whole. `store` is the id of the store that took it; Restore lists only this
store's. `state` is a hash of every record's id and content hash (of its
card file's form, so a category renamed changes it) and of the settings
and categories files: two snapshots with the same state hold the same.
`categories: yes` says it holds categories.txt; a snapshot from before
categories has neither. A
folder without snapshot.txt is unfinished (a card pulled, or a reset,
while it was written) and is cleared away by the next snapshot job.

**When one is taken.** In the background, by the card copy's worker, so it
never holds up typing or a refresh:

- once per boot (a deep-sleep wake is a boot), once the card is up and its
  catch-up is done;
- when a card is found: put in, Use card, Test card (not a wake from light
  sleep with the card that was in);
- after every 20 saves since the last one (`kSnapshotEverySaves`);
- before every Import and Restore.

None is taken when the store and the settings are as the newest snapshot
holds them: the job compares the state and stops. Before an Import or a
Restore, that newest snapshot is then the one that holds the store as it
was, and the alert at the end names it.

**Which are kept: the 7 newest, and the oldest of each of the 4 latest
weeks before them.** Weeks run Monday to Sunday by the snapshots' dates.
After every snapshot job the rest are removed. Because weeks are fixed in
the calendar, pruning after each snapshot keeps the same ones a single
pruning at the end would, so a snapshot kept for its week stays until four
later weeks have one of their own. A snapshot with no date counts among
the 7 newest but is never kept for its week. Pruning removes only our
files in a snapshot's folder (their first line), the manifest first, so a
pruning cut off leaves an unfinished snapshot, never one that looks whole;
then the folder, if nothing else is in it. A file a person put in a
snapshot's folder keeps that folder.

## Categories

Memos and Tasks file their records under categories, Palm-style
([memos.md](memos.md#categories), [tasks.md](tasks.md#categories)), and
the launcher files its apps the same way
([launcher.md](launcher.md#the-launchers-categories)). Each has its own
list: All and Unfiled built in, up to 15 of a person's
own, each a name of up to 15 characters and a number that never changes
and is never given again in that app. Unfiled is 0.

**In flash: a number.** A record holds its category's number as the field
`category-number: 3`, absent for Unfiled. A rename changes the one list
and adds no revision to any record. A delete or a merge moves the records
(one new revision each, in one write). The lists are the collection
`categories`, the file `/store/categories.db`, in the same format as
every collection: one record per app, its title the app's name, a field
`next` (the number the next new category gets), and a body of `<number>:
<name>` lines. The first load that finds no record for an app seeds it,
once: Memos and Tasks with Personal and Work, the launcher with Main,
System and Utilities. An app whose record is there is never seeded again,
whatever its list holds, so a seed deleted stays deleted. A
file that is there but does not read is left as it is: nothing is seeded
over it, and every edit says "Not saved". A record from before this build
has no `category-number` and is Unfiled; it is not rewritten.

**The launcher's apps** are not records, so which category each app is in
is kept on the launcher's own record, a field per app: `app-calc: 3`,
`app-prefs: 0` for Unfiled. The first load seeds them with the list:
Memos and Tasks in Main, Calc, Clock and Timer in Utilities, Preferences
in System. An app with no field is Unfiled, so an app a later build adds
lands there (its seed counts only on a device seeded by that build).
A field whose number is no longer held reads as Unfiled. App >
Category…'s OK writes every change in one write; Delete and Merge move
the apps in the category with it, as they move records. Added
2026-12-01, in the existing format: a store from before it gains the
launcher's record at the first boot of this build (`seeded=1` for the
launcher only), and firmware from before it reads the file as it always
did, ignoring the launcher's record.

**On the card: a name.** A record's file names its category, so it reads
on a computer:

```
id: 3f9a0c12
v: 1
rev: 5
hash: 7c41e09b2d8a6f13
created: 2026-11-29T22:32:05
modified: 2026-12-02T09:14:40
category: Work

Meeting notes
```

The line is where the number is among the app's fields: a memo's first,
after the store's lines; a task's after its own (`done:`). Unfiled has
none, so a record from before this build has the same file as before.
The collection's card form (`Collection::setCardForm`,
`store::CategoryForm`) turns one into the other, and everything that
writes or reads a card file goes through it: the card copy, snapshots,
Import's write-back and its comparisons, Restore. The file's `hash:` line
is the hash of its own fields, the name included, so an unedited file
still matches it. A category renamed marks its records' copies waiting
again (`Collection::recopy`, in memory): the card copy rewrites their
files in the background, at the same revision. A restart before then
loses the marks, and the boot's full catch-up finds the files' hashes no
longer the store's and writes them again (`replaced`).

**categories.txt.** The names, every app's, A to Z, then the category
each launcher app is in, by name, in
`/pxos/categories.txt` and in each snapshot:

```
pxos categories
memos: Personal
memos: Work
tasks: Personal
tasks: Work
launcher: Main
launcher: System
launcher: Utilities
app-calc: Utilities
app-clock: Utilities
app-memos: Main
app-prefs: System
app-tasks: Main
app-timer: Utilities
```

An app in Unfiled has its line too (`app-prefs: Unfiled`), so a file
written by this build always names the launcher's apps. The `launcher:`
and `app-` lines are new on 2026-12-01; firmware from before reads such a
file and ignores them.

It is written when the names change and when a card is found, after the
card's catch-up, only when it does not hold them already (`ui: card
categories written=1 ...`). It is not read back: the device's names are
the ones that count, and a change made to it on a computer is written over
at the next change. A file at its name that does not begin with our first
line is a person's and is left alone (`foreign=1`).

**Import** maps a file's `category:` name to its number, ignoring case.
A name the device does not know makes the category when the import runs
(never while it only reads the card), or, with 15 already, files the
record Unfiled; Import's summary says so ("New category: Garden.", "1
filed Unfiled: no room.") and the log names each (`ui: categories
unfiled app=memos reason=full`). `Unfiled` and `All` are
Unfiled. A `category-number:` line in a person's file is dropped: numbers
never come from the card.

**Restore** brings the snapshot's categories back with its records: each
app's list becomes the snapshot's names, a name the device still has
(ignoring case) keeping its number, a new one getting a new number, and
the rest removed; then each record's name finds its number. A snapshot
from before categories holds no categories.txt: the lists are left as
they are, and its records, which name none, come back Unfiled. The
launcher's list and its apps come back the same way, by name: an app the
snapshot puts in a category it does not hold, or does not name, is
Unfiled. A snapshot whose categories.txt has no `launcher:` and no `app-`
line was taken before the launcher had categories, and leaves the
launcher's as they are.

## Import changes from card

Preferences > Storage, Import…. For edits made on a computer: a person
takes the card out, changes files in `/pxos/memos/`,
`/pxos/tasks/` or `/pxos/events/`, or adds new ones, and puts it back.
Each app's folder is read the same way; below, a memo stands for any. A
task's file is then put in Tasks' own form (its fields' bad values the
defaults; a file with no header a description on its first line and a
note in the rest, [tasks.md](tasks.md#on-the-card-a-task-as-a-plain-text-file)),
and an event's in Datebook's (an end settled against its start; a start
that does not read leaves it undated, its lines kept;
[datebook.md](datebook.md#what-import-and-restore-make-of-a-file)).

1. **It reads every file in the app's folder.** A file is looked at when
   its name ends in `.txt`, in any case. Files whose names start with `.`
   (a Mac's `._*`, `.DS_Store`, `.Trashes`, `.Spotlight-*`) and the card
   copy's own `<id>.tmp` are passed over without a word. Anything else,
   a folder included, is skipped as "not a .txt file".
2. **It normalises each file:** a byte order mark is dropped; UTF-16 (with
   its mark) becomes UTF-8; text that is not valid UTF-8 is read as
   Windows Latin-1 (what Windows Notepad and older Mac editors save); CR LF
   and CR become LF; line breaks at the very end are dropped, so an editor
   that adds one changes nothing. A file with a NUL or another control
   character (tab and line breaks aside) is skipped as "not text". A file
   over 64 KB, or a body over the app's limit (4,000 bytes for a memo or a
   task, as on the device), is skipped as "too large".
3. **It sorts them by their header:**
   - **Our header, a memo the device holds, changed since it was
     written:** a changed memo, unless it now says just what the device
     holds.
   - **Our header, unchanged:** a copy. Nothing to do.
   - **Our header, a memo deleted on the device, changed since:** brought
     back, with its id. Unchanged, it is passed over (the card copy
     removes it).
   - **Our header, an id the device does not know** (a file copied out of
     a snapshot, say): a new memo with that id.
   - **No header:** a new memo, with a new id. An empty file is skipped.
   - **A first line `id: ...` but not the rest of our header:** skipped
     as "damaged header". So is a header line that is not a valid field.
   - Two files for one id: the one named for it is taken; the other is
     skipped as "duplicate".
4. **It asks:** "Import 3 changed and 2 new memos? A snapshot is taken
   first. 1 file is skipped." Import or Cancel. When files of both apps
   are involved it counts "records". With nothing to import it says so,
   and what it skipped.
5. **A snapshot first** (or the newest, when it already holds the store
   as it is). If none can be taken, nothing is changed.
6. **Each memo is put as a new revision,** all in one write. What a change
   replaced is in that snapshot.
7. **The write-back.** Each file brought in gets its memo's card file, our
   header and all, so the card copy keeps it up to date from then on. A
   new file is then renamed to its memo's name (`shopping.txt` becomes
   `5a3b09e1.txt`): the person's file becomes the memo's file. No file is
   deleted. If that name is taken, the file keeps its own name, now with
   our header.
8. **It says what happened:** "3 changed, 2 new. Skipped 1: not a .txt
   file. Snapshot 0012 has the memos as they were."

Nothing a person put in the folder is removed. The files it skipped are
left as they were.

## Restore snapshot

Preferences > Storage, Restore….

1. **A list of this store's snapshots,** newest first: number, date and
   how many memos each holds. Cancel goes back.
2. **A question:** "Restore snapshot 0007 of 30 Nov 26? Memos not in it are
   removed; a snapshot taken first keeps them." ("Records" when tasks
   would change too.) A checkbox, **Restore settings too**, off unless
   ticked. Restore or Cancel.
3. **It reads the snapshot** chosen. A snapshot that does not read whole,
   that another store took, or that is gone, changes nothing.
4. **A snapshot of the store as it is,** first (or the newest, when it
   already holds it). If none can be taken, nothing is changed.
5. **Each memo is put back as a new revision,** unless it is just as the
   snapshot holds it. A memo deleted since comes back with its id and its
   place in the list. Memos not in the snapshot are removed; the snapshot
   just taken holds them. All in one write, per app. Tasks the same way,
   from `tasks.txt`, and events from `events.txt`; a snapshot from
   before Tasks (or Datebook) has none, and leaves the tasks (or events)
   as they are.
6. **The settings,** only with the checkbox ticked: each line of the
   snapshot's settings.txt is applied, and saved as any change to
   Preferences is, each app's preferences included (saved under their
   own keys, `ui: restore settings changed=... app_prefs_changed=...`). A
   snapshot from before app preferences leaves them as they are. Buttons
   that would leave no control with Home are not applied. The clock is
   not touched.
7. **It says what happened:** "1 changed, 1 back, 1 removed. Snapshot 0013
   has the memos as they were."

The snapshot taken just before a restore is what makes it undoable: to
undo one, restore that snapshot. A snapshot of a newer format than this
firmware reads (`format:` in its snapshot.txt) is refused whole. A
restore from a backup on the Mac works the same way, the Mac's backup
from the same sync standing for the snapshot taken first
([sync.md](sync.md#restore-from-the-mac)). The card copy then writes the memos'
   files and removes the removed ones' in the background.

## Eject and Use card

The card's page of Preferences > Storage has **Eject** beside Test card
while a card is in use, and **Use card** when none is.

- **Eject** stops the card copy after the file in hand (a snapshot or an
  Import step stops at its next file and starts again from the beginning
  later), writes the card marks of the copies made to flash, unmounts the
  card and turns its power off (GPIO5 high: the enable is active-low). The
  panel says "Card: Ejected" and "Safe to remove the card." The card stays
  off, through sleep and wake, until Use card, Test card or the next boot.
  Saves meanwhile wait, as with no card.
- **Use card** checks the card again in the background: a card found gets
  the full catch-up, and its snapshots are looked at (a snapshot is taken
  if it does not hold the store as it is).

Any card I/O error still checks the card and, if it is gone, stops the job.

**When the card goes.** Any failed read or write checks the card again. If
it is gone, the rest of the job fails at once and its records wait for the
next chance. If it is still there, the job goes on; a second failure in the
same job stops it, since that is a card refusing writes. Nothing is retried
until the next save, check or Test card.

**Lost clusters are not cleaned up.** The probe found 1 to 3 lost cluster
chains on its FAT16 card after 40 resets during card writes: clusters
marked used that no file owns. They leak space, not data. Cleaning them
would mean writing the FAT itself, which is outside the card rule, so it is
not built. A reset leaks at most the clusters of the one file being written
then: one cluster for a record of a few KB, 32 KB on a typical 32 GB FAT32
card (16 or 32 KB on the probe's 2 GB FAT16 card). A record's write takes
about a tenth of a second, so only a reset or power cut landing in that
window leaks anything. Even one such cut a day would leak about 12 MB a
year on a 32 GB card, under 0.04 percent; in normal use cuts are far rarer.
This is an estimate from the probe's numbers, not a measurement. Running a
computer's disk check on the card frees the clusters.

## Who does what: threads, locks and buses

The card copy has two sides so that card I/O never holds up typing or a
refresh:

- **The main loop** (`CardCopy::service()`, every loop) decides what to
  copy from the collections, sends the worker one job at a time with each
  record's file bytes already made, and applies what came back. Only the
  main loop touches the collections and littlefs.
- **The worker** (`CardCopy::work()`) does the card I/O. On the device it is
  a FreeRTOS task on core 0, at priority 1 with a 12 KB stack; the Arduino
  loop runs on core 1. In the simulator and the host tests the main loop
  runs it between frames, on the model card's own clock, so it takes none
  of the simulated time and every run is the same.

The card (`storage::Card` and its driver) is used under one lock,
`CardCopy::lock()`. The worker holds it for one file at a time, or for one
check (at most about 2 s). Test card takes it on the main loop, so it waits
at most that long, as Test card always could. Preferences > Storage never
takes it: it shows the card copy's last view of the card, which the worker
publishes under a second, short lock.

Snapshots, Import's reading and write-back, and Restore's reading are
tasks in the same queue as the copy's jobs (`CardTask`, `card_copy.h`):
the worker runs each in turn, holding the card's lock for one file at a
time, and the main loop applies what each found when it ends (its
`finish()`), before the copy plans its next job. So the card has one user
at a time, and only the main loop touches the collections. A task paused
partway (sleep, Eject) goes back first in the queue and runs again from
its start after the wake or Use card.

Sleep calls `CardCopy::pause()`: the worker stops after the file in hand,
the card is powered down, and what is left waits for the wake. The store's
card marks are written to flash first. Restart does the same.

**The I2C bus.** The clock chip shares SDA 39 and SCL 38 with the touch
controller (GT911) and the battery gauge. The worker never uses it: record
times are read by the main loop when it saves, as touch, the gauge and
sleep already were, so every I2C transaction comes from the one loop and
needs no lock.

## Preferences > Storage

Upright, the panel has two pages, one for the card and one for the
store; Up and Down, or the scroll bar, move between them. With the
keyboard open, or held turned ([orientation.md](orientation.md)), its
window holds neither part whole, so it scrolls instead, as the other
panels do: each page moves it up by the window less a row, three pages
in all, and the last shows its bottom. A row or button can then be cut at
a page's foot; it shows whole on the next. The card's page: Card, Format, Size and Free, the last Test card's
rows, then Test card and Eject (or Use card). The store's page:

- **Memos** and **Tasks:** how many records each holds ("9 records"). One
  row per app that keeps records; Tasks' row moved the buttons under it
  52 px down. Events have no row yet (the page shows two apps,
  `kStoreAppRows`); their copies count in Card copy's.
- **Card copy:** "Up to date", or how many records' files are waiting ("2
  waiting"): saved in flash and not yet on the card, or deleted with their
  file still there. "Other device's card" for a card of another store's.
  "Not available" when the data partition did not mount.
- **Internal:** the data partition's used and total bytes.
- **Snapshot:** the newest on the card, "0007, 30 Nov 26"; "None yet";
  "Not read yet" until the card's first snapshot job; "No card".
- **Import…**, **Restore…** and **Restart…**.

While Import or Restore works, an alert with no button says what it is
doing ("Reading the card…", "Importing…", "Restoring…") and asks to leave
the card in. Home waits for it; it ends with its own alert.

The panel redraws itself when the card copy moves on, a check finds the
card in or out, or a snapshot, Import or Restore moves on
(`ui: storage changed`).

| Card out, two copies waiting | Put back, after Test card | Ejected |
|---|---|---|
| ![](screens/storage-card-out.png) | ![](screens/storage-card-back.png) | ![](screens/storage-ejected.png) |

| Import's question | Import done | Restore's list | Restore's question | Restore done |
|---|---|---|---|---|
| ![](screens/import-question.png) | ![](screens/import-done.png) | ![](screens/restore-list.png) | ![](screens/restore-question.png) | ![](screens/restore-done.png) |

The first two are the simulator's screens (`ui-card-copy-1`), the others
the host tests' (`ui-mono-*.png`), over the model card, so speeds and
dates are made up.

## Log lines

| Line | When |
|---|---|
| `ui: store load app=memos records=9 deleted=0 damaged=0 torn=0 pending=0 bytes=1536 ms=12 reason=none` | Each app's file read at boot. `pending`: copies waiting. `reason`: `none`, `new`, `adopted_tmp`, `cut_tmp`, `unavailable`, `read_failed`, `bad_header`, `newer_version`, `tmp_damaged`. |
| `ui: store save app=memos mode=append entries=1 bytes=180 file_bytes=4021 ms=85 ok=1` | Each save appended. `entries` counts the record and any card marks written with it. |
| `ui: store save app=memos mode=rewrite why=sleep records=9 bytes=1536 ms=310 ok=1` | Each rewrite of the file. `why`: `sleep` and `idle` (compaction at those moments), `new` (the first write), `torn`, `ceiling` (a save past the ceiling), `create`, `asked` (the bench). |
| `ui: memos migrate found=... moved=... verified=... removed=...` | The first boot on old memo files. |
| `ui: card copy app=memos id=0000000a rev=2 written=1 verified=1 pending=0 ms=96` | Each file written after a save. |
| `ui: card copy app=memos skipped=2 reason=no_card` | A job that found no card (or `refused`: two failed writes). |
| `ui: card catchup app=memos records=10 ok=8 written=0 replaced=1 finished=0 verified=1 removed=1 edited=0 left=0 foreign=0 failed=0 pending=0 mounted=1 ms=410` | Each full catch-up, counted as in the table above. |
| `ui: card worker started=1 core=0 stack=12288` | Boot. |
| `ui: store id made id=3f9a0c12` | The store's first boot. |
| `ui: card store id=3f9a0c12 card=ours` | The first use of a card after it is checked: `ours`, `adopted` (store.txt written now) or `other_device`. |
| `ui: card copy app=memos skipped=1 reason=other_device` | A copy to another device's card. |
| `ui: snapshot reason=boot taken=1 number=7 folder=0007-2026-11-30 records=9 settings=1 pruned=1 left=0 ms=140` | A snapshot taken. `reason`: `boot`, `card`, `saves`, `import`, `restore`. `left`: snapshots the rule would remove that keep a person's file. |
| `ui: snapshot reason=boot taken=0 why=unchanged newest=7 pruned=0 left=0 ms=30` | None needed: the newest holds the store as it is. |
| `ui: snapshot reason=boot taken=0 failed=no_card` | None could be taken: `no_card`, `card_error`, `other_device`. |
| `ui: import scan app=memos files=13 changed=1 new=1 skipped=1 ms=55` | Import's reading, then one `ui: import skipped app=memos reason=not_txt` per file skipped (`too_large`, `not_text`, `unreadable`, `damaged_header`, `bad_field`, `duplicate`, `empty`). |
| `ui: import done app=memos changed=1 new=1 unchanged=0 refused=0 skipped=1 stored=1 snapshot=7` | Import applied. `snapshot`: the one holding the memos as they were. |
| `ui: import adopt app=memos ok=1` | A new file renamed to its memo's name. |
| `ui: categories load app=memos count=2 next=3 seeded=1 usable=1` | Boot, per app. `seeded=1` only on the first boot of this build. |
| `ui: category new app=memos number=3 stored=1`, `ui: category renamed ...`, `ui: category deleted ...` | Each change to a list, saved at once. |
| `ui: category moved app=memos from=2 to=0 records=3 stored=1` | A delete (to 0, Unfiled) or a merge moving records; for the launcher, `records` counts apps. |
| `ui: category member app=launcher member=timer number=1` | An app moved to another launcher category (App > Category…'s OK), one line each. |
| `ui: card categories written=1 ok=1 foreign=0 failed=none bytes=98` | categories.txt on the card. |
| `ui: restore number=7 categories=yes changed=1` | A restore of a snapshot holding categories. |
| `ui: restore list snapshots=3` | Restore's list read. |
| `ui: restore number=5 app=memos changed=1 added=1 removed=1 unchanged=6 refused=0 stored=1 snapshot=8` | A restore applied. `added`: memos brought back. |
| `ui: import failed=not_ready`, `ui: restore failed=read` | The end of one that changed nothing. |
| `ui: card eject waiting=2 flushed=2`, `ui: card use` | Eject and Use card. `flushed`: the apps whose files were written to flash (Memos, Tasks and Events). |
| `ui: heap when=boot free=... min_free=... largest=... psram_free=... stack_min_free=... task=...` | Boot, the bench's steps (below), Wi-Fi's probe, the Reader ([reader.md](reader.md#limits-and-memory)), and the end of a Sync app session (`when=sync_end`: the UI task's deepest stack is inside a session). `largest` is internal RAM's largest free block; `stack_min_free` the least stack the calling task has had free since it started, in bytes. Device only. |
| `ui: out_of_memory bytes=... free=... largest=... psram_free=... task=...` | Just before an abort: the store's containers (`store/memory.h`) or an operator new found no memory. The firmware builds without C++ exceptions and nothing has a way on without the block, so it aborts; `bytes` is 0 from operator new, which does not say the size. Device only. |
| `ui: bench heap start_free=... low_free=... most_used=...` | The end of a bench: free internal RAM at its start, the lowest during it, and the difference. Device only. |
| `ui: bench refused reason=busy` | A bench typed while one runs (its card part included). |

## The bench

A measurement for the coordinator, over the serial console. Type
`bench 100` or `bench 500` and Enter (at most 2000). It:

1. removes any `/store/bench.db` an earlier bench left;
2. saves N records of 300 bytes, one at a time, into a scratch collection
   named `bench`, timing each save;
3. rewrites the whole file, as compaction does, and times it;
4. loads the file into a fresh collection and times it (a cold load);
5. hands the N records' files to the card copy, which writes each to
   `/pxos/bench/`, reads it back, and then removes them all and
   the folder, in the background;
6. removes `/store/bench.db`.

```
ui: command bench n=100
ui: heap when=bench_start free=... min_free=... psram_free=...
ui: bench start n=100 app=bench
ui: bench save n=100 failed=0 rewrites=1 total_ms=... min_ms=... median_ms=... max_ms=... last_ms=... file_bytes=...
ui: heap when=bench_saves ...
ui: bench rewrite n=100 ok=1 bytes=... ms=...
ui: bench load n=100 records=100 damaged=0 bytes=... ms=...
ui: bench card queued
ui: bench done n=100 store_removed=1
ui: heap when=bench_done ...
ui: bench card n=100 written=100 verified=100 failed=0 ms=... per_file_ms=... max_ms=...
ui: heap when=bench_card ...
ui: bench card cleanup removed=100 left=0 folder_removed=1 ms=...
ui: heap when=bench_end ...
ui: bench heap start_free=... low_free=... most_used=...
```

The heap lines come at the bench's start, after the saves (every record
saved and held), when the store part is done, after the card copy (every
record's file written, all still held) and at the end. From the start the
heap tracks its lowest free internal RAM for the bench alone
(`heap_caps_monitor_local_minimum_free_size_start`), so each line's
`min_free` is the bench's own low so far, not the lowest since boot, and
`ui: bench heap` gives that low at the end. The card part's two lines come
from the worker; other lines may fall between them. A second `bench` while
one runs is refused.

`rewrites=1` is the file's first write. The save times are the append
path; `bench rewrite` is what one compaction of N records costs. The screen
does not respond while the saves run (seconds at 500). It never opens
another app's file, and on the card it touches only its own folder; the
host test and the simulator check that the memos' files in flash and on
the card are unchanged after it.

## Memory

**What held internal RAM.** On the device, malloc puts every block of
4 KB or less in internal RAM (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` is
4096 in the Arduino core's build) and only larger ones in PSRAM; when
internal RAM runs out, small blocks fall back to PSRAM. A record's body,
its title when longer than a short string holds, each node of the
collection's table of entry sizes, each node of the table a load builds,
and each card file's bytes in a copy job were all small blocks. So
everything that grows with the records sat in internal RAM, with 8 MB of
PSRAM beside it. Task stacks do not grow with the records, and the bench
allocates nothing else of size.

The bench made it worst, because at the end of its store part three
copies of the N records are held at once: the collection it saved into,
the one it loaded back, and the N card files queued for the worker.
Measured on the device (main at `d372e53`): at 100 records, free internal
RAM fell to 168,780 bytes; at 500, to 2,432, with 6,999,372 bytes of
PSRAM free.

`test/host/test_store_memory.cpp` counts every allocation on the host by
the device's rule and attributes the peak (a 64-bit build, so its sizes are
somewhat larger than the device's):

| Bench | Internal RAM held at its peak, before | After |
|---|---|---|
| 100 records | 119 KB | 4 KB |
| 500 records | 578 KB | 4 KB |

Before, at 500: 176 KB after the saves (the collection saved into), 578 KB
when the store part is done (that, the loaded copy, and the queued card
files). Outside the bench, a boot's load of 500 memos of 300 bytes held
172 KB of internal RAM for as long as the device ran, and needed 262 KB at
the load's peak; after, none. (All host numbers.) The new heap lines will
give the device's own. The 4 KB that remains is one block the card copy's job queue
keeps (a `std::deque` chunk; 4 KB is the host library's size for it).

**The seam.** The store's strings and containers (`store::Text`, `List`,
`Map`) take their blocks through `BulkAllocator` (`src/store/memory.h`),
which calls a function set once at boot. The device sets one that asks
for PSRAM and falls back to internal RAM only if PSRAM is full or missing
(`src/main.cpp`, `storeAlloc`); the host tests and the simulator keep
`std::malloc`. The store stays plain C++: the types are the same in every
build. A record's title and body are `store::Text`, which converts to
`std::string_view`, so code outside the store reads them much as before:
`s = record.body` and `std::string(record.body)` work, and a comparison
with a `std::string` goes through `std::string_view`.

What the store still puts in internal RAM: the short-lived buffers of one
save and of one card file read back, and the job queue's block. Every
block larger than 4 KB went to PSRAM before and still does.

## What comes next

Sync builds on the same revisions, hashes and store id ([sync.md](sync.md)):
it holds deletions through compaction until a desktop has them, and adds
`/store/sync.txt`. Since sync version 4 each sync also sends the Mac a
backup of the whole device, the files a snapshot holds, made in memory
from the same code (`snapshotFilesOf`), whenever the store's state differs
from the newest backup the Mac keeps ([sync.md](sync.md#the-backup)). So
losing the device, or the card, loses only what changed since the last
sync, and one of those backups can be restored onto the device from
the Mac ([sync.md](sync.md#restore-from-the-mac)).

## Limits

- None of this has run on the device. The host tests and the simulator run
  the same code over model flash and a model card; timings there are made
  up.
- Every app's records are held in memory, in PSRAM on the device (see
  "Memory"). 500 memos of 300 bytes take a few hundred KB of its 8 MB.
  The bench's heap lines show internal RAM, which they no longer use.
- A touch that lands while an idle compaction runs (1.4 s at 500 records,
  after a minute untouched) waits for it, or is missed, as during a
  blocking refresh.
- "Hundreds" of records per app is the case designed for. At thousands, a
  boot reads a larger file and a catch-up reads every card file; both grow
  with the count.
- A catch-up cut off by a card taken out leaves the records it had not
  reached as they were: marked copied if they were before. The next full
  catch-up (the card found again, or Test card) checks them.
- The card marks of copies made since the last save are written with the
  next save, before sleep, or on Eject. After a restart before then, those
  records show as waiting until the boot's catch-up finds their files right.
- Times come from the clock chip's own time, which is set only by the
  storage probe for now. Setting it from Preferences is not built. A
  snapshot's date is the chip's; with a wrong chip time the dates, and so
  which snapshots are kept for their week, are wrong, but the numbers still
  order them.
- Snapshots are on the card only: a dead card loses them, not the store.
  The Mac keeps backups of its own, made at each sync ([sync.md](sync.md#the-backup)).
- Import and Restore read and write every memo's file and the whole
  snapshot. At hundreds of memos that is seconds, with the busy alert up.
- A memo brought back by Import or Restore that the device had forgotten
  altogether (deleted, and its card file since removed) goes to the end of
  the list. One whose deletion is still remembered goes back to its place.
- A card pulled while Import writes a file back can leave that one file
  part written. The memo is in the store already; the card copy writes its
  own file at the next catch-up, and the part-written file, which no longer
  has a whole header, is skipped by the next Import as "damaged header".
- A person's edit to a memo the device also changed while the card was
  out keeps that memo's copy waiting ("1 waiting") until Import brings the
  edit in.

## What to try on the device

The snapshots, Import, Restore and Eject (this build), in this order:

1. **The first boot of this build with the card in.** `ui: card store
   id=... card=adopted`, then `ui: snapshot reason=boot taken=1 number=1
   ...`. On a computer: `/pxos/store.txt`, and
   `backups/0001-<date>/` with memos.txt, settings.txt and snapshot.txt,
   each readable. The date should be the clock chip's.
2. **The panel.** Preferences > Storage, Down: the store's page, Snapshot
   "0001, <date>". Note whether typing or a refresh stuttered while the
   snapshot was written.
3. **Eject.** Card's page, Eject: "Ejected", "Safe to remove the card".
   `ui: sd off was_mounted=1`. With a meter or by feel, the card's power is
   off (GPIO5 high). Take the card out.
4. **Edit on a computer.** In `/pxos/memos/`: change a line of
   one memo's `.txt` (any editor; Windows line endings are fine), and add
   a new `shopping.txt` with a few lines and no header. A Mac adds
   `._shopping.txt` and `.DS_Store`: leave them. Eject the card from the
   computer.
5. **Use card.** Put the card in, tap Use card: Ready, `ui: card catchup
   ... edited=1`, and the edited memo's file is left as the computer wrote
   it.
6. **Import.** Store's page, Import…: "Import 1 changed and 1 new memos?".
   Import: "1 changed, 1 new." and the snapshot named. In Memos: the edit,
   and the new memo at the end. On a computer: `shopping.txt` is now
   `<id>.txt` with our header; the dot files are where they were.
7. **Restore.** Restore…: the list, newest first. Choose the first
   snapshot, leave "Restore settings too" off, Restore: the edit is undone
   and the new memo removed. Restore the newest snapshot (taken before that
   restore): they are back.
8. **Settings.** Change a setting (Auto-sleep), make 20 saves or restart so
   a snapshot is taken, change it back, then Restore the snapshot with the
   box ticked: Auto-sleep is as it was in the snapshot. The clock is not
   changed.
9. **A card pulled mid-snapshot.** Make a change, restart, and pull the
   card within a second of the boot screen: `ui: snapshot ... failed=`.
   Put it back, Use card: a new snapshot, and the unfinished folder is
   gone. Every memo is there.
10. **Another device's card.** On a computer, change the id in a card's
    `store.txt`; put it in: "Other device's card", and Import says the
    card is another device's. Change it back and Use card.
11. **Pruning.** Over days of use, `backups/` holds at most 11 folders: the
    7 newest and up to 4 older ones, one per week.

The record store and its card copy (the build before), in this order:

1. **The first boot.** Read the `ui: store load` and `ui: memos migrate`
   lines: `found` should be the number of memos the device had, `damaged=0`,
   `verified` equal to `found`, `removed` one more (the book record). Open
   Memos: every memo there, in the same order. Note the store load's `ms`.
2. **The card copy at boot.** With a card in: `ui: card catchup ...
   written=N verified=N`, where N is the memo count. On a computer, the card
   has `/pxos/memos/` with one `.txt` per memo, each readable,
   and nothing else on the card changed.
3. **A save.** Edit a memo and press Done. Note the `ui: store save
   mode=append ... ms=` and `ui: card copy ... ms=` lines, and whether
   typing or the refresh stuttered while the card file was written.
4. **The bench.** `bench 100`, then `bench 500`, waiting for each one's
   `ui: bench heap` line. Report the save median and maximum, the rewrite
   and load times, the card's `per_file_ms`, the five `ui: heap` lines and
   `ui: bench heap`. At 500, `low_free` should stay well above 100 KB
   (it was 2,432 bytes before the store moved to PSRAM), and
   `psram_free` should fall by roughly the store's size instead. Compare
   the save and load times with the earlier run (save median 33 ms, load
   163 ms at 500): PSRAM is slower than internal RAM, which should not show
   at this size.
5. **Compaction off Done.** Edit one long memo and press Done many times
   (about 40 for a memo of a few hundred bytes, until the dead entries
   pass 16 KB): every `ui: store save` line says `mode=append`, none
   `why=compact`. Then leave it a minute untouched: one
   `ui: store save ... mode=rewrite why=idle` line, and a tap right after
   it is answered. Or press the power button instead: the line says
   `why=sleep`, after the `ui: sleep` line. After the next boot the memos
   are all there.
6. **Card out and back.** Take the card out, edit a memo, delete one:
   Preferences > Storage shows "2 waiting" and "No card". Put it back and
   tap Test card: the panel goes to "Up to date"; the deleted memo's file is
   gone from the card.
7. **Sleep and wake.** Press the power button, wake it: the panel says the
   card is Ready again shortly after the screen is up, with no wait before
   the screen. A memo edited just before sleep has its file on the card
   after the wake.
8. **A reset in the middle of a save** (USB reset while pressing Done
   repeatedly): every boot's store load should say `damaged=0`; `torn=1`
   would mean an append was cut, and the next save's line should then say
   `mode=rewrite why=torn`.
