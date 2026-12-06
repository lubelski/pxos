# Datebook

Datebook will be PxOS's calendar, in the spirit of Palm OS's Date Book:
events with a title, a date, a start and end time or all day, and a note.
Repeats and alarms are for a second version. The screens are being
designed; this page is about the part that does not depend on them: the
event as a record in the record store, kept the way memos and tasks are
([storage.md](storage.md)). There is no Datebook screen and no launcher
entry yet.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Events | `src/ui/datebook.h` | An event, its fields and body in the store, what Import and Restore make of a file (`normaliseEvent`, `eventRules`), which events touch a day (`eventsOnDay`, `eventsInDays`), and `EventBook`. |
| The collection | `src/main.cpp` | `events`, the file `/store/events.db`: loaded at boot, copied to the card, in every snapshot, brought back by Import and Restore. |
| Tests | `test/host/test_datebook.cpp` (`test_datebook` in `scripts/host_test.sh`) | |

## An event

An event is one record ([storage.md](storage.md#a-record)). Its own fields,
after the store's lines:

| Field | What it holds |
|---|---|
| `start:` | The first day, `2026-12-08`, for an all-day event; the day and the time it starts, `2026-12-08 09:30`, for a timed one. |
| `end:` | For an all-day event, its last day: the start's day for one day, `2026-12-10` for three days from the 8th. For a timed one, the day and time it ends, which may be a later day: `2026-12-09 01:00`. |

The body is the title, one line, then, when there is a note, a blank line
and the note, as a task's description and note are. The record's title is
the title. Title and note together hold at most 4,000 bytes, as a memo.
The record version is 1.

Whether an event is all day is the start's form: a day alone, or a day
and a time. No other field says it, so the file cannot say two things at
once.

## On the card: an event as a plain-text file

Every event is a file, `/pxos/events/<id>.txt`, as every record is
([storage.md](storage.md#on-the-card-one-text-file-per-record)):

```
id: 7c3e9a10
v: 1
rev: 1
hash: ef42b7bfb725aca1
created: 2026-12-05T09:00:00
modified: 2026-12-05T09:00:00
start: 2026-12-08 09:30
end: 2026-12-08 10:15

Dentist

Bring the insurance card.
```

An all-day event of three days:

```
start: 2026-12-28
end: 2026-12-30

Trip to the coast
```

and one over midnight:

```
start: 2026-12-31 22:00
end: 2027-01-01 06:45

Night train
```

- Days are year-month-day and times 24-hour, `HH:MM`, with a space
  between (RFC 3339 allows the space; reading takes ISO 8601's `T` too,
  `2026-12-08T09:30`). Minutes only: an event has no seconds.
- Lines Datebook does not know are kept as they are, after its own:
  adding one needs no migration.
- The card copy, snapshots (`events.txt` beside `memos.txt` and
  `tasks.txt`), Restore and Import treat events as they treat memos and
  tasks, with the same guarantees: a damaged entry in flash is counted
  (`ui: store load app=events ... damaged=1`) and the rest load; a
  snapshot whose `events.txt` holds a record that does not read is not
  restored (`ui: restore ... failed=read app=events damaged=1`), so no
  event is removed for want of reading it. A snapshot from before
  Datebook has no `events.txt` and leaves the events as they are.
- **Sync** of events is not built (Tasks are not synced yet either). The
  card file is the form sync would carry: the store's lines, Datebook's
  fields, the body.

## Times: the organizer's wall clock

A time is local wall-clock time with no time zone: `09:30` is 09:30
wherever the device is, as iCalendar's "floating" times are. The device
has no time zones. Its clock chip holds local time, and the store's own
`created:` and `modified:` lines are that local time already, so an
event's times are the same kind of time as everything else on the
device. Palm's Date Book kept its events the same way. What it costs: a
person who travels across zones sees an event at the hour it was typed,
not shifted, which for a paper-diary-like organizer is usually what is
wanted. A desktop that syncs events later can treat them as floating
times, or attach the desktop's own zone; that is sync's question.

## What Import and Restore make of a file

A file read in by Import or Restore is put into Datebook's form
(`normaliseEvent`), as a task's is:

- **The end is settled against the start.** No end, an end that does
  not read, or one before the start, is the start's: the same day for an
  all-day event, no length for a timed one. A timed event's end may be a
  time alone, `end: 10:15`, meaning the start's day, or the next day
  when it is at or before the start: `start: 2026-12-31 22:00` with
  `end: 01:00` ends at 01:00 on the 1st of January. An all-day event's
  end may carry a time, which is dropped.
- **A start that does not read** leaves the event **undated**: it is
  kept, title, note and all, with its `start:` and `end:` lines exactly
  as they were, so the file on the card still says what the person
  typed. An undated event touches no day. A person fixes the line on a
  computer and Imports again. Giving it a date on the device (when there
  are screens) replaces the old lines. `EventBook::load()` counts them
  (`undated`).
- **A file with no header** whose first lines are fields with a `start:`
  among them, then a blank line, takes those lines as its fields. So an
  event can be typed on a computer:

  ```
  start: 2027-01-15 19:30
  end: 22:00

  Concert

  Row F
  ```

  becomes an event on the 15th of January; Import then writes our header
  over it and renames the file to the event's id, as it does a memo's.
- **Any other file with no header** is an undated event, its first line
  the title and the rest the note.

## Room for repeats and alarms (v2)

v2's repeat rule and alarm will be new fields, after `start:` and `end:`:
for example `repeat: weekly mon` and `alarm: 10m` (the words are v2's to
choose). This build keeps any field it does not know, in its order,
through its own saves, and Import and Restore keep them too, so a v2 file
read or edited by this build loses nothing, and no change of format is
needed. The record version stays 1 while v2 only adds fields; it goes up
only if an existing field's meaning changes. What a v1 build cannot do is
act on them: it shows a repeating event once, on its first day, and
sounds no alarm.

## Which events touch a day

`eventsOnDay(events, day)` and `eventsInDays(events, first, last)`
(`EventBook::onDay`, `inDays`) are what a day view and a week or month
view need.

- **An all-day event** touches every day from its start to its end.
- **A timed event** touches the day it starts and every day up to the one
  holding its last minute: an event that ends at 00:00 does not touch
  that day; one of no length touches its own day, at 00:00 too.
- **The order on a day:** all-day events first, the one that began
  earliest first, then the order they were made; then timed events by
  when they start (one that began the night before first), then when
  they end, then the order made. The order made is the collection's
  order (`born`), never a time.
- **A range** gives each day an event touches, with the event, by day,
  then in the day's order. Days nothing touches have no entry.
- Undated events touch no day.

**What it costs.** Both scan every event once and sort what they find:
O(n) for n events, plus k log k for the k found. There is no index by
day. `EventBook::all()` parses every record into an `Event` once per
change of the collection, O(n), and the queries run over that.
`test_datebook` times a year of 1,097 events (four a weekday and an
all-day one a week) on the host, with the sanitizers on: about 50 to 60
µs a day's query, about 50 µs a week's, and about 400 µs to parse all
1,097. On the device, slower by an unmeasured factor (an ESP32-S3 at 240
MHz, the records in PSRAM), a day's query is believed to be well under a
few milliseconds and a parse after a save a few tens of milliseconds:
small against a screen's refresh. Not measured on the device. An index
by day would be the next step if a month view of several years of events
shows otherwise.

## Limits

- None of this has run on the device. The host tests and the simulator
  run the same code; the simulator loads the empty collection at boot,
  copies it to its card and writes `events.txt` in each snapshot.
- No screen: events can be made only by Import (or Restore) until
  Datebook has one.
- Preferences > Storage shows Memos' and Tasks' counts only; events'
  copies are counted in its "waiting" row.
- The first boot of this build takes a new snapshot even when nothing
  changed, since the store's state now names the events collection.

## What to try on the device

- Boot with a card: `ui: store load app=events records=0 ... reason=new`,
  `ui: card catchup app=events records=0 ...`, and the next snapshot's
  folder holds `events.txt`, readable.
- On a computer, put the concert file above in `/pxos/events/` as
  `concert.txt`; Preferences > Storage, Import…: "Import 1 new event?".
  After it, the file is `<id>.txt` with our header and
  `end: 2027-01-15 22:00`.
