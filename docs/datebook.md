# Datebook

Datebook is PxOS's calendar, in the spirit of Palm OS's Date Book: events
with a title, a date, a start and end time or all day, and a note, seen a
day, a week or a month at a time. Repeats and alarms are for a second
version. The design is page "Datebook" of the PxOS Figma file
(52wsaxxVcZibSB6XjRVV3g, node 249:2), approved by the owner on
2026-12-05 with the four proposed options A: time slots for the day, the
week as seven bands, Up and Down turning the page, and the views as push
buttons at the foot. The owner had misread the stacked options: the week
is option B, Palm's grid of bars (row 2b), since 2026-12-05; the views are
picture buttons, so more views can join them; and each view has previous
and next arrows at the title row's right.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Events | `src/ui/datebook.h` | An event, its fields and body in the store, what Import and Restore make of a file (`normaliseEvent`, `eventRules`), which events touch a day (`eventsOnDay`, `eventsInDays`), the Day view's rows (`daySlots`), and `EventBook`. |
| The screens | `src/ui/app_datebook.cpp` | The Day, Week and Month views, typing a title in place, Event Details, Event Time, Go to Date, the note, Datebook Preferences and where Datebook was left (`kDatebookPrefs`, `kDatebookState`). |
| Shared layout | `src/ui/app_layout.h` | Event Time's and Go to Date's places, at Classic's sizes as Set Time's are. |
| The Mac's own calendars | `src/store/outside.h`, `src/ui/datebook.h` (`EventBook::setOutside`, `focus`), `src/ui/app_datebook.cpp` (`openOutsideEvent`) | Kept by the sync's step 8; shown after Datebook's own events, read-only (`test_datebook_outside`). |
| The note's editor | `src/ui/app.cpp` | The memo editor, used for an event's note (`Screen::EventNote`), as Tasks uses it. |
| The collection | `src/main.cpp` | `events`, the file `/store/events.db`: loaded by the App at boot, whether Datebook is opened or not, so the card copy, every snapshot and the whole-device backup a sync sends hold them (`test_datebook_backup_without_opening`); brought back by Import and Restore. |
| Tests | `test/host/test_datebook.cpp` (the record), `test/host/test_ui_datebook.h` (part of `test_ui.cpp`), `sim/scenarios/ui-datebook.txt` | |

## The Day view

The title tab is the day shown, "5 Dec". At the title row's right, in
every view, previous and next: "<" and ">", 44 px each (the touch floor),
in 3 px strokes as the device bar's arrows. They move by the view's unit
(a day, a week, a month) whatever page a busy day shows, and open a day
on its first page.

The week's seven letters that sat beside the tab until then went: with
the arrows, Classic's "30 Dec" tab, seven 44 px letters and two 44 px
arrows need 506 px of an upright 480, so they fit in Compact and turned
only. One rule for every font and way of holding it seemed plainer than a
strip that comes and goes; the arrows step a day, and the Week view opens
any day of the week with a tap on its heading.

- **A row an hour,** 44 px, from Day starts (8:00) to Day ends (20:00),
  earlier or later when an event is (`daySlots`). An empty hour is a
  dotted rule, the Week view's light stipple (one pixel in four;
  `chrome::lightRule`, 2 px dashes every 6 px until 2026-12-12); tapping
  it starts an event there.
- **All-day events** sit above the hours, a row each, "All day" where a
  time would be, a 2 px rule under them.
- **A timed event** takes the row of its start time: an hour on which an
  event starts shows the event, not an empty slot, and one off the hour
  (12:30) gets a row of its own, which stands in the place of the next
  hour when it runs across it (12:30 to 13:30 hides 13:00). Two at the
  same time take two rows, the longer first. A bar beside the time runs
  for the event's length, into the rows it covers; overlapping events'
  bars stand side by side (up to three lanes are drawn apart). A note
  mark at the right says there is a note; tapping it opens the note.
- **Compact** keeps the 44 px rows (the touch floor), so each row holds
  two of its lines: the end time under the start ("9a", "–10a"), and
  a title of two lines before it is cut with an ellipsis. Classic, Thin
  and Block show one line, cut to the row.
- **Pages.** A day taller than the page shows the scroll bar; a page after
  the first repeats the last row of the one before. Below a day's last row
  the page stays blank.
- An event across midnight shows on its second day from 0:00.

## The Week and Month views

