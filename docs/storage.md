# The record store and its card copy

Every app keeps its items as records in one store: Memos now, tasks,
contacts and events later. Internal flash holds the one authoritative copy,
one file per app. The microSD card holds a plain-text copy of every record,
one file each, that any computer can read. Nothing on the card is read back
into the store: the card is a copy, and later its history.

Snapshots, Import from the card, Restore and Eject are not built yet. The
store leaves room for them (see "What comes next").

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Records | `src/store/record.h` | A record's parts, ids, the content hash, and the card file's format: writing it, and reading its header back. |
| Collections | `src/store/collection.h` | One app's records in one file in flash: loading, saving, deleting, compaction. |
| Files in flash | `src/store/files.h`, `src/main.cpp` (`LittleFsStoreFiles`) | The folder `/store` in the data partition's littlefs. `MemoryFiles` stands in for it in the tests. |
| The card copy | `src/store/card_copy.h` | What to copy and when (the main loop), and the card I/O (the worker). |
| The worker | `src/store/card_worker.h`, `card_worker_esp32.cpp`, `sim/card_worker.cpp` | A FreeRTOS task on the device; the main loop in the simulator. |
| The bench | `src/store/bench.h` | The measurement, run over serial. |
| Memos on it | `src/ui/memos.h` | `MemoBook`, and moving the old memo files in. |
| Preferences > Storage | `src/ui/app.cpp` (`drawStorage`), `src/ui/storage.h` | Each app's records and the card copy's state. |
| Tests | `test/host/test_store.cpp`, `test_ui.cpp`, `sim/scenarios/ui-card-copy-*.txt`, `ui-migrate.txt`, `ui-bench.txt` | |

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
| fields | The app's own `key: value` lines, in its order. Keys are 1 to 32 of `a-z`, `0-9` and `-`; values are one line. Fields the store does not know about are kept as they are. Memos has none yet. |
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
(`/store/memos.db` for Memos). Boot reads one file per app. That is the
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
record's size, to the end of the file. When the entries that are no longer
current (older revisions, deletions already copied, card marks) are more
than the current ones and at least 16 KB, the next save writes the file
whole instead: to `memos.db.tmp`, then renamed over `memos.db`
(compaction). Why append: a save then costs about one record, whatever the
size of the store, where rewriting the whole file costs the whole store
every time, and the probe measured littlefs writing at roughly 100 ms per
small file created. Appending is safe on littlefs, which commits a file
when it is closed: the probe's 40 resets in the middle of saves left every
file whole, old or new. The bench times both ways on the device, so the
choice can be checked (below). Saves happen on Done, when a memo is left,
on a delete and before sleep, never on a keypress.

**When something goes wrong:**

- An entry that fails its CRC or whose lengths are impossible is damaged:
  it is skipped and counted (`damaged=`), and reading goes on from the next
  `X4RE`. The rest load. If the damaged entry was a record's latest, its
  previous revision is what loads.
- An entry cut off by the end of the file is a torn tail: an append that
  failed partway, the partition full for example. It is left out, and the
  next save rewrites the file without it.
- A file that is there but is not a store file, is of a newer format, or
  does not read, is left exactly as it is. The app keeps its records in
  memory, every save is refused ("Not saved"), and nothing is written over
  what a person might want to recover.
- A rewrite cut off between its two steps leaves the old file whole and a
  temp file, which the next load removes. If the old file is gone and the
  temp is whole (a rename that could not replace and was done as a delete
  and a rename), the next load takes the temp up.
- A save that does not reach flash keeps the change in memory. The next
  save that works writes it too.

**Deletions** are entries of their own (tombstones). The store keeps a
deleted id until the record's card file is removed; the rewrite after that
forgets it.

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

Every record is a file at `/x4-pro-organizer/<app>/<id>.txt`, for example
`/x4-pro-organizer/memos/3f9a0c12.txt`:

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
| This revision, but its fields or body changed since (its hash no longer matches) | Left alone, as a person's edit; the store keeps its own copy. Import, in a later PR, is where such an edit comes in. | `edited` |
| A deleted record's file, or its temp | Removed. | `removed` |
| A file at a record's name that is not ours | Left alone; the record keeps waiting. | `foreign` |
| Any other file in the folder | Left alone. | `left` |

