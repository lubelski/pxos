# Tasks

Tasks is a to-do list in the spirit of Palm OS's To Do List: tasks with a
priority, a due date, a tick when done and an optional note, kept in the
record store beside Memos. The design is page "Tasks" of the Figma file
[X4 Pro organizer](https://www.figma.com/design/52wsaxxVcZibSB6XjRVV3g):
row 1d for the list (Proposed C, grouped by due date, chosen by the owner
on 2026-11-30), and rows 2 to 7, drawn on layout A, for typing, Details,
the note, Preferences, turned and the card file.

| The list | Typing in place | Details | Tasks Preferences |
|---|---|---|---|
| ![](screens/tasks-list.png) | ![](screens/tasks-editing.png) | ![](screens/tasks-details.png) | ![](screens/tasks-prefs.png) |

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Tasks | `src/ui/tasks.h` | A task, its fields and body in the store, the list's order and headings (`buildTaskList`), the date column, `TaskBook`, and Tasks' preferences (`kTasksPrefs`). |
| The screens | `src/ui/app_tasks.cpp` | The list, typing a description in place, the priority and due pick lists, Details, the note, Purge, and where Tasks was left. |
| Shared layout | `src/ui/app_layout.h` | What `app.cpp` and `app_tasks.cpp` share: the text sizes and the dialogs' parts. |
| The note's editor | `src/ui/app.cpp` | The memo editor, used for a task's note (`Screen::TaskNote`). |
| The record store | `src/store/` | The collection `tasks`, its card copy, snapshots, Import and Restore ([storage.md](storage.md)). |
| Tests | `test/host/test_ui_tasks.h` (part of `test_ui.cpp`), `sim/scenarios/ui-tasks.txt` | |

## What it does

- **The list,** under headings by when each task is due: Past due, Today,
  This week, Later, No date. A heading with no tasks is not shown. Within
  a heading, by priority (1 first), then due date, then the order the
  tasks were made. This week is the six days after today, so a weekday
  never names two dates. "Today" is the organizer's clock (the clock
  chip's), worked out each time the list is laid out, so a wake after
  midnight shows Monday's task as Past due.
- **A row:** a check box, the priority, the description, a note mark when
  there is a note, and the date column. The description wraps, as Palm's
  did (owner's decision): a row grows by a line for each line it wraps to,
  and a task taller than a page is cut at the page's foot. The date
  column says what its heading does not: nothing under Today and No date,
  the weekday under This week ("Tue"), the day elsewhere ("28 Nov", "7 Jan
  27" in another year).
- **Pages.** Up and Down turn a page, as the Memos list does. A heading
  stays with its first task; a page that starts inside a heading's tasks
  shows the heading again at its top.
- **Taps on a row:** the box ticks or unticks it; the priority opens 1 to 5
  at the row; the date opens the due pick list; the note mark opens the
  note; the description is typed in place, the keyboard opening with the
  cursor where the tap was. Every row has its date column, a task under
  Today or No date too, where it draws nothing: a tap on that blank spot
  opens the due pick list as any row's date does, so every row works the
  same way (owner, 2026-12-01). Until then such a row's due date was
  reached only through Details, and its description ran into the column.
- **Typing in place.** The description shows whole, on dotted rules, with
  the cursor. Return ends it and starts the next new task, for a run of
  tasks typed one after another. The Keyboard control closes the keys
  and saves. Tapping another row's text moves the typing there; any other
  tap on the list saves first. A description is one line: Return never
  puts a line break in it.
- **New** starts a task in place with the keyboard open: priority 1, no due
  date, under the heading it belongs to (No date with Sort by Due date).
  With the keyboard open, a letter on the list starts a new task with it,
  as Memos' list does. **An empty task is thrown away** on leaving it, new
  or emptied, unless it has a note.
- **Details…,** under the list once there is a task, opens Task Details for
  the task last tapped, or the first on the page: Priority as five push
  buttons, the Due date picker, the Category picker, the Note field
  showing its first line, and OK, Cancel and Delete…. OK keeps the
  changes, Cancel drops them. The Note field keeps the dialog's changes
  and opens the note; Done there comes back to Details. The dialog is 448
  px tall, its rows 68 px apart, so with the keyboard open it still ends
  above the keys.
- **The due pick list** (Palm's): Today, Tomorrow, One week later, No date,
  Choose date…. Choose date… opens Preferences' Set Date dialog, titled
  Due Date, on the task's date or today's; it sets the due date, never the
  clock.
- **The note** is the Memos editor: the title tab says Note and the
  task's description sits where Memos has its picker. Done saves it and
  goes back to the list, or to Details. Delete… asks, then removes the
  note and keeps the task. A note emptied is removed, as an empty memo is.
  An empty note opens to be typed in. A task's description and note
  together hold at most 4,000 bytes, as a memo does.
- **Record menu:** New Task; Delete Task…, once a task has been tapped,
  asks first; Purge… asks "Delete the 3 done tasks and their notes? It
  cannot be undone.", takes a snapshot on the card first, and deletes
  every done task. With no card in use it says why and deletes nothing.
  In a note, Record holds New Task and Delete Note…. No Edit menu, as in
  Memos, until there is a clipboard.
- **Options** holds Preferences… and About.
- **The title's picker** shows the category the list shows, All by
  default ([Categories](#categories)).

## Categories

Tasks has categories as Memos has, with its own list: Personal and Work to
start, up to 15 of the person's own, All and Unfiled built in. The
picker, Edit Categories, its name dialog and its questions are Memos'
([memos.md](memos.md#categories)); the design is page "Categories", rows
1b, 3 and 4.

| Showing Work | Details' Category | Show Categories |
|---|---|---|
| ![](screens/categories-tasks.png) | ![](screens/categories-task-details.png) | ![](screens/categories-tasks-shown.png) |

- **The picker** on the list: All, the categories, Unfiled, Edit
  Categories…. A category shows only its tasks, under the same headings by
  due date; a heading with none of them is left out, and a category with
  no tasks says "No tasks in Work" in the middle of the list. With no tasks
  in any, it says "No tasks"; and where Preferences leaves out those there
  are, "No tasks due" (Show: Due only) or "No tasks to do" (Completed:
  Hidden).
- **New** (or a letter on the list with the keyboard open) makes the task
  in the category showing; under All, in Unfiled. A description being
  typed is saved when the picker is tapped, as any tap elsewhere saves it.
- **Details' Category row,** between Due date and Note: the categories,
  Unfiled and Edit Categories… (no All). It changes Details' copy; OK
  applies it. Edit Categories… from there comes back to Details.
- **Show Categories** (Preferences, Categories: Hidden or Shown): a
  column of each task's category, 100 px, left of the date column, cut
  with an ellipsis to fit, gray in Gray4 and black in Mono. It shows under
  one category too, rather than hide by a rule that needs explaining
  (decided). Turned, the column costs the description little.
- **Deleting a category** moves its tasks to Unfiled; merging one moves
  them into the other. A list showing it follows them.
- **Where Tasks was left** includes the category showing.

## Preferences

Options > Preferences… opens Tasks Preferences, built as Memos' is
([memos.md](memos.md#preferences)): a picker row per preference, OK and
Cancel. Kept in NVS as `ap-tasks` (18 bytes; 17 before Categories) and in
each snapshot's settings.txt as `tasks-<key>: <choice>`.

| Preference | Choices (default first) | What it does |
|---|---|---|
| Font | System, Classic, Thin, Compact, Block | Everything in Tasks: the list's and the note's text, its priorities in the font's bold, and its buttons, menus, popups and dialogs (Task Details among them); System follows the default font, as Memos' does ([fonts.md](fonts.md#each-apps-font)). Tasks lays out for the font's line, and its title row and headings draw in the font's bold ([layout.md](layout.md)); until 2026-12-04 they stayed in the default font, at Classic's sizes, and System was named Default. Until 2026-12-01: Small, Medium, Large, then Palm's four styles; a stored choice of either loads as System. |
| Sort by | Due date, Priority | Due date: the headings above. Priority: one list by priority, then due date (none last), with no headings, as Palm's default. |
| Completed | In place, At the bottom, Hidden | In place: a ticked task stays where it is. At the bottom: under a Done heading, last. Hidden: not shown. |
| Show | All tasks, Due only | Due only: due today or before. A new task stays shown while it is typed. |
| Due dates | Shown, Hidden | The date column. |
| Priorities | Shown, Hidden | The priority column. |
| Date done | Not recorded, Recorded | Recorded: the day a task is ticked is kept (`done-on:`) and shown in place of its due date, as Palm's Record Completion Date. |
| Categories | Hidden, Shown | Shown: each task's category in a column ([Categories](#categories)), as Palm's Show Categories. |

Sorted by priority, a past date has a "!" after it and no date is "–", as
on Palm. Done tasks At the bottom go under a Done heading there too, so
the one heading says what they are.

Its eight rows do not fit 72 px apart, so the dialog is compact: rows 46
px apart upright, and 40 turned (480 px tall). With the keyboard open
upright, they do not fit above the keys, so the dialog sits over them.

## On the card: a task as a plain-text file

Every task is a file, `/pxos/tasks/<id>.txt`, as every record
is ([storage.md](storage.md#on-the-card-one-text-file-per-record)): the
store's lines, then Tasks' own, a blank line, the description, and, when
there is a note, a blank line and the note.

```
id: 5b2e7a90
v: 1
rev: 3
hash: 41c0d2e9a7f3b815
created: 2026-11-30T09:12:44
modified: 2026-11-30T18:03:10
priority: 3
due: 2026-12-05
done: no
category: Personal

Write thank-you cards

Two for the neighbours, one for the school fair helpers.
```

- `priority:` 1 to 5. `due:` year-month-day, left out for none. `done:`
  yes or no. `done-on:` only when the task is done and Date done was
  Recorded when it was ticked.
- `category:` the category's name, after Tasks' own lines; left out for
  Unfiled. In flash the task holds the category's number instead
  (`category-number: 2`), so a rename changes no task
  ([storage.md](storage.md#categories)).
- Lines Tasks does not know are kept as they are, after its own: adding
  one needs no migration.
- **Import** reads the folder as it reads Memos'. A file of ours with a
  bad value reads it as the default (priority 1, no date, not done). A
  `.txt` with no header becomes a new task: its first line the
  description, the rest the note, priority 1, no date, not done; the file
  then gets the task's header and name, as a memo's does.
- **Snapshots** hold every task in `tasks.txt` beside `memos.txt`, and
  **Restore** puts them back. A snapshot from before Tasks has no
  `tasks.txt` and leaves the tasks as they are.

## Where Tasks was left

Tasks keeps where it was left as Memos does
([launcher.md](launcher.md#where-each-app-was-left)), in `as-tasks` (34
bytes; 30 before Categories): the task whose description or note was
open, the cursor's place or the note's first line shown, whether it was
being typed in, the list's page, whether it was the note, and the
category the list showed. Reopened with the keyboard open, typing
resumes at the cursor; with it closed, the list opens on that task's page,
or the note on its page. A task deleted since opens the list.

## Refresh

Every change on the list is one fast refresh of the whole screen: a
keypress in a description, a tick, a page. Only the memo editor (a note)
draws a keypress as its line alone (`Refresh::CursorLine`,
[memos.md](memos.md#refresh-and-taps)). A tick redrawing only its row was
not built: the line refresh is itself a fast refresh of the whole screen
on this panel by default, so it would save draw time only, and the row a
tick changes can move (At the bottom, Hidden).

## Log lines

| Line | When |
|---|---|
| `ui: tasks loaded=12 damaged=0 store=ok` | Boot. |
| `ui: task new page=1/1` | New, Return, or a letter on the list. |
| `ui: task edit id=0000000a cursor=5` | A description tapped. |
| `ui: task saved id=0000000a bytes=19 ok=1 why=keyboard` | Each save: `why` is `return`, `keyboard`, `tap`, `leave`, `sleep`, `tick`, `priority`, `due`, `details`, `picker`. |
| `ui: task discarded id=new reason=empty why=return` | An empty task thrown away. |
| `ui: task tick id=0000000a done=1`, `ui: task priority ...`, `ui: task due ... due=2026-12-01` | The row's taps. |
| `ui: dialog open name=task_details id=...`, `ui: dialog ok name=task_details id=... changed=1` | Details. |
| `ui: dialog open name=due_date`, `ui: due_date 2026-12-02` | Choose date…. |
| `ui: note open id=... bytes=... from=list`, `ui: note saved ...`, `ui: note deleted ...` | The note. |
| `ui: task deleted id=... stored=1 count=...` | Delete Task. |
| `ui: snapshot reason=purge ...`, `ui: tasks purged count=3 stored=1`, `ui: purge failed=not_ready` | Purge. |
| `ui: app state load app=tasks task=... offset=... typing=... note=... list_page=... result=list` | Opening Tasks. |
| `ui: category show app=tasks category=2` | The picker's choice. |
| `ui: dialog open name=edit_categories app=tasks count=2`, `ui: category new ...`, `ui: category renamed ...`, `ui: category moved app=tasks from=2 to=0 records=3 stored=1`, `ui: category deleted ...` | Edit Categories ([memos.md](memos.md#categories)). |

## Where it departs from the design

- **Descriptions wrap** where C's drawing cuts them, by the owner's
  decision.
- **This week** is the six days after today, not the calendar week: on a
  Sunday the calendar week would hold nothing, and a weekday stays
  unambiguous.
- **A page that starts inside a heading** repeats the heading. The design
  draws no such page.
- **Done under Priority:** At the bottom puts done tasks under a Done
  heading in the list sorted by priority as well, the one heading that
  list has.
- **Rows with no date drawn** (Today, No date) keep the date column's tap
  target, blank: design A drew "–" there to tap. The column is as wide on
  every row, so their descriptions wrap a little sooner than before.
- **Delete Task…** appears in the Record menu once a task has been tapped,
  rather than asking which task.
- **The dialog over the keyboard:** Tasks Preferences' eight rows do not
  fit above the keys, so it covers them; it is compact upright and turned.
- **Details' rows** are 68 px apart, where the design's are 72, so the
  dialog with its Category row still ends above the keys.

## Limits

- None of this has run on the device. The host tests and the simulator run
  the same code.
- Text is ASCII, as in Memos. No selection, cut, copy, paste or undo.
- A description typed in place is saved when the typing ends (Return, the
  Keyboard control, a tap elsewhere, leaving, sleep), not on each key. A
  power cut while typing loses what was typed since.
- Typing a description is drawn as a fast refresh of the whole screen; a
  very long description taller than a page is cut at the page's foot while
  it is typed, and the cursor can be below it.
- The list is laid out whole each time something changes; at hundreds of
  tasks that is every task's text wrapped once. Not measured on the device.
- Purge needs a card in use, for its snapshot.

## What to try on the device

- Categories: the picker, Work, New (the task under Work, `ui: task saved
  ...`), Details' Category row, and Preferences > Categories: Shown, upright
  and turned: whether the gray column reads, and whether it crowds the
  descriptions. With a card: the task's file has `category: Work`.
- Launcher > Tasks: the empty list, New, type a few tasks with Return
  between them (`ui: task new`, `ui: task saved ... why=return`), then the
  Keyboard control. Each keypress's refresh in the `ui: shown` lines.
- Tick and untick (`ui: task tick`); the priority's 1 to 5 and the date's
  pick list; Choose date… (titled Due Date, the clock untouched:
  `ui: due_date`, no `ui: clock chip_write`).
- Details…: priority, Tomorrow, OK; the Note field, type, Done back to
  Details.
- A long description: whether wrapping reads well at Standard, and whether
  a row's height changing as it is typed is acceptable.
- Tasks Preferences: Sort by Priority, Completed At the bottom, Show Due
  only. After a restart: `ui: app prefs load app=tasks key=ap-tasks
  bytes=17 result=loaded`.
- With a card: `/pxos/tasks/<id>.txt` per task, readable; the
  next snapshot's `tasks.txt`. On a computer, add `errands.txt` with two
  lines and no header; Import brings it in as a task with a note.
- Record > Purge… with done tasks: `ui: snapshot reason=purge`, then
  `ui: tasks purged count=...`.
- Leave a task half typed, Home, open Tasks with the keyboard open: typing
  resumes (`ui: app state load app=tasks ... result=task`).
- Turned, with the strip: the list beside the keys, Details centered,
  Preferences compact.
- Leave the device on the list across midnight, wake it: today's tasks are
  under Past due.