- **Week:** Palm's grid of bars (row 2b). The week shown, Monday to
  Sunday ("30 Nov – 6 Dec" in the tab), a column a day under its heading
  ("M 30", today's black; in the font's bold where "W 30" fits a column,
  else Compact's bold). The columns run to the area's right edge, each
  `(right - x0) / 7` wide, the last taking what is left over (62 px and 68
  in Classic upright; until 2026-12-12 the grid stopped 8 px short). The
  hours down the left on one scale for the whole week, Day starts to Day
  ends, earlier or later when an event of the week is (44 px an hour for
  8:00 to 20:00 in Classic upright).
  - **The hours' labels are the even hours,** so noon always has one; where
    even hours are closer than a line of the labels' font, every fourth.
    The last hour's label, which would run into the grid's foot, is not
    shown, nor one that would run into the rule over the grid's top (the
    first hour's, when it is even, such as 8:00, the default Day starts):
    the same rule at the top as at the foot, the owner's choice after
    seeing "8a" cut by the rule (2026-12-12). A labelled hour's line is a light stipple, one pixel in four
    (`chrome::lightRule`); an unlabelled one's one in eight. Every hour was
    labelled until 2026-12-12 (the owner: label every other hour, so the
    lines between read lighter). The lines between the days are every
    other pixel, Monday's left edge too, and the grid's foot is a 1 px
    solid rule, 8 px of paper above the buttons, in place of the last
    hour's dotted line.
  - **Each timed event** is a black bar from its start to its end, 2 px in
    from its column's sides (6 until 2026-12-12). **Where events overlap**
    (one another, or through others of their group), the group's first,
    the earliest start and the longest at the same start, is 90% of the
    bar's width at the left; each later one is 90% at the right, drawn
    over it in order of start, with a row of paper round it where it sits
    on the bars under it (`stackOverlaps` in datebook.h). An event that
    overlaps none has the whole width. Bars side by side in narrower lanes
    did this until 2026-12-12; the owner chose the overlap over five rounds
    of mockups. **Events that start together stand side by side:** where
    a bar's top is less than a title's line (18 px, a line of Glance with
    the bar's padding) below the one before it in order of start, the two
    share their room in lanes, split evenly 2 px apart, so the later one
    hides no title. Taken pair by pair in order of start, such bars chain
    into one row (0, 15 and 30 px apart make three lanes); the row is the
    whole width when it is all its group, else the 90% at the left (the
    group's first row) or at the right (a later one, drawn over the
    rows before it, at least a line below every top in them). The owner
    chose this after seeing two events at 14:00 where the shorter covered
    the longer's title (2026-12-12). A lane narrower than a word shows the
    letters that fit.
  - **A bar shows its title** in [Glance](fonts.md#glance), white on
    Datebook's own bars and black inside the Mac's outlined ones: by words,
    as many lines as the bar holds, 3 px in from its edges (2 until
    2026-12-12), a line every 14 px (capitals and descender, and a row of
    paper). A bar under 18 px shows none (upright a quarter hour; turned a
    half hour). Lines past what the bar holds are not shown, and nothing
    marks the cut, since a tap shows the title whole; a word wider than the
    bar shows the letters that fit; a line cut short does not end on "&",
    "/" or "-" (`wrapWordsUnmarked` in text_fit.h). Upright in Classic a
    bar is 58 px wide, 52 px of text, about 9 characters; turned 93 px,
    about 15. The owner asked for it after first using Datebook: text "not
    supposed to be read outright, but is supposed to invite you to tap, or
    to remind you what you already read" (2026-12-11), and chose the rules
    on a Figma board. A title is never logged; the log has counts and ids
    only.
  A night across midnight is a bar to the day's foot, then one from the
  next day's top.
  - **The all-day strip** under the headings has as many rows as the
    week's busiest day has all-day events, up to three, 12 px a row; a
    week with none has no strip, and the grid starts higher. Each event is
    a mark 9 px tall with a 1 px border, 4 px in at a day where it starts
    or ends and running to the column's edge where it continues; a
    multi-day one runs across its days. A day with more than three shows
    two marks and Compact's ellipsis in the middle of the third row. Until
    2026-12-12 the strip was always two rows, the marks' borders 2 px, and
    a day with more showed one mark and "+N".
  - **A tap anywhere on the strip opens it** over the top of the grid,
    which keeps its place: white from the strip's top, a 20 px row for each
    all-day event of the busiest day, each event one mark 18 px tall with a
    1 px border, 2 px in as the bars are, across its days and titled in
    Glance from its first day, one line cut at a word; under them a 2 px
    rule and a 3 px checkered shadow. The next tap, on the strip or
    anywhere else, closes it and does nothing else. The log says `ui:
    datebook week strip=open rows=N marks=M` and `strip=closed`. A
    multi-day event keeps one row across its days in the open strip; the
    closed strip's rows are each day's own order, as before.
  - **A tap on a bar** (a short bar is reached within the touch floor;
    where bars overlap, the one on top under the finger) shows its day,
    time and title over the headings, the bar outlined, until the next
    tap. **A second tap on that bar, or a tap on the title shown, opens its
    day** in the Day view, on the page that holds the event, the event
    chosen (Delete Event… acts on it). This is the design's own caption ("A
    second tap on it opens the day"); the title being a target too means a
    finger that lands a little off the thin bar still gets there. Any other
    tap puts the title away. An all-day event's mark is no longer tapped
    alone: the strip opens instead.
  - With no title shown, a day's heading or its empty column opens that
    day.
- **Month:** "December 2026", the days' letters, and always six weeks of
  cells, so the grid keeps its place from month to month (design axiom
  3). The grid runs to the area's edges, with lines only between the
  days and none down the far left or right: even columns, the last
  taking what is left over, as the Week view's do (the owner,
  2026-12-12: "get rid of the far left and far right vertical lines and
  just run the UI to the edges"; until then it was framed, 2 or 3 px in
  from each side). A cell has its number, today's in black, and a mark
  per event: a black bar for a timed one, an outlined bar for one all
  day, which runs across the cells of a multi-day event. Up to three
  marks, then "+N", under them or, where the cell has no room, at its
  top right. The day last shown has a light stipple behind it
  (`chrome::lightStipple`: in Mono a dot where the screen's y is even
  and x + y a multiple of 4, one pixel in eight; in Gray4 light gray),
  over the cell's inside and kept 1 px clear of its number, marks and
  "+N"; until 2026-12-12 it was a 3 px outline, which the owner replaced
  with a background "rather than inventing new lines". Other months'
  days are blank and take no tap. Tapping a day opens it.

## Moving around

- **Up and Down** (the device bar, the side buttons, the scroll bar's
  arrows) turn the page, as in every PxOS app: a busy day's next page,
  then the next day; before a day's first page, the previous day's last.
  In the Week view a week, in the Month view a month.
- **Previous and next** at the title row's right move a day, a week or a
  month, whatever the page.
- **The views are picture buttons** in a row after New, their borders
  shared, the view shown pressed (black, its picture white). Each is
  square, as tall as a button (56 px in Classic, the 44 px floor in
  Compact), its picture 27 px in whole pixels, each a shape of its own
  that reads at a glance: Day, a 4 px bar down the left and four 3 px
  rows beside it; Week, seven 2 px columns; Month, a grid of sixteen 5 px
  cells. No Palm artwork. Until 2026-12-06 each was a page's frame with
  rows, columns or a grid inside, which the owner found too alike. Six fit after New
  on an upright screen in Classic (room for three views more; five with a
  12 px black border on both sides), eight in Compact, more turned
  (`datebookViewButtonsRoom()`). Each shows the day last shown.
- **New and the views sit 8 px above the device bar** in all three views
  (`datebookButtonsTop()`), lower than the system's row of buttons (16 px
  above it at Classic's line, 11 at Compact's), so the Week view's grid
  can end in a rule centred between them and the buttons. It is
  Datebook's alone on trial: the owner wants the room to prove itself here
  before it is the system's (2026-12-12). With the keyboard open they sit
  where the system's do.
- **A 1 px rule across the area, 8 px of paper above the buttons,** is
  the foot of every view (`datebookRuleY()`): the Week view's grid ends on
  it, the Month view's last row of cells too, and the Day view's rows and
  its scroll bar end above it. It was the Week view's alone until the
  owner asked for "the action bar on those two to match the week views"
  (2026-12-12).
- **Options > Go to Today** shows today in the view shown; **Go to
  Date…** opens Set Date, titled Go to Date, with a Today button that
  goes straight there.

## The Mac's own calendars

Events from the Mac's calendars (iCloud, Google, Exchange: whatever its
accounts hold), which the person chose in PxOS Sync and a sync brought
([sync.md](sync.md#outside-calendars)), show beside Datebook's own,
read-only:

- **Outlined in the Week view:** a bar is a 1 px black outline, white
  inside, and an all-day mark is white inside its border. **Thinner in
  the Day view:** a solid black bar 3 px wide, where Datebook's own are 5.
  **Thinner in the Month view** too: a timed mark is a solid black bar
  3 px tall, where Datebook's own are 5, and an all-day mark is white
  inside its border. Gray (a checkerboard on the 1-bit panel) filled all
  three until 2026-12-12, when the owner found it "is leading to some
  obvious ghosting". Datebook's own stay black and full size, so the two
  read apart at a glance. In the Day view the calendar's name sits at the row's
  right, small, where a note mark would be (they have no notes).
- **A tap shows it,** title, day and time, calendar and place, in an alert
  titled "From the Mac" whose last line is "Change it on the Mac.", and
  Done. Its title is not typed into, Event Details does not open, and
  Delete Event… never acts on it. The Week view's title over the headings
  names its calendar after the time.
- **They are kept apart** from Datebook's own events: not in the store's
  `events` collection, the card copy, snapshots, the whole device's backup,
  Import, Restore or Preferences > Storage's count. The next sync replaces
  them, a calendar at a time, and one the person unticks on the Mac goes.
- **Times** are the Mac's wall clock when it read them: an event at 9:30 in
  Paris shows at 9:30 if the Mac was in Paris then. Repeats come expanded,
  each occurrence an event of its own.
- **Memory:** Datebook reads the events of the nine weeks around the day
  shown (`EventBook::focus`), so a calendar of thousands costs a few
  months of them; the rest stay as the card text in PSRAM.

## Adding and editing

- **Typing in place.** An empty hour tapped starts an event there, an
  hour long, its title typed in place with the keyboard open, as a task's
  description is typed in Tasks; the day turns to the page with the row
  above the keys. A title tapped is typed into, the cursor where the tap
  was. Return ends the title; the Keyboard control closes the keys and
  saves; a tap elsewhere saves. A title left empty throws the event away,
  as an empty task is (unless it has a note).
- **New** starts one the same way at the next free hour: after the
  clock's on today, from Day starts on another day. In the Week or Month
  view it opens the day last shown. A letter typed with the keyboard open
  and no title being typed starts one too, as Tasks' list does.
- **Event Details** opens from an event's time (or "All day"): Date (Set
  Date, titled Event Date: the event moves, its days with it), Time (Event
  Time, below), Note (the note's first line; tapping it opens the note),
  and OK, Cancel and Delete…. OK keeps the changes, Cancel drops them.
- **Event Time:** Start and End as two fields, the chosen one black, and
  Set Time's digits with Up and Down under them, on the clock Preferences
  chose; on the 12-hour clock am and pm sit beside All day, and choose the
  chosen field's half of the day. Tapping
  the hour or the minutes chooses which Up and Down step: the hour by one,
  the minutes by five. The hour runs through the whole day on either
  clock: Up from 11 am is 12 pm, and am or pm follows. Start moves End with it, keeping the length; an End
  before Start ends the next day, and the field says so ("9:00 Sun").
  **All day** turns the fields into days, Starts and Ends, with Set Date's
  digits where the time's were: Starts moves Ends with it, and Ends is
  never before Starts. Unticked, the event is an hour from Day starts.
- **Delete…** (Details, or Record > Delete Event…, which acts on the
  event last tapped) asks "Delete this event? It cannot be undone." The
  note goes with the event.
- **The note** is the memo editor, as Tasks' note: Note in the tab, the
  event's title at the right of the title row, Done and Delete…. Done goes
  back to Details when it came from there, else to the day. Delete… asks,
  then removes the note and keeps the event. Record > Delete Note… does the
  same.

## Menus and Preferences

Record: New Event, and Delete Event… once an event has been tapped. In a
note, Record holds New Event and Delete Note…. Options: Go to Today, Go to
Date…, Preferences… and About.

Options > Preferences… opens Datebook Preferences, built as Memos' is,
kept in NVS as `ap-datebook` (13 bytes) and in each snapshot's
settings.txt as `datebook-<key>: <choice>`:

| Preference | Choices (default first where it is first) | What it does |
|---|---|---|
| Font | System, Classic, Thin, Compact, Block | Everything in Datebook, its dialogs and the note too, as Tasks' Font. Datebook lays out for the font's line ([layout.md](layout.md)). |
| Day starts | 4:00 to 12:00, 8:00 by default | The first hour the Day view shows when no event is earlier. |
| Day ends | 16:00 to 23:00, 20:00 by default | The last hour it shows when no event is later. |

Day starts and Day ends are shown on the clock in use, "8:00 am" and
"8:00 pm" on the 12-hour one; settings.txt and the log keep the words
above.

## 12 or 24 hours

Every time Datebook shows follows Preferences > General's clock
([clock.md](clock.md#12-or-24-hours)), 12-hour by default. Datebook was
24-hour only until 2026-12-11. On the 12-hour clock:

- **The Day view's times** are short, as the Week view's hours are: "9a"
  for a whole hour, "12:30p" for any other, and the end the same way
  ("–10a", "–1:30p" in Compact's two lines). The digits are in the
  view's font and the "a" or "p" right after them in the small font
  ("All day"'s), in a column of their own so the digits keep one right
  edge. The column is that much wider than the 24-hour clock's, and the
  titles start that much later. Until 2026-12-12 they were "9:00 am" and
  "–10:00 am"; the owner asked for "the same 9p treatment for the day
  view" as the week's hours.
- **The Week view's hours** are the shortest that read clearly: "8a",
  "12p", "8p", against "8:00" and "20:00" on the 24-hour clock. The
  labels' column is as wide as the widest of the day's, so the short
  forms give the days' columns the room "8 am" took (until 2026-12-12).
- **A span** says am or pm once when both ends are in one half of one day:
  "9:00 – 10:00 am", but "11:00 am – 1:00 pm" (Event Details, the Week
  view's band, the Mac's events' alert).
- **Event Time** has am and pm beside All day ([above](#adding-and-editing)).

The record keeps minutes from midnight and its files `HH:MM`; the log
keeps the 24-hour form (`ui: event time 10:00 – 9:00 Sun`).

## Turned

Turned (800 x 480), the Week view is the same grid, plainly fitted: its
columns wider (97 px in Classic) and its hours closer, New and the views
at the lower left as upright. The
two-page spread drawn for option A went with it. The Day view shows fewer
hours a page, and the Month view's cells are shorter, their "+N" beside
the number.

## Where Datebook was left

`as-datebook` (22 bytes): the view, the day shown plus one, and the event
whose note was open (0 for none). From the launcher Datebook opens on
today in the view it was left in, as Palm's opened on today; after a deep
sleep it comes back to the day it was on, and to the note when one was
open.

## Choices made in building it

The design's own choices stand, with these, each the plainest that
worked:

- **The title tab opens the menus,** as in every PxOS app, not Go to
  Date: the tab is where the menus are on every screen, and a tab that
  did something else here would be the one exception. Go to Date… is in
  the Options menu instead, beside Go to Today.
- **Minutes step by five** in Event Time (Set Time steps by one), so an
  event at 9:30 is six presses, not thirty. An imported time off the five
  minutes steps from the five below it.
- **Event Time's all-day digits** are Set Date's three fields, the day,
  the month and the year, where the design drew the day and "Dec 2026".
- **An hour row is shown** unless an event starts on it or an event off
  the hour runs across it; the design drew the busy Thursday's 15:00 after
  a 14:30 event, which this rule hides when the event runs past 15:00.
- **The note's buttons** are Done and Delete…, as Tasks' note has; the
  design drew Done only.
- **The views' picture buttons and the arrows** are the owner's change
  of 2026-12-05 ("something more like palm's pictographic selector so we
  have room to add additional views"; "upper right of each view should be
  a `<` `>` kind of control"); the pictures are this project's own.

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
- **Sync** of Datebook's own events is not built (Tasks are not synced
  yet either). The card file is the form sync would carry: the store's
  lines, Datebook's fields, the body. The Mac's own calendars come the
  other way, read-only, in the same form ([above](#the-macs-own-calendars)).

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
  typed. An undated event touches no day, so no view shows it. A person
  fixes the line on a computer and Imports again. `EventBook::load()` counts them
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
  run the same code.
- Week starts on Monday; a Week starts on preference is not built.
- Repeats and alarms are v2's ([below](#room-for-repeats-and-alarms-v2)).
- An undated event (a start that does not read) is kept but shown on no
  day; it is fixed on a computer and Imported again.
- Preferences > Storage lists Memos', Tasks' and Events' counts.
- Sync of Datebook's own events is not built; the Mac's calendars come
  read-only ([above](#the-macs-own-calendars)), and have not run on the
  device.

## What to try on the device

- Boot with a card: `ui: events loaded=0 damaged=0 undated=0 store=ok`,
  `ui: card catchup app=events records=0 ...`, and the next snapshot's
  folder holds `events.txt`, readable.
- Datebook on the launcher's third cell: today's Day view. Tap an empty
  hour, type a title, Return: `ui: event saved`. Down through a busy day,
  on to the next; Week and Month; a month's day opens it.
- Event Details from the event's time: Time, End up an hour, OK, OK. All
  day, Ends a day on: the Month view's outlined bar runs across both days.
- On a computer, put the concert file above in `/pxos/events/` as
  `concert.txt`; Preferences > Storage, Import…: "Import 1 new event?".
  After it, the file is `<id>.txt` with our header and
  `end: 2027-01-15 22:00`, and Datebook shows it on the 15th of January.
- Refresh: each change is a fast refresh, as elsewhere; turning a page
  of a day or a month leaves the ghosting a fast refresh leaves.