Records go to the worker 24 at a time, so memory holds one batch of files,
not the whole app's. A file that could not be put right marks its record
waiting again.

**What is never touched.** A file is written over or removed only when it
begins with our header naming an id the store knows (`parseCardFile` in
`record.h`): an `id:` line first, rev and hash lines, then a blank line.
A temp file counts as ours with just its first line, since a cut-off write
may have left only part of it. Nothing outside `/x4-pro-organizer/` is ever
asked for: every path is built from `storage::kCardFolder`, the device
driver refuses any other, and the model card in the tests and the simulator
counts any such request (the simulator exits 4). Nothing formats the card.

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

Sleep calls `CardCopy::pause()`: the worker stops after the file in hand,
the card is powered down, and what is left waits for the wake. The store's
card marks are written to flash first. Restart does the same.

**The I2C bus.** The clock chip shares SDA 39 and SCL 38 with the touch
controller (GT911) and the battery gauge. The worker never uses it: record
times are read by the main loop when it saves, as touch, the gauge and
sleep already were, so every I2C transaction comes from the one loop and
needs no lock.

## Preferences > Storage

Under the card's rows and a rule:

- **Memos:** how many records Memos holds ("9 records"). One row per app
  that keeps records, as more arrive.
- **Card copy:** "Up to date", or how many records' files are waiting ("2
  waiting"): saved in flash and not yet on the card, or deleted with their
  file still there. "Not available" when the data partition did not mount.
- **Internal:** the data partition's used and total bytes.

The panel redraws itself when the card copy moves on, or a check finds the
card in or out (`ui: storage changed`).

| Card out, two copies waiting | Put back, after Test card |
|---|---|
| ![](screens/storage-card-out.png) | ![](screens/storage-card-back.png) |

These are the simulator's screens (`ui-card-copy-1`), so the speeds are
made up.

## Log lines

| Line | When |
|---|---|
| `ui: store load app=memos records=9 deleted=0 damaged=0 torn=0 pending=0 bytes=1536 ms=12 reason=none` | Each app's file read at boot. `pending`: copies waiting. `reason`: `none`, `new`, `adopted_tmp`, `unavailable`, `read_failed`, `bad_header`, `newer_version`, `tmp_damaged`. |
| `ui: store save app=memos mode=append entries=1 bytes=180 file_bytes=4021 ms=85 ok=1` | Each save appended. `entries` counts the record and any card marks written with it. |
| `ui: store save app=memos mode=rewrite why=compact records=9 bytes=1536 ms=310 ok=1` | Each save that rewrote the file. `why`: `new` (the first), `compact`, `torn`, `create`, `asked`. |
| `ui: memos migrate found=... moved=... verified=... removed=...` | The first boot on old memo files. |
| `ui: card copy app=memos id=0000000a rev=2 written=1 verified=1 pending=0 ms=96` | Each file written after a save. |
| `ui: card copy app=memos skipped=2 reason=no_card` | A job that found no card (or `refused`: two failed writes). |
| `ui: card catchup app=memos records=10 ok=8 written=0 replaced=1 finished=0 verified=1 removed=1 edited=0 left=0 foreign=0 failed=0 pending=0 mounted=1 ms=410` | Each full catch-up, counted as in the table above. |
| `ui: card worker started=1 core=0 stack=12288` | Boot. |
| `ui: heap when=boot free=... min_free=... psram_free=...` | Boot and around the bench. Device only. |

## The bench

A measurement for the coordinator, over the serial console. Type
`bench 100` or `bench 500` and Enter (at most 2000). It:

1. removes any `/store/bench.db` an earlier bench left;
2. saves N records of 300 bytes, one at a time, into a scratch collection
   named `bench`, timing each save;
3. rewrites the whole file, as compaction does, and times it;
4. loads the file into a fresh collection and times it (a cold load);
5. hands the N records' files to the card copy, which writes each to
   `/x4-pro-organizer/bench/`, reads it back, and then removes them all and
   the folder, in the background;
6. removes `/store/bench.db`.

```
ui: command bench n=100
ui: heap when=bench_start free=... min_free=... psram_free=...
ui: bench start n=100 app=bench
ui: bench save n=100 failed=0 rewrites=1 total_ms=... min_ms=... median_ms=... max_ms=... last_ms=... file_bytes=...
ui: bench rewrite n=100 ok=1 bytes=... ms=...
ui: bench load n=100 records=100 damaged=0 bytes=... ms=...
ui: bench card queued
ui: bench done n=100 store_removed=1
ui: heap when=bench_done ...
ui: bench card n=100 written=100 verified=100 failed=0 ms=... per_file_ms=... max_ms=...
ui: bench card cleanup removed=100 left=0 folder_removed=1 ms=...
```

`rewrites=1` is the file's first write. The save times are the append
path; `bench rewrite` is what one compaction of N records costs. The screen
does not respond while the saves run (seconds at 500). It never opens
another app's file, and on the card it touches only its own folder; the
host test and the simulator check that the memos' files in flash and on
the card are unchanged after it.

## What comes next

Snapshots, Import, Restore, and Eject and Use card are the next PR. The
seams for them:

- The card's folders are per app, so snapshots can sit beside them
  (`/x4-pro-organizer/backups/...`) without touching the copies.
- `edited` files are found and left: Import is where a person's edit comes
  back in, through `put()`, as a new revision.
- rev and hash in every file are what Import and a later sync compare.
- `CardCopy::pause()` and `resume()` are what Eject and Use card need.
- Restore can put records back through `Collection::insert()`, which keeps
  ids, times and order.

## Limits

- None of this has run on the device. The host tests and the simulator run
  the same code over model flash and a model card; timings there are made
  up.
- Every app's records are held in memory, as Memos was before: about 150 KB
  of internal RAM for 500 memos of 300 bytes, since small allocations go to
  internal RAM, not PSRAM. The bench's heap lines show how much is left.
- "Hundreds" of records per app is the case designed for. At thousands, a
  boot reads a larger file and a catch-up reads every card file; both grow
  with the count.
- A catch-up cut off by a card taken out leaves the records it had not
  reached as they were: marked copied if they were before. The next full
  catch-up (the card found again, or Test card) checks them.
- The card marks of copies made since the last save are written with the
  next save or before sleep. After a restart before then, those records
  show as waiting until the boot's catch-up finds their files right.
- Times come from the clock chip's own time, which is set only by the
  storage probe for now. Setting it from Preferences is not built.

## What to try on the device

In this order:

1. **The first boot.** Read the `ui: store load` and `ui: memos migrate`
   lines: `found` should be the number of memos the device had, `damaged=0`,
   `verified` equal to `found`, `removed` one more (the book record). Open
   Memos: every memo there, in the same order. Note the store load's `ms`.
2. **The card copy at boot.** With a card in: `ui: card catchup ...
   written=N verified=N`, where N is the memo count. On a computer, the card
   has `/x4-pro-organizer/memos/` with one `.txt` per memo, each readable,
   and nothing else on the card changed.
3. **A save.** Edit a memo and press Done. Note the `ui: store save
   mode=append ... ms=` and `ui: card copy ... ms=` lines, and whether
   typing or the refresh stuttered while the card file was written.
4. **The bench.** `bench 100`, then `bench 500`. Report the save median and
   maximum, the rewrite and load times, the card's `per_file_ms`, and the
   heap lines. These decide whether appending was the right call and where
   compaction's threshold should sit.
5. **Card out and back.** Take the card out, edit a memo, delete one:
   Preferences > Storage shows "2 waiting" and "No card". Put it back and
   tap Test card: the panel goes to "Up to date"; the deleted memo's file is
   gone from the card.
6. **Sleep and wake.** Press the power button, wake it: the panel says the
   card is Ready again shortly after the screen is up, with no wait before
   the screen. A memo edited just before sleep has its file on the card
   after the wake.
7. **A reset in the middle of a save** (USB reset while pressing Done
   repeatedly): every boot's store load should say `damaged=0`; `torn=1`
   would mean an append was cut, and the next save's line should then say
   `mode=rewrite why=torn`.
