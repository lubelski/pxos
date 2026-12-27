# WxOS: a second shell on the same device

WxOS is a second interface for the X4 Pro, built beside PxOS in this
repository. PxOS keeps its Palm-style shell. WxOS takes its patterns from
webOS and from what an e-paper screen is good at. The two are parallel
tracks: each has its own shell and its own build, and they share everything
below the interface.

This page records what the design rounds of 2026-12-16 decided, what is
still open, what the first build covers, and how to put it on the device
and go back to PxOS. Nothing here has run on the device yet. Where a number is given without a source it is a starting point,
not a measurement.

## What is shared and what is not

Shared with PxOS, unchanged: the record store, storage and the microSD
card, power, the clock, sync, the drawing layer (`ui/gfx`), the simulator
and the host tests.

WxOS's own: its shell, its type sizes, its menus, and each app's screens.
An app's data and logic are shared where they are already separate from its
screens (`calc`, `datebook`, `memos`, the store).

Kept from PxOS as goals: drawing in 1 bit almost everywhere (gray may come
for images), paging rather than smooth scrolling, the thin scroll bar, and
apps that live on the microSD card.

Dropped: the title tab and menu bar, the device bar at the bottom, 5-way
navigation and item selection, and the font families a person chooses
between.

## The three places

- **Home** is the open apps as cards, four to a page in two rows of two.
  A tap opens a card. Each card has a close box centred on its upper right
  corner, half of it outside the card, and a tap on that closes the app
  (the owner, 2026-12-16: "let's try putting the X centered at the upper
  right corner of the app. so it sticks out past the app's boundary").
  Nothing on Home needs a flick but turning to a further page, which is a
  flick up or down with the thin scroll bar, as in a list. The newest opened
  app is first, at the top left. A card keeps its place when another
  closes, until Home is left. Cards have no shadow. Under them, the
  favourites and a mark for the launcher run along the bottom. Proposed,
  not decided: the close box is a black circle with a white X, 28 px, with a
  48 px tap area, and the order and the page turn as written here.

  This replaces a row of cards, one in front, turned by a flick sideways
  and closed by a flick up. Each turn cost a refresh, and the flicks were
  the least sure thing on the device.

  What is built ([Home's cards](#homes-cards) has the numbers): the
  proposal as written. The close box is drawn by `closeBox()` in
  `src/wx/parts.cpp` alone, so trying the white square or the white circle
  with a 2 px border changes one function. A sideways flick does nothing on
  Home, and a flick up on a card no longer closes it.
- **The launcher** is a sheet over Home with every app in it, A to Z, and a
  search field. It has no categories and no pages. It turns by a flick up
  when the apps do not fit. It rises behind the favourites bar, which stays
  in view and works while the launcher is open: a favourite opens its app.
  The launcher's mark shows pressed, white on a black square, while the
  launcher is open, and a tap on it closes the launcher (the owner,
  2026-12-16: "the apps drawer launcher needs to come up behind, and still
  showing, the favorites bar."). It also closes by its X button, by a tap on
  the area above the sheet, and by the pad below the screen.
- **An app** fills the screen under the top bar.

The pad below the screen is the home button. A press goes Home from an
app, opens the launcher from Home, and closes the launcher. A long press of
it does nothing yet. Proposed, not decided, and what the first build does:
a long press anywhere on the screen raises the favourites over the app.

## The top bar

Two lines. The status line is black, 30 px, with the time in the centre in
Small and the battery at the right, both white, and no rule under it. The
app's line under it stays black on white: a large title at the left and an
ellipsis of three circles at the right, with a 2 px rule below. Built so.

The app's line is 52 px, from y 30 to its rule at y 82, so the 6 px the
status line gained come out of the app's line, not the list: a list still
starts at y 84 with eleven rows a page. The title and the ellipsis sit in
the line's middle (the ellipsis at y 56).

The title is only a title. The app's menu is behind the ellipsis. A
category or other filter is an item in that menu. When a category is
chosen its name shows beside the title as plain text, in Small on the
title's baseline.

The device's menu is the quick settings: a tap anywhere on the status line
opens it as a popover with its caret on that line. For the first version it
shows the battery's percent and the date at its top, then the front light,
Wi-Fi, dark mode and turning the screen, then Settings under a section
rule. Sleep is the power button's, so it has no row.

What is built so far: the date and the battery's percent at the top (a tap
on them does nothing), then, under a section rule, Light
([below](#light)), Dark mode ([below](#dark-mode)), Screen edges
([below](#screen-edges)) and Sleep picture ([Sleep](#sleep)). The Wi-Fi,
turning and Settings rows are not built. The popover is
376 px wide, centred under the time, with its caret's tip on the black
status line's foot, so the white caret rises out of the black line and
covers neither the time nor the battery. Its width is what lets Sleep
picture's longest value, Sudden Shower, clear the label by 12 px
(`test_sleep_picture_menu` checks every name); 276 px, the app menu's
width, left Screen edges' value no room, and 320 px, the first build's,
left Sleep picture's none. A tap on the status line opens it on Home, in
the launcher and in an app, the border above it included.

## A memo open

A tap on a row of Memos' list opens the memo, to read; a tap on its text
brings the keyboard up to type in it ([Typing in a memo](#typing-in-a-memo)).
Built so, from the design's round 5 (rows P and S).

- **Its bar** is two lines and taller than the list's: the app's name,
  "Memos", in Small above, and the memo's first line in Title below, cut
  with an ellipsis 16 px before the ellipsis menu's first dot when it is
  long. A back mark, a chevron pointing left, sits at the left, and the
  ellipsis at the right, both centred on the bar's height (the owner,
  2026-12-20: "`Memos` in small type above. `Grocery List` is in title
  type. the bar is taller. the cheveron is vertically centered on the
  bar"). The bar is 72 px, from the status line at y 30 to its 2 px rule at
  y 102, its middle at y 66; the two lines start at x 38, clear of the back
  mark, Small's line from y 38 and Title's from y 62. The list's bar stays
  one line, 52 px. Those numbers are the session's drawing, not the
  owner's.
- **Under it,** the memo's whole text, the first line included, in Main,
  wrapped at spaces to the list's width (x 16 to 456), on lines 40 px apart
  from y 112: 17 lines a page with no border. That the first line shows
  again is the session's proposal (row S's S2), not yet chosen by the
  owner: nothing moves when typing comes, since the title is typed where
  the rest is.
- **Paging** is a list's: a flick up or down on the text turns a page, with
  the thin scroll bar from the bar's rule to 8 px above the area's foot,
  shown only when there is more than one page. The card keeps the line
  shown first (`memoTop`), so a page is 17 lines on from it; typing can
  leave the view on any line, and reading on from there pages by 17 again.
- **Back:** a tap on the back mark, or anywhere on the bar's left half,
  goes back to the list, on the page it was on. The bar's right half but
  the ellipsis does nothing.
- **The memo is the card's place.** Leaving to Home and coming back by the
  card opens the memo again, where it was, to read; going back to the list
  and opening a memo starts it at its top. Home's Memos card keeps showing
  the list (`wx::Card` keeps the memo's id and its first line shown beside
  the list's page).
- **The ellipsis menu** on an open memo holds Preferences… and About Memos,
  which are not built and close the menu, as on the list, then, under a
  section rule, Delete memo… ([Typing in a memo](#typing-in-a-memo)).
  Category and New memo are not on it yet.
- Tasks' rows still open nothing.

The log: `wx: memo open id=N place=P pages=K` (P the row's place in the
list showing, from 1), `wx: memo page id=N from=1 to=2 of=2`, `wx: memo
closed id=N why=back`, and `wx: menu open app=memos memo=N`. A memo gone
from the store since it opened goes back to the list, `why=gone`.

How it was checked: `test_wx`'s `test_memo_open` taps through the list,
the bar, the menu, the pages, Home and back, checks the rule at y 102 and
the title clear of the dots, and checks each new screen dark against its
light self; `test_simulator_memo` draws what `sim/scenarios/wx-memo.txt`
shows, which `sim_test.sh` runs on a blank flash folder, checks byte for
byte, and checks the folder stays blank.

## Typing in a memo

The open memo is typed in where it is read, with the keyboard
([The keyboard](#the-keyboard)) docked at the foot, and saved as it is
typed: there is no Done and no Save. Built 2026-12-20, from the design's
round 5 (row S: the first line typed where the rest is) and the owner's
words that the memo "should be live updated (within some kind of buffer,
debounce, etc kind of thing as needed)".

- **A tap on the text** brings the keyboard up, letters, shift off, with
  the cursor where the tap landed: between the two characters nearest the
  tap on the line under it, or at the end for a tap below the last line.
  The text does not move: the view keeps the line it showed first, and
  only when the cursor's line falls under the keyboard does it move, by as
  few lines as bring that line to the last row above it. With no border,
  10 lines show above the keyboard, from y 112 to 512. The caret is a 2 px
  bar 30 px tall, in the middle of its 40 px line, as the search field's
  is. The thin scroll bar runs from the bar's rule to 8 px above the
  keyboard's rule, its thumb the share of the lines that show.
- **Keys edit as PxOS's do** ([memos.md](memos.md)): a letter goes in at
  the cursor, shift gives one capital, delete takes the character before
  the cursor, return starts a new line. The view follows the cursor, as
  PxOS's editor's does. A memo holds at most 4,000 bytes, PxOS's limit; a
  key past it types nothing (`wx: kb full`).
- **A tap on the text while typing** moves the cursor. A flick up or down
  moves the view by the 10 lines it shows, as far as the last line; the
  cursor stays where it was, and the next key brings it back into view.
- **The bar's title follows the first line** as it is typed. A memo with
  nothing in it at all shows "New memo".
- **The key at the lower left** puts the keyboard away. The view keeps its
  first line, so the text stays where it was, and 17 lines show again.
- **New,** the list's foot button or "New memo" at the top of the list's
  menu, opens an empty memo with the keyboard up, in the category the list
  shows (Unfiled under All), as PxOS's New does.
- **Delete memo…** on the open memo's menu asks first, with the dialog box
  ([Dialogs](#dialogs)): "Delete this memo? It cannot be undone.", PxOS's
  words, with Cancel, and Delete as the black button. Delete removes the
  memo and goes back to the list; Cancel leaves it open as it was.

### When a memo is saved

What is typed is kept in memory, and the memo is saved to the store, as
one record, when any of these comes first:

- **Typing pauses for 2 s.** The loop checks only with the panel free,
  nothing left to draw and no finger down, so a save never delays a
  refresh or comes between a tap and the screen it changes.
- **30 s after the first change since the last save,** with no pause of 2
  s in them. Typing without a break would otherwise never be saved; this
  bounds what a power cut can take to the last 30 s.
- **The memo is left:** back to the list, Home, the launcher (the pad, its
  mark), another app, or its card closed on Home.
- **Before a sleep,** by the power button, two minutes untouched, or a low
  battery: the shell saves first, then draws the sleep screen. The keyboard
  stays up, to be there after the wake.

Only a change writes: a memo saved and not typed in since writes nothing,
whatever comes. A new memo is stored once it holds something; one closed
with nothing in it is not stored. A memo emptied and closed is deleted, as
PxOS's Done throws an empty memo away; emptied and not closed, it is not
written (an empty memo is not saved) until it holds something again or is
closed. WxOS starts no restart of its own, so there is no restart to save
before.

Why these numbers (the session's choice, from what a save costs):

- A save is one record appended to the memos' file, synced and closed, as
  PxOS's ([storage.md](storage.md), "How a save is written"): 33 ms at the
  median on the device, from the store's bench at `d372e53` (storage.md,
  "Compaction"). A rewrite of the whole file is 274 ms at 100
  records and 1,386 ms at 500, and comes in a save only for the file's
  first write, a torn tail, or the ceiling far above "due"
  ([The data partition](#the-data-partition)); compaction runs only after
  the sleep screen or a minute untouched.
- A fast refresh takes 596 ms ([hardware-journal.md](hardware-journal.md)).
  A save with the panel free is a twentieth of one, and comes when no
  finger is down; one save per keystroke would add that to every key, and
  touch is not read while a save runs.
- Each save appends a whole revision, the memo's text and about 70 bytes
  more (the simulator's `ui: store save` lines: 176 bytes for a 100-byte
  memo, 68 for a 2-byte one): a 1,000-byte memo saved at every keystroke would write a
  megabyte in a thousand keys, and fill the file with dead revisions for
  compaction to clear. At a 2 s pause, a burst of typing is one save.
- 2 s is past the gap between two keys of steady typing, so a save falls
  between bursts, and short enough that putting the device down saves
  before a person reaches for the power button. 30 s is the most a power
  cut, the one way out that is not saved, can lose. Both are leans to try
  on the device, not measured.

A save that does not reach flash (the store full or not there) keeps the
text in memory; it is tried again at the next pause after a change, and
when the memo is left. Going back to the list after one, PxOS's alert says
so: "Not saved. The memo store is full or not available."

The log, which never holds what was typed (`wx: kb key=*`, as PxOS's
`ui: kb key=*`, and a contact that came down or lifted on the keyboard as
`wx: contact kb=1 held_ms=N move=... reason=...`, with no places):
`wx: keyboard up why=memo cursor=C`, `wx: cursor at=C`, `wx: kb key=*` (or `space`, `return`, `del`), `wx: kb layout=...`, `wx:
memo scroll id=N from=1 to=11 of=K`, `wx: keyboard down why=hide` (or
`back`, `home`, `launcher`, `app`, `deleted`), `wx: memo new category=N
from=foot` (or `menu`), and for each save `wx: memo save id=N why=W
bytes=B ms=T ok=1`, W one of `pause`, `ceiling`, `back`, `home`,
`launcher`, `app`, `card_closed` and `sleep`, T the save's time in ms and
`new=1` on a memo's first save; the store's own `ui: store save ...` line
comes just before it. `wx: memo discarded id=N reason=empty why=back
stored=1` for an empty memo closed, `wx: memo deleted id=N stored=1` for
Delete memo….

How it was checked: `test_wx`'s `test_memo_typing` checks that the keyboard
coming up changes nothing above it but the caret, the keys, the cursor by
a tap, the view following the cursor in a long memo, a flick while typing,
and the key that puts the keyboard away; `test_memo_live_save` checks no
save at 1,999 ms and a save at 2,000, nothing written when nothing
changed, the ceiling, and a save at Home, at a sleep and at back;
`test_memo_power_cut` checks that the store read back after typing not
yet saved holds the memo as of its last save, that a save cut off halfway
through its append leaves the one before it (torn, and left out at the
load), that the save is tried again when the memo is left, and the alert
when the store takes nothing; `test_memo_new_and_delete` checks New, an
empty new memo not stored, a new memo stored, Delete memo… with Cancel and
with Delete, and an emptied memo thrown away. Each new screen is checked
dark against its light self. On the simulator, `wx-memo-type-1` types
into the first memo and a new one on a flash PxOS wrote, and is cut off
with a letter typed and not saved; `wx-memo-type-2` boots PxOS on the
same folder, which loads every memo with none torn and lists them over
serial, and `sim_test.sh` checks the text of each. What only the device can
show: how long a save takes there (the log's `ms=`), whether it is ever
felt as a stall between keys, and how 2 s and 30 s feel.

## Refreshing in the background

WxOS reads touch and the pad below the screen while the panel refreshes,
as PxOS does ([memos.md](memos.md), "Taps during a refresh"), so no tap
made during a refresh is lost and every key typed during one shows in the
next. Built 2026-12-20, after the owner typed in a memo on the device
running WxOS and found that "keyboard input seems to be
blocking/synchronous". Until then each refresh blocked for its 596 ms and
touch was read only between refreshes, so a tap that started and ended
inside one was never seen.

- **Every refresh but the sleep screen's runs in the background,** started
  with FreeInk's `displayBufferAsync()`, full ones included (a border or
  dark mode chosen, the wake). The sleep screen still blocks, with the
  panel's analog circuits turned off after it, and boot still waits out the
  splash's refresh before Home's starts.
- **Each contact goes to the shell as it is read,** its press and its lift,
  a refresh running or not. The shell draws nothing when it takes one, so
  nothing waits in a queue (PxOS queues its taps, since its App draws as it
  takes one); what changed is drawn into the panel's framebuffer at once.
- **Drawing ahead.** While the panel is busy, what changed is drawn into the
  framebuffer then, and the next refresh starts as soon as the panel is
  free, showing every change since the last one started. FreeInk allows
  it: the call copies the framebuffer into its own 48 KB shadow before it
  returns, and the end of the refresh syncs the panel from the shadow, not
  from the framebuffer (`wx_main.cpp`'s "Refreshing in the background",
  and the same reasoning in PxOS's `src/main.cpp`). A driver that keeps no
  shadow refreshes blocking instead, and the panel is then never busy when
  the glue draws.
- **The end of each refresh is finished at once** (FreeInk's sync of the
  panel's previous frame, `finish_ms`), when the panel is seen free, not at
  the start of the next refresh as PxOS does, so it does not stand between
  the next key and its refresh. That this is safe follows from the shadow:
  the sync reads the shadow, never the framebuffer being drawn.
- **Saves.** The pause and ceiling saves of a memo being typed run only
  with the panel free, nothing left to draw and no finger down
  ([When a memo is saved](#when-a-memo-is-saved)). A save the shell makes
  because the memo is left (back, Home, the launcher, another app, a card
  closed) runs when the contact that leaves is taken, which may be while
  the panel refreshes, as PxOS's Done does. Sleep waits until the panel is
  free and nothing is left to draw, and the shell saves before the sleep
  screen is drawn, as before.
- **Blocking, for comparison.** `-DX4_UI_ASYNC_REFRESH=0` builds the old
  way, every refresh blocking; the simulator's `x4sim-wx-blocking` runner
  is built so.

The log, per refresh: when it starts, `wx: refresh start n=6 mode=fast
inputs=4 draw_ms=0 ahead_ms=0 sync_ms=0 call_ms=0 input_ms=450`, and when
the panel is seen free, `wx: refresh n=6 mode=fast ms=600 finish_ms=0`;
`wx: drawn ahead inputs=1 full=0` for each draw while the panel was busy.

| Field | What it is |
|---|---|
| `inputs` | taps, flicks and pad presses that changed the screen since the last refresh started: the keys this refresh shows |
| `draw_ms` | drawing and presenting into the framebuffer while the panel was free: the part of a key's wait the firmware controls |
| `ahead_ms` | the same, done while the panel was still busy with the last refresh |
| `sync_ms` | waiting for the last refresh to end before this one could start (0 when the loop found it free) |
| `call_ms` | the refresh call, which returns when the waveform starts (blocking: the whole refresh) |
| `input_ms` | how long the first of those inputs had waited when this refresh started |
| `ms` | from the call until the panel was seen free: the refresh, plus up to one 5 ms poll, plus any drawing the loop was doing when it ended |
| `finish_ms` | FreeInk's finish of the refresh, once seen free |

The old `wx: refresh n=N mode=M ms=T` line still comes when the panel is
free, so a scenario that waits on it then taps finds the panel free, as
before; its `ms` was the blocking call's time and is now from the call
until the panel was seen free.

What a key costs to draw. Each key redraws the whole screen and presents
the whole of it to the framebuffer, where PxOS draws and presents only the
cursor's line. On this host (`./scripts/draw_bench.sh`, a Mac, `-Os`), the
memo with the keyboard draws in about 21 us and presenting the whole
screen takes about 100 us, so a key's tap, draw and presentation is about
125 us, four fifths of it the presentation (384,000 tone bytes read in
PSRAM on the device). PxOS's dev journal fitted its device times to its
host times at about 0.36 ms on the device per host microsecond (2026-11-29,
"Faster typing"); if that carries over, a WxOS key takes about 45 ms to
draw on the device. That is a belief: the simulator's drawing costs no
time, so its `draw_ms` is 0, and only the device's `draw_ms` and
`ahead_ms` will say. At that size the cut PxOS made, drawing and
presenting only the cursor's line, is not built here; it would save most
of those 45 ms on a key typed after a pause, and nothing on keys drawn
ahead. It is the next step if the device's `draw_ms` is large, and it
needs the shell to draw a band clipped (the dark mode's turning over, the
bar's title following the first line, and shift's labels each widen it).

How it was checked: `sim/scenarios/wx-fast-typing-1.txt` types "hello
world" in a new memo at a tap every 150 ms, each held 60 ms, while a fast
refresh takes 596 ms, as PxOS's `ui-fast-typing` does. Under `x4sim-wx`
all 11 keys land, 8 of them drawn while the panel was busy, shown by the
first key's refresh and three more (4, 4 and 2 keys), and the memo is
saved once at the pause, 11 bytes; `wx-fast-typing-2` boots PxOS on the
same flash folder, which reads "hello world" back. Under
`x4sim-wx-blocking` the same taps keep 3 keys, and "h d" is saved. Every
other WxOS case passes as before, with the same full and fast refreshes;
`wx-splash` counts Home's as a second refresh in the background.

What only the device can show:

- That the async refresh runs on the device under WxOS as it does under
  PxOS (the same driver call, which WxOS's splash also makes), and that
  touch read during it misses nothing: a tap during a refresh is
  `wx: contact ...` and `wx: drawn ahead ...` before the refresh ends.
- Where a key's time goes: `draw_ms` and `ahead_ms` (the drawing, believed
  about 45 ms), `ms` (the panel, about 600), `finish_ms`, and `input_ms`
  for how long a key waited for its refresh.
- How typing feels with keys shown a refresh's worth at a time, which no
  code removes: a key typed while the panel is busy shows when the
  refresh after that one ends, up to about 1.2 s after it was typed.
- Whether a tap shorter than a draw is ever lost: touch is read between
  draws, not during one, so a tap that starts and ends inside a draw (or a
  save) is not seen. At about 45 ms a draw, a 60 ms tap is believed
  always seen. FreeInk has a background task that reads touch on its own
  (`InputManager::beginAsync()`), which neither shell uses.
- Whether fingers overlap when typing fast. FreeInk's single-touch API
  reports a press only when the panel goes from no contact to one, and a
  lift only when it is back to none, so a finger that lands before the last
  one lifts is no new tap: both shells lose that key, refresh or not. The
  simulator models contacts the same way (taps 150 ms apart held 200 ms
  each make one long contact). A `wx: contact ... held_ms=` far longer
  than a tap, with keys missing, would show it; reading each contact from
  the controller's snapshot would fix it, and is not built
  ([dev-journal.md](dev-journal.md), 2026-12-20).

## Menus

One widget serves both menus.

- The first menu is a popover: a white box with a solid black shadow, 4 px
  right and below, and a small caret that points at what opened it.
- Between options: a stippled 1 px line that stops short of the box's
  sides. Between sections: a solid rule from edge to edge.
- An item that leads on shows its current value, then a chevron.
- A toggle shows its value alone, Off or On, with no chevron, and a tap
  changes it in place: the menu stays open and every row keeps its place.
  Dark mode and the Light layer's first row are toggles. This is the one
  exception to the rule below, that a layer's content does not change in
  place.
- A deeper menu is a new layer over the first. It starts on the row that
  opened it, steps sideways, and has a compact centred title, no caret and
  no back row. The row that opened it stays in view, marked with a stipple
  fill. The layer below stays where it was. A tap on it closes the layer
  above.
- A layer's content does not change in place. Depth is always another
  layer.

The box's border and section rule are 2 px. The current choice in a layer
is marked by the stipple fill, for now.

## Dialogs

A dialog box asks or tells one thing and waits for an answer
(`wx::DialogBox`, `src/wx/dialog.h`), chosen by the owner in the design's
round 5 on 2026-12-20 (row R). The low battery's alert is its first use.

- **It is the menu's box,** drawn by the same code (`menuBox()` in
  `src/wx/menu.h`): white, a 2 px border, a solid shadow 4 px right and
  below. Its title is a deeper layer's, compact, bold and centred in a band
  38 px tall with a 2 px rule under it (`boxTitle()`), so a dialog reads as
  one more layer, not a new kind of thing.
- **In the middle of the area,** 404 px wide with no border (38 px in from
  each side), its height what its message needs. Inside a border it stays
  404 px wide while it fits with 24 px beside it, and is centred in what
  the border leaves.
- **The message** in Main, wrapped to the box less 16 px each side, on
  36 px lines.
- **The buttons** along the foot at the right, 44 px tall, at least 112 px
  wide, 12 px apart, 16 px in from the box's right and bottom. The last is
  the one that acts, black with its label white; any other is outlined, as
  WxOS's other buttons are ("Cancel", then "Delete").
- **Nothing behind it is dimmed.** 1 bit has no gray to dim with, and the
  box's border and shadow already lift it off the screen.
- **It waits for its answer.** While it is open, only a tap on one of its
  buttons does anything: a tap anywhere else, a flick, the status line and
  the pad below the screen do nothing (`wx: input ignored why=dialog`). It
  stays open through a sleep, and is there after the wake.
- **One at a time.** A second one opened replaces the first; nothing opens
  two yet.
- **Dark,** it is drawn as a menu is: turned over with the screen, its
  shadow paper.

The log: `wx: dialog open key=low_battery title="Battery low"`, `wx: dialog
closed key=low_battery button="OK"`.

### The low battery

PxOS's rules ([power.md](power.md), "Low battery"), through the same code,
`power::BatteryWatch`:

- **At 10% or less,** once per discharge, the alert: "Battery low", "10%
  left. Plug in soon.", and OK. With a menu or another dialog open, or
  asleep, it waits, and opens once the menu has closed or the device has
  woken (`wx: alert waits key=low_battery percent=10`). A charge starts a
  new discharge.
- **At 3% or less,** two readings in a row 5 s apart, not charging, the
  battery's sleep, straight to deep sleep (`wx: sleep cause=battery ...
  stage=deep`). Its sleep screen is the sleep picture with the dialog box
  over it, in the middle of the panel and with no button, since nothing
  answers a tap: "Battery low", "3% left. Plug in the charger, then press
  the power button." Drawn the same in Dark, as every sleep screen is.
- **A wake from deep sleep** with the battery still at 3% or less and not
  charging goes back to deep sleep at once, drawing and mounting nothing,
  so the panel keeps the screen it slept on (`wx: wake refused
  reason=battery`). WxOS keeps no sleep record, so it does this after any
  deep sleep, not only the battery's, and does not remember the 10% alert
  across one: after a deep sleep the alert may come once more.

The glue reads the battery once a minute, and 5 s after a reading at 3%
or less (`nextReadMs()`); each new reading is logged (`wx: battery
percent=10 charging=0 why=timer`), and each event (`wx: battery low
percent=10 ...`, `wx: battery critical percent=3 ...`).

How it was checked: `test_wx`'s `test_dialog` checks the box's place and
size with and without a border, its buttons, its border and shadow, its
dark self, that it takes every contact, that the alert waits for a menu
and a wake, and the battery's sleep screen against the sleep picture
alone. `sim/scenarios/wx-battery-low-1.txt` and `-2.txt` run the battery
down on the simulator on a blank flash: the alert at 10%, once, checked
byte for byte against `test_simulator_battery`'s screen, the deep sleep at
3%, and the wake refused at 2%; the flash stays blank.

## Paging

A flick up or down on content turns a page, decided when the finger lifts,
by `ui/flick.h`. The first build uses its `classifyNav()` with no short
direction: a flick needs 24 px whichever way it goes, and a contact that
moves no more than 16 px is a tap where it came down. PxOS's Scroll slot
takes a flick down at 8 px, because the slot sits on the glass's bottom
edge; content in the middle of the screen has no such edge, and at 8 px a
careless tap would turn the page. The scroll bar
is PxOS's thin one with an arrowhead at each end, shown only when there is
more than one page. The arrowheads are marks, not buttons. A drag in the
screen's right edge still jumps a long way, as in PxOS.

A scroll bar beside a menu's shadow reads poorly. That is accepted for the
first version.

## Type

Five sizes, used by apps directly. They are not a preference, unless an app
offers one of its own.

| Name | Line | Use |
|---|---|---|
| Display | 64 px | digits and a few marks |
| Title | 32 px | the app's title, headings |
| Main | 28 px | lists and text |
| Small | 22 px | secondary lines |
| Mini | 18 px | captions, a card's lines |

The line heights are the design's. Each size still has to be drawn as a
1-bit font. Until then a build may stand in the nearest PxOS font and say
so. The first build's stand-ins (`src/wx/type.h`): Display is Digits
Medium (a 58 px line, figures only), Title Classic Bold (33), Main Classic
Standard and Bold (33), Small Compact (22), and Mini Glance (16, which has
no % or ellipsis). Each is placed in the design's line by its capitals. Books keeps 1-bit fonts by default. A reader with smoothed fonts
is planned for a later revision.

## The keyboard

One keyboard, a part any screen docks (`wx::Keyboard`, `src/wx/keyboard.h`),
chosen by the owner in the design's round 5 on 2026-12-20 (row Q).
The launcher's search is its first use; typing in a memo
([Typing in a memo](#typing-in-a-memo)) the second.

- **Its layouts are PxOS's** ([memos.md](memos.md)): QWERTY, then 123 and
  symbols, shift for one capital (tapped again before it, off; no caps
  lock), delete and return. The characters of each layout's rows, the
  keys' kinds, what a key types and the hit test within a row are shared
  with PxOS's code (`src/ui/keyboard_keys.h`); only where the keys sit is
  WxOS's.
- **Ten keys across at 48 px, rows 64 px tall, four rows,** docked at the
  area's foot under a 2 px rule: the rule at y 542, the rows from y 544,
  258 px in all, with no border. PxOS's keys are 45 x 56 above its device
  bar; WxOS has no device bar, so the keys take the room. Places are in
  tenths of a key across the area's width, so inside a border the keys
  share what is left:
  - row 1: Q to P, ten keys;
  - row 2: A to L, nine keys, inset half a key at each end, a tap in the
    blank half typing A or L, as in PxOS;
  - row 3: shift, a key and a half, Z to M, delete, a key and a half;
  - row 4: the key that puts the keyboard away, a key and a half at the
    lower left, then 123, a key and a half, space, four and a half, a full
    stop, and return, a key and a half.

  123 and symbols keep rows 1, 2 and 4 (with ABC for 123); in row 3 the
  other layout's key (#+= or 123) sits where shift is, and their five
  punctuation keys share the seven keys' room between it and delete.
- **Drawn as one grid,** as PxOS's: 1 px lines along each row's top below
  the first and on each key's right edge, none on the area's edge, and one
  at the left end of the inset second row; no frame per key. The keys that
  type no letter (shift, delete, return, 123 or ABC or #+=, and the key
  that puts the keyboard away) are marked with the light stipple, around
  their marks; space and the full stop are not. Shift on is a black key
  with a white arrow. Letters show as capitals, in Main; the layout keys'
  labels in Small; shift, delete, space and return are PxOS's icons, and
  the key that puts the keyboard away is a small keyboard with a chevron
  pointing down (`hideKeyboardMark()`).
- **Dark,** it is turned over with the rest of the screen, as every part is.

## Search

The launcher's search field sits at the top of its sheet, under the sheet's
rule, beside its X. It finds apps only, for now. Later, and not decided: what is
inside apps, Memos, Tasks, Datebook and Contacts first.

- **A tap on the field** brings the keyboard up, letters, shift off. It
  covers the favourites bar while it is up (the session's proposal, in
  round 5's row Q, not the owner's choice yet), so the keyboard sits in one
  place on every screen. Nothing above it moves: the field, the sheet and
  the apps' grid keep their places, and with no border the grid's third
  row ends at y 542, just above the keyboard's rule, so all twelve apps
  still show. "Search" in the field gives way to the caret, a 2 px bar.
- **Each letter redraws the list** of the apps that match, in place of the
  grid: rows 64 px tall from y 196, each the app's 60 px icon at x 16 and
  its whole name ("Preferences", not "Prefs") in Main at x 92, a rule
  under it. An app matches when its launcher name or its whole name holds
  the query, any case, spaces at either end not counting; the rows go A
  to Z, the launcher's order. Five rows fit above the keyboard; more turn
  by a flick up or down, with the thin scroll bar. No match shows "No
  apps". The field shows the query's end when it is longer than the field;
  a query holds at most 24 characters.
- **A tap on a row opens the app,** as a tap on its icon does. Return opens
  the first match, and with none does nothing.
- **The key at the lower left** puts the keyboard away. The query and its
  matches stay, seven rows now fitting above the favourites, which are
  back; a tap on the field brings the keyboard up again.
- **The search ends** whenever the launcher opens or closes: its X, a tap
  above the sheet, the pad below the screen, the launcher's mark, or an
  app opened.

The log: `wx: keyboard up why=search`, `wx: search query="me" matches=2`,
`wx: kb layout=numbers` (or `letters-shift` and so on, for shift and the
layout keys), `wx: kb key=return matches=N`, `wx: search page from=1 to=2
of=2`, `wx: keyboard down why=hide`, `wx: search end query="me"`, and `wx:
open app=memos from=search`.

How it was checked: `test_wx`'s `test_keyboard` checks every key's place
with no border and inside one, and what each kind of key does;
`test_search` taps through the field, typing, a match, shift, pages, the
key that puts the keyboard away, 123 and symbols, return, the pad and a
border, checks that nothing between the field and the keyboard's rule
moves when the keyboard comes up, and checks each new screen dark against
its light self. `sim/scenarios/wx-search.txt` runs the same on the
simulator and `sim_test.sh` checks its screens byte for byte against
`test_simulator_search`'s.

## Not designed yet

Notices, a turned screen, and Books' own bars.

## Not known until tried

- How a flick read at lift feels with a fast refresh of about half a
  second, and whether the touch panel reports a touch that starts in its
  last 20 px. Only the device can answer these.

## What the first build settled

Both answered in the simulator's and host tests' pixels
(`test/host/test_wx.cpp`, `wx-thumbnails.png` and `wx-home-*.png`).

**Whether a card can be the app's screen made smaller.** Three ways were
drawn, the card 288 x 480, the screen at 0.6 (the card row's size; Home's
cards are now smaller, [below](#homes-cards)):

- Scaled: the screen averaged down and cut at half. Text in Main and Title
  stays readable, since their 3 px strokes keep more than half their ink.
  But a 1 px rule falls across two rows of the card at most places, each
  less than half covered, so about half the list's rules vanish, and which
  ones depends on where the row falls. The status line's Mini time turns
  to a smudge.
- Dithered (Atkinson's error diffusion): every rule survives as a dotted
  line and the text is still readable, a little ragged. It needs nothing
  of the app.
- Drawn again at card size, in Mini: crisp, every line where it should
  be, and smaller text than the scaled ways, since Glance is a 16 px line.
  It needs a card drawing for each app.

The build draws Memos' and Tasks' cards again (Drawn) and any other app's
screen made smaller and dithered. Scaling needs a second 480 x 800 tone
buffer (384,000 bytes) while each card is drawn; drawing again needs none.

### Home's cards

Two rows of two in the area (`Shell::cardRect()`): 24 px in from its
sides and 16 px apart across; the top row 52 px down, so its close boxes
clear the status line by 8 px; the rows 38 px apart, so a lower card's
close box clears the card above by 24 px; the lower row 10 px above the
favourites' rule. With no border that is the drawing's 208 x 300 at x 24
and 248, y 52 and 390; at a 12 px border on every edge, 196 x 288, and the
right column's close boxes still clear the area's edge by 10 px.

- **A card** is a 2 px frame with a title strip, 32 px: the app's name in
  Small bold, a chosen category in Mini beside it, a 2 px rule under it.
  Under the strip, the app again: Memos' and Tasks' list drawn again, the
  card's own page of it, in Mini on 23 px rows, with a small scroll bar
  when the list has more pages; any other app's screen below its top bar
  made smaller by the card's width over the area's (0.43) and dithered,
  cut off at the card's foot.
- **The close box** is drawn after the cards, centred on each card's upper
  right corner. Its tap area is 48 px square and is tested before the
  cards, so where it reaches over the card to the right (by 8 px) or the
  card below's strip, the close box takes the tap.
- **Order:** a new card goes first, at the top left; a card already open
  keeps its place when it is opened again. Home is laid out from the cards
  each time it is come back to from an app, on the page holding the app
  just left. A card closed on Home leaves its place empty until then;
  empty places at the end go, and a page left empty with them. The
  launcher is a sheet over Home, so opening and closing it is not leaving
  Home.
- **Pages:** more than four cards make more pages, turned by a flick up
  (the next) or down (the one before) anywhere above the favourites, with
  the thin scroll bar at the area's right edge, from under the top row's
  close boxes to the lower row's foot, shown only then. The log says `wx:
  home page from=1 to=2 of=2`.
- **Empty:** nothing open, Home is blank above the favourites.

How the pictures read at the new size (`wx-thumbnails.png`: Memos, then
Clock, which is not built, each the three ways): drawn again, Memos stays
crisp, every row and rule in place, eleven rows a card. Scaled to 0.43 and
cut at half, Main's text is still readable but most 1 px rules vanish.
Dithered, the rules come back as dotted lines and the text is readable but
ragged, a little worse than at 0.6; the app's 1 px scroll bar is a broken
line. Small text, such as Clock's "Not built in WxOS yet.", is a smudge
either way. So the dithered card says which app it is, by its strip, and
roughly what is on it, not what it says.

**What a card is in memory.** PxOS keeps nothing of an app once it is left
but a few numbers of its place (`App::saveAppState()`: Memos' memo, cursor
and list page and category; Tasks' the same), in an app preference record
of the kind Unsaved, and opens it there again. A WxOS card is the same: the
app and its place (`wx::Card`: the category its list shows and its page),
a few bytes. Its picture is drawn again from the store each time Home is
drawn, so it never shows what is no longer so, and no picture is kept. A
picture kept would be 17,280 bytes a card at 1 bit; keeping one would only
pay once drawing an app's card again is slower than a refresh.

## The first build

The black status line, Home's four cards a page with their close boxes,
the launcher grid, Memos and Tasks under the new top bar, the ellipsis
menu with its Category and Sort by layers, flick paging, the power
button's sleep and wake with its sleep pictures, the device's menu with
Light, Dark mode, Screen edges and Sleep picture, the frontlight, dark
mode, the black border, the splash screen at a restart, and a memo opened
to read ([A memo open](#a-memo-open)), the keyboard and the launcher's
search ([The keyboard](#the-keyboard), [Search](#search)), and the dialog
box with the low battery's alert ([Dialogs](#dialogs)). Editing a
record, opening a task, the device's menu's Wi-Fi, turning and Settings
rows, and other settings are not built. It runs in the
simulator and the host tests, and builds and packages as firmware that
`flash.sh --wxos` writes ([below](#on-the-device)); it has not run on a
device.

Geometry is the design's round 3 (rows J and K): the menu's layer starts
halfway down the row that opened it and steps 46 px toward the middle; the
list's rows are 56 px, eleven a page; the scroll bar's arrowheads are 9 px
across, its rail 1 px and its thumb 5 px. The launcher shows PxOS's 60 px
icons in the design's 64 px squares, and the favourites PxOS's icons too.

Seen once drawn in real pixels:

- Tasks' due-date headings take a whole 56 px row each, so a page shows
  fewer tasks than its eleven rows suggest.
- A layer over the first menu hides the lower half of the row that opened
  it, its label included; the stipple marks what is left of it.
- The light stipple that marks a row (one pixel in eight) reads faint in
  1 bit; a denser one would mark more and crowd the text.
- The scroll bar and a menu's shadow still touch at the screen's right
  edge, as accepted for the first version.

## The splash screen

WxOS shows PxOS's splash screen ([power.md](power.md#the-splash-screen))
with its own name: "WxOS" large with the stippled shadow, "Starting…" and
the build's number. The rule for when is PxOS's (`ui::splashShows()`):
every restart and power-on, a flash included, and never a wake from sleep,
light or deep. One drawing serves both shells, `ui::drawSplash()` in
`src/ui/splash.h`, given the name and the border.

The name is Classic Bold five times over, PxOS's splash font. It is also
WxOS's Title stand-in (`src/wx/type.h`), and none of the stand-ins is large
enough at its own size; Display is figures only. "WxOS" is wider than
"PxOS": its ink and shadow are 425 px across, 27 px from each side of the
panel, where PxOS's are 395. "Starting…" is Classic Standard, WxOS's Main
stand-in, and the number is drawn as PxOS draws it.

It lays out inside the border stored in PxOS's settings record and draws
the border, so the border is on the panel from the splash on and does not
appear with Home. With dark mode on in that record, it is drawn dark:
every pixel inside the border turned over, the border black
(`drawSplash()`'s `dark`). PxOS's splash is always light, since PxOS's
dark mode is the App's and the App does not exist yet when it draws; WxOS
reads the record first anyway, for the border. The name and "Starting…" sit about the middle of what
the border leaves, and the number keeps its distance from that space's
foot. With the same width on every edge only the number moves, up by the
bottom edge's width; with 12 px all round the name is 15 px from the
border on each side.

The order in `setup()` in `src/wx/wx_main.cpp` is PxOS's:

1. The panel's driver starts, and PxOS's settings record is read for the
   border and the appearance (`wx: settings read=...`, `wx: settings
   light ...`), before anything else.
2. The splash is drawn into the panel's framebuffer and its full refresh
   started (`wx: splash start t=... held=upright`), in the background, as
   every refresh but the sleep screen's is
   ([Refreshing in the background](#refreshing-in-the-background)).
3. While it runs, the glue starts touch, mounts the data partition, reads
   the records, the clock and the battery, and draws Home.
4. It waits out what is left of the splash's refresh, logs how long it
   was up, and starts Home's fast refresh, which runs on into the loop.
   With no splash, Home's is a full refresh, as before.

The timing line is PxOS's under WxOS's prefix, its fields as PxOS's
([power.md](power.md#how-long-a-boot-takes)):

```
wx: splash shown_ms=... waited_ms=... start_ms=... call_ms=...
```

WxOS has no `ui: alive` line, so it is not printed again. The summary
`flash.sh --wxos` prints after a flash reads on to Home's first refresh and
has a `splash:` line: how long it was up and how much of that was waiting.

How it was checked: `test_wx` (`test_splash`) draws it with no border and
with 12 px on every edge and checks it against PxOS's below the name, the
border's black, and where the name and the number land. `sim_test.sh` runs
`wx-splash` with `--splash` on a blank flash (`test_wx`'s render, one full
and one fast refresh, Home after it, and the boot summary's line),
`wx-splash-edges` inside the border `wx-edges-1` stored, and
`wx-sleep-deep-2` with `--splash`, which must show none.

## Sleep

The power button sleeps and wakes WxOS as it does PxOS
([power.md](power.md)), through the same code: `power::PowerButton`,
`power::AutoSleep` and `power::sleptFor()` for the rules, and
`power::board` for the board (the button, the rails, the light's pins,
light and deep sleep, the pins after a deep sleep). The glue's
`sleepNow()` and `wakeFromLight()` in `src/wx/wx_main.cpp` are short:
PxOS's are tied to its App, the store's flush, the card copy, NVS and the
Timer, none of which WxOS has, so nothing in `src/main.cpp` was worth
moving out for them. The one part moved out is where the store keeps its
records' text, PSRAM first (`store::psramFirst()` in
`store/littlefs_files.h`), which both glues now set.

Taken from PxOS:

- A short press sleeps once the button comes up, never while it is down.
  The press that wakes it, or turns it on, is not a press.
- Two stages: light sleep with the screen kept, touch and card rails off;
  after an hour (`power::kLightSleepMs`), deep sleep. Only the power
  button wakes it. `-DX4_POWER_LIGHT_SLEEP=0` goes straight to deep sleep,
  as in PxOS.
- The low battery's alert at 10% and its sleep at 3%, with the wake
  refused while it stays there ([The low battery](#the-low-battery)).
- From light sleep it wakes to the screen it slept on, drawn with a full
  refresh, the clock and the battery read again. An open menu closes at
  the sleep, as PxOS's overlays do.
- Auto-sleep after 2 minutes without a touch or a press, PxOS's default.
  WxOS has no setting for it, so it is fixed. Charging holds it off.
- A long press, held 2 s, turns the light on or off when the hold reaches
  2 s, and no sleep follows ([Light](#light)).
- The light goes off through the sleep, its pins held low; the wake sets
  it again as it was (`wx: light off why=sleep`, then `wx: light on=...
  why=wake`).

Left out:

- A wake from deep sleep is a boot to Home with no cards. WxOS keeps no
  sleep record, so after an hour asleep its place is lost.
- The `ui: alive` line and the last sleep's and wake's lines printed
  again after it, which PxOS uses to read a sleep from the host.

### Sleep pictures

The sleep screen is a picture that fills the whole 480 x 800 panel in
black and white, with no text over it and no black border drawn over it,
drawn with a full refresh. They are shared with PxOS
(`src/picture/sleep_pictures.h`), whose sleep screen shows them when
Preferences > Screen > Sleep screen is Pictures, or Book cover with no
cover to show ([power.md](power.md#the-sleep-screen)).

- **The set.** Six are built in (`src/picture/sleep_pictures.cpp`), listed in
  this order:
  - Great Wave: Hokusai's Great Wave off Kanagawa (about 1830 to 1832),
    the crest with Fuji under it.
  - Sudden Shower: Hiroshige's Sudden Shower over Shin-Ōhashi Bridge and
    Atake (1857), the landscape of the set.
  - Peacock Skirt: Aubrey Beardsley's drawing for Salome (1894).
  - Arcs: seigaiha, overlapping scales of concentric rings, 120 px
    across.
  - Tiles: Truchet's tiles, 80 px square, quarter circles in black and
    white bands.
  - Dots: a halftone screen at 45 degrees, from specks at the top to dots
    run together at the foot.

  The patterns are drawn by code, a test for each pixel, and cost no flash.
  The art is stored deflated, 21 to 38 KB a picture in place of 48,000
  bytes, and inflated into PSRAM each time one is drawn; if that fails, the
  sleep shows Arcs in its place (`wx: sleep_picture failed picture=...
  result=... shown=arcs`).
  The art is public domain, from reproductions Wikimedia Commons marks so;
  `src/picture/sleep/SOURCES.md` gives each one's title, maker, year, page
  and licence, and what was tried and dropped. Woodblock prints and pen
  drawings came through 1 bit well; engravings did not, since their fine
  hatching averages to gray at this size and dithers to noise.
- **How the art is stored.** Raw, 1 bit a pixel, 48,000 bytes each, as
  `scripts/sleep_picture.py` writes it from a source image: cropped to 3:5,
  averaged down to 480 x 800, its levels set, and dithered (Atkinson's
  error diffusion). app0 is 3 MB, and WxOS was 664,944 bytes before them, so
  room was not the question; raw costs nothing to draw and needs no decoder.
  The three add 144,000 bytes and the patterns' code a little more:
  WxOS is now 812,848 bytes.
- **Choosing.** The device's menu has Sleep picture, its value the choice.
  It opens a layer of Shuffle and each picture by name, the current one
  marked. Choosing one closes the menu, as any choice in a WxOS menu does,
  and changes nothing on screen. Shuffle, the default, shows a different
  picture at each sleep, never the one the last sleep showed; which one the
  last sleep showed is kept in memory only, so after a deep sleep's boot
  the first may repeat it. A choice a later build stored that this build
  does not have is Shuffle.
- **Where the choice is kept.** In WxOS's own NVS namespace, `wxos`, key
  `sleep_picture`: the picture's key (`great-wave`, ...) or `shuffle`, as
  bytes. PxOS never reads that namespace. It is written only when the
  choice changes, never at a sleep.
- **What a picture is.** Anything behind `picture::SleepPicture`
  (`src/picture/sleep_pictures.h`): a key, a name, and `draw()`, which fills a
  480 x 800 surface in black and white. The owner's own pictures from the
  microSD card are planned for later ("soon but not yet"); each would be
  one more `SleepPicture`, read from the card.

The log: `wx: sleep_picture read=loaded|missing|unreadable bytes=N` and
`wx: sleep_picture choice=... why=settings` at boot; `wx: sleep_picture
chosen="Peacock Skirt"` and `wx: sleep_picture saved choice=peacock-skirt
bytes=13 ok=1` when chosen; `wx: sleep_picture shown=KEY choice=...` at
each sleep, before `wx: shown screen=sleep ...`. The renders are
`wx-sleep-<key>.png` and `wx-device-sleep-picture.png`. The rest of
sleep's log is `wx: sleep cause=...`, `wx: sleep stage=deep` and `wx: wake
stage=light ...`.

Until this was built, the sleep screen was a stand-in: "Asleep" white on
black.

## Light

PxOS's frontlight ([light.md](light.md)), the same three settings, shared:
on or off, brightness 1 to 5 and warmth Coolest to Warmest, kept in PxOS's
settings record, so the light is the same in both shells, as the border is.

- **The device's menu** has Light, its value Off or On. It opens a layer
  of three rows, built from the menu's own rows and layers, in the order
  of PxOS's Frontlight rows (Preferences > Screen):
  - **Light**, Off or On: a toggle, changed in place, as Dark mode is. The
    light changes at once and the menu stays open, so the person sees it.
  - **Brightness**, its value the step (1 to 5), leading to a layer of the
    five steps, the current one marked.
  - **Warmth**, its value the warmth's name, leading to a layer of the
    five, the current one marked.

  Choosing a step closes the menu, as any choice in a WxOS menu does, and
  the light takes it at once. As in PxOS, choosing a brightness or a
  warmth also turns the light on. The step already set, with the light on,
  closes the menu and changes nothing.
- **Holding the power button 2 s** turns the light on or off when the hold
  reaches 2 s, as in PxOS, and the release that follows does nothing. It
  changes nothing on screen, but the device's menu's Light row and the
  Light layer's toggle, when they are open, which show the change.
- **Sleep and restarts.** The light is off through a sleep and back at the
  wake ([Sleep](#sleep)); a restart or a power-on sets it as the record
  holds it.
- **The board.** The duties and the pins are PxOS's:
  `power::setLight()` in `src/power/frontlight.h`, which PxOS's
  `applyLight()` now calls too, over `power::lightDuty()`.

Whether a choice of step should keep the menu open, so a person can try
the next step without opening it again, is a question for the device: on
the panel, each step costs a refresh, and the light itself is the
feedback.

The log: `wx: light set on=1 brightness=3 warmth=Neutral why=menu` (or
`power_button`, or `settings` at boot), `wx: light brightness
chosen="5"`, and the board's line, PxOS's under WxOS's prefix:
`wx: light on=1 brightness=3 warmth=3 cool_duty=184 warm_duty=184
full=1023 permille=360 ok=1 why=change` (or `boot`, `wake`); `wx: light
off why=sleep`; `wx: settings saved record=loaded bytes=53 ok=1 light
on=1 brightness=3 warmth=3`.

## Dark mode

PxOS's Appearance ([display.md](display.md#appearance)), Light or Dark,
shared: kept in PxOS's settings record, so both shells agree.

- **The device's menu** has Dark mode, under Light, its value Off or On. A
  tap changes it in place: the menu stays open, its rows where they were,
  and the whole screen is drawn again in the other appearance with a full
  refresh, which leaves no ghost of the other.
- **Every screen draws light on black:** Home and its cards, the
  launcher, the apps' lists, the app's line, the menus and their layers,
  the favourites bar, the splash ([above](#the-splash-screen)). Icons, the
  close boxes and the stipples look as they do with their pixels turned
  over; the launcher's mark, pressed, is a white square.
- **The menus' shadows are plain black,** covering what is under them, as
  PxOS's are in Dark: a box with a white border stands on black, not on a
  turned-over stipple.
- **The status line stays black,** with a 1 px white line along its foot,
  as PxOS's device bar does: white text on black either way, and the line
  keeps it apart from what is under it. The other way, turning it over
  with the rest, is a white band across the top of a dark screen, a lamp
  in the dark; `wx-dark-home-status-white.png` shows it, and it is not
  built.
- **The black border stays black.**
- **Not changed:** the sleep pictures. PxOS's rule leaves its sleep screen
  as it is, and a picture turned over would be its negative.

How it is drawn: as PxOS's. While a screen draws, `ui::dark()` is true
(`ui::DarkDrawing`, `src/ui/dark.h`, which PxOS's chrome now takes its own
from), and the one part with a rule of its own, a menu's shadow, draws as
paper. Then `Shell::draw()` turns over the tones of what it drew below the
status line, in one place, draws the white line, and draws the border. No
other part of the shell changes, and Light draws exactly as before.

The log: `wx: appearance dark why=menu` (or `light`, or `why=settings` at
boot), `wx: settings saved record=loaded bytes=53 ok=1 appearance=dark`.

How the two were checked: `test_wx` (`test_light_menu`, `test_dark_mode`)
taps through the menus, and checks that each dark screen is its light one
turned over below the status line, but for the menus' shadows, the white
line and the border. `sim_test.sh` runs `wx-light-1` on a blank flash with
`--keep-nvs` (the light on, at 5, off and on by the hold, then Dark; the
screens are `test_wx`'s, and the light's duties are counted in the
simulator's light lines), `wx-light-2` with `--splash` on that record (the
dark splash, the light on at boot, Home dark), and PxOS's
`ui-light-dark-from-wxos`, which boots PxOS on it with the light on at 5
and its launcher dark. `wx-sleep` checks the hold, and the light off
through a sleep and back at the wake.

## Screen edges

PxOS's black border ([display.md](display.md#the-black-border)), the same
setting, shared: the owner, 2026-12-16, "we need the 4 side offset
controls from PxOS stat." The X4's bezel covers a few pixels at the
panel's edges, a different amount at each, so each edge is set on its own.

- **The device's menu** has Screen edges, its value the width all four
  share, or "Mixed". It opens a layer of Top, Bottom, Left and Right, each
  showing its width; each of those opens a layer of Off, 4 px, 8 px and
  12 px, the current one marked. Choosing a width closes the menu, as any
  choice in a WxOS menu does, and draws the whole screen once with a full
  refresh, which leaves no ghost of the old layout. The width already set
  closes the menu and changes nothing.
- **A width** draws that many pixels of black along that edge of the whole
  480 x 800 image, on every screen but the sleep screen, whose picture
  runs to the panel's edges. WxOS is upright only, so the edges are the device's
  as held. The widths and the drawing are PxOS's (`ui/border.h`, which
  PxOS's `chrome.h` now takes them from).
- **Every screen lays out inside it** (`wx::Area` in `src/wx/parts.h`):
  the status line, the app's line, lists, Home's cards, the favourites
  bar, the launcher, the menus and their layers. The sleep picture does
  not: it fills the whole panel. What runs along the top and the left
  keeps its place in the area;
  what runs along the right and the bottom (the battery, the ellipsis, the
  scroll bar, the foot, the favourites bar) keeps its distance from the
  area's right and bottom. A list shows as many 56 px rows as fit, ten
  instead of eleven once the top and bottom take more than 16 px between
  them, and keeps its first row on screen when that changes, as PxOS's
  lists do. The launcher's four columns share the area's width. Home's
  cards share its width and height ([Home's cards](#homes-cards)).
- **Touch maps to what is drawn:** a contact is moved into the area's
  coordinates, and one on the border is taken where the area meets it, so
  a tap on the top border lands on the status line.
- **It starts from PxOS's widths.** At boot WxOS reads PxOS's settings
  record and lays out inside the border stored there, so a device that
  ran PxOS with a border comes up inside it.

What WxOS writes, and where: everything in NVS. The sleep picture is
WxOS's own, in its own namespace ([Sleep](#sleep)). The border, the light
and dark mode are shared, kept in PxOS's settings record in NVS, namespace
`organizer`, key `settings` (`ui/settings_nvs.h`, which PxOS's
`src/main.cpp` now reads and writes through too), in PxOS's format,
encoded by PxOS's own `encodeSettings()`. When one of them changes,
`storeSettings()` in `wx_main.cpp` reads the record again, replaces that
one setting, and writes the whole record back, 53 bytes, as PxOS's
`saveSettings()` would. So the other settings in it come back as they
were, and PxOS, flashed back, finds what WxOS chose. With no record yet, it
writes PxOS's defaults with that setting, which PxOS loads as it loads no
record, but for it. A record this build cannot read (one longer than its
format, from a newer PxOS, or a damaged one) is not written: the setting
holds until the next boot, and the log says `wx: settings write_refused
reason=unreadable`. At boot the record is opened read only, so a device
with no settings namespace gets none. The data partition is written only
when a record changes ([The data partition](#the-data-partition)).

The log: `wx: settings read=loaded|missing|unreadable bytes=N border
top=... bottom=... left=... right=...` at boot; `wx: black_border top=...
area=X,Y,WxH rows=N why=settings|menu` when the layout changes; `wx:
screen edge=Top chosen="8 px"`; `wx: settings saved record=loaded bytes=53
ok=1 border ...`.

How it was checked: `test_wx` (`test_screen_edges`, `test_device_menu`)
draws the screens with a border and checks the black, the area and taps on
the border. `sim_test.sh` runs PxOS's `ui-clock-format-1` into a flash
folder with `--keep-nvs`, so PxOS saves a record with the 24-hour clock;
WxOS's `wx-edges-1` sets two edges through the menu; the folder must be
file for file as PxOS left it, and the record must differ only in its four
border bytes and its check bytes. `wx-edges-2` boots WxOS inside that
border and matches `test_wx`'s render, and `ui-border-from-wxos` boots
PxOS on the record and checks its launcher's pixels for the border.

## The data partition

WxOS reads and writes the record store PxOS keeps, through PxOS's own
store code, so a record WxOS writes is one PxOS reads and the other way
round. Until 2026-12-20 it wrote nothing there (its store's files refused
every write), a safety for the first flashes; typing a memo needed the
writes ([A memo open](#a-memo-open)).

- **The same files and the same safety.** The store's files are PxOS's
  (`store::LittleFsStoreFiles`, `store/littlefs_files.h`), over the same
  collections (`store/collection.h`), so everything
  [storage.md](storage.md) says of a write holds in WxOS unchanged: a
  save is one entry appended to the app's file, written, synced and
  closed, each answer looked at, and counts as saved only when it is in
  flash; a file is rewritten whole only through a temp file and a rename;
  a torn last entry is left out at the next load and the file rewritten
  without it; a file this build cannot read is left as it is and every
  save to it refused. A load tidies what a cut-off rewrite left (a temp
  file removed, or taken up) as PxOS's does.
- **Compaction** runs at PxOS's moments (`store/compaction.h`): after
  the sleep screen is drawn, and after a minute with no touch, never
  inside a typing save but for the store's own three cases (the file's
  first write, a torn tail, and the ceiling far above "due"). Before
  sleep, whatever is still only in memory is written, as PxOS's
  `flushStore()` does.
- **Deletions a desktop has not had** are held through a rewrite: WxOS
  reads `/store/sync.txt` at boot, as PxOS does, before anything can
  rewrite the memos' file (`wx: sync marks ...` when it holds any). WxOS
  never syncs, so it never moves a mark.
- **The card copy waits for PxOS.** WxOS copies nothing to the card. A
  record it saves is marked as waiting for its copy, as every save is,
  and PxOS's card copy writes its file the next time PxOS runs; Memos'
  card files, snapshots and Import are PxOS's alone.
- **It mounts the partition as it is, or not at all.** It never formats
  it, even when it is blank, which PxOS does: on a blank partition WxOS
  runs with the first-run placeholders in memory and writes nothing, so a
  blank partition stays blank until PxOS formats it. On a partition that
  mounts without the store's folder, it makes the folder, as PxOS does.
  The boot log says `wx: storage mount=ok store_dir=1 writes=on
  reason=none` (`writes=none` where nothing can be written).
- **Only a change writes.** A boot, a list, a menu choice (a category, an
  order, kept in memory), a sleep and a wake write nothing to the
  partition; a memo typed, a new memo and a deletion do
  ([A memo open](#a-memo-open)).
- In NVS it reads PxOS's settings record, and writes it only when the
  device's menu changes the border, the light or dark mode, or the power
  button's hold the light ([Screen edges](#screen-edges)). It reads and
  writes its own namespace, `wxos`, for the sleep picture
  ([Sleep](#sleep)), which PxOS never opens. It writes no sleep record to
  RTC memory.

How that was checked: `sim_test.sh` runs PxOS's `ui-memo-persist-1` into a
flash folder, then WxOS on it (`wx-pxos-store`: boot, Memos, a category
chosen, a sleep and a wake), and compares every file before and after: a
flash PxOS wrote comes back byte for byte when WxOS only reads. Then it
puts a temp file beside the memos, which a load removes, and checks that
WxOS's load removes it and leaves the folder file for file as PxOS left it
(`wx-store-tidy`), and checks that a blank flash folder is still blank
after WxOS's runs on it. The memo cases ([A memo open](#a-memo-open)) check
that what WxOS types reads back in PxOS, and that a power cut between
keystrokes leaves the memo as of its last save. The simulator's flash is a
model, so what the device's littlefs does is read, not run:

- Mounting is what PxOS does at every boot, with Arduino's `LittleFS.begin()`
  and `format_if_mount_failed` off. That call also asks esp_littlefs to grow
  the filesystem to the partition's size, which writes only when the
  filesystem is smaller than the partition. PxOS made it at the partition's
  size, so it is believed to write nothing.
- That a write cut by a power cut leaves the file whole, old or new, is
  littlefs's, which the storage probe saw in 40 resets of 40 mid-save
  ([storage.md](storage.md), "How a save is written"). WxOS's writes are
  the same calls.
- The Arduino core starts NVS at every boot (`nvs_flash_init()` in
  `initArduino()`), for WxOS as for PxOS. A panic writes the coredump
  partition, as for PxOS. Neither is the data partition.

## On the device

`./scripts/build.sh` builds WxOS beside PxOS and the Drive image, and
`package.sh` puts it in `dist/wx/firmware.bin` after checking that it was
built for PxOS's partition table, fits app0, and keeps the deepest chain
of calls on its 16 KB loop stack under 12 KB, as PxOS's. `MANIFEST.txt`
lists it.

To put WxOS on a device that runs PxOS on the organizer's layout
(`partitions.csv`):

```sh
./scripts/flash.sh --wxos --backup-dir DIR
```

It is PxOS's update ([x4-pro-bringup.md](x4-pro-bringup.md)) with one
image changed: it builds, reads the device's partition table and stops
unless it is the organizer's, checks every range it writes
(`flash_layout.py`), backs up the data partition to DIR (outside the
repository), then writes WxOS to app0, the Drive image to app1 and
otadata to start app0, and summarizes WxOS's boot. `--dry-run` prints the
commands without a device. A device on an older layout is refused, and
`--wxos` does not go with `--repartition`: move the layout with PxOS
first.

To go back to PxOS, the same command without `--wxos`:

```sh
./scripts/flash.sh --backup-dir DIR
```

PxOS comes back with its records as WxOS left them, memos typed, made or
deleted in WxOS included, and with its settings as they were but for a
border, a light or a dark mode chosen in WxOS, which it keeps. Its card
copy then writes the card files of what WxOS changed. WxOS's own namespace, with the sleep
picture, stays in NVS for the next time WxOS is flashed; PxOS does not
read it. The backup from either run is there if they are not; it holds
the data partition, not NVS.

What only the device can show:

- That the GT911 touch panel and the pad below the screen are read while
  the panel refreshes, as in PxOS, and how a flick read at lift feels
  ([Refreshing in the background](#refreshing-in-the-background) lists
  what to read in the log).
- That WxOS mounts PxOS's partition and lists its memos and tasks
  (`wx: storage mount=ok store_dir=1 writes=on`, `wx: boot memos=N ...`),
  and that PxOS, flashed back, has them all, with what WxOS changed.
- That the power button sleeps and wakes it, the sleep screen stays on
  the panel, and touch works at once after a wake (`wx: wake stage=light
  ... touch_ms=...`). The same unknowns as PxOS's sleep apply
  ([power.md](power.md#what-only-the-device-can-tell)).
- That a wake after an hour asleep boots to Home (`wx: power
  reset=deepsleep deep_wake=1`).
- That auto-sleep comes after 2 minutes on battery, and not while
  charging.
- How long the splash is up, and whether the start-up's work finishes
  inside its refresh (`wx: splash ... waited_ms=...` above 0) as it does
  in the simulator. That the splash's asynchronous refresh behaves under
  WxOS as it does under PxOS: it is the same driver call, PxOS's has run
  on the device, and WxOS's has not.
- That WxOS comes up inside the border PxOS stored
  (`wx: settings read=loaded ... border top=...`), that a width chosen in
  the device's menu sticks across a restart, and that PxOS, flashed back,
  draws it. Whether the device's NVS refuses the read-only open of a
  missing namespace with a log line from the core: believed harmless.
- Whether a 30 px status line is easy enough to hit with a finger; a tap on
  the top border counts as one on the line.
- Whether a 28 px close box with a 48 px tap area is easy to hit and hard
  to hit by mistake when opening a card, and how the cards' pictures read
  on the panel.
- How the sleep pictures look on the panel at arm's length: whether the
  dithered art reads as the picture or as noise, whether the patterns'
  large black areas (Tiles, the foot of Dots) leave a ghost of the screen
  before them after the full refresh, and whether the picture stays
  unchanged through an hour of light sleep and after the deep sleep. How
  long drawing a picture takes before the refresh (`wx: refresh n=...
  mode=full ms=...` times the refresh alone).
- That the choice of sleep picture survives a restart and a flash back to
  PxOS and forward again (`wx: sleep_picture read=loaded bytes=N`), and
  that writing WxOS's own namespace leaves PxOS's settings as they were.
- That the light comes on from the device's menu and the power button's
  hold, and that its steps and warmths look as they do in PxOS: the same
  code sets the same pins, and what only the device can tell about the
  light itself is in [light.md](light.md#what-only-the-device-can-tell).
  That it is dark through a sleep and back at the wake, and on after a
  restart when it was on.
- How dark mode reads on the panel, above all with the light on, and how
  much a fast refresh of white on black leaves of the screen before
  (Home's cards, a menu opening over a dark list). Whether the full
  refresh at the toggle is enough to clear the light screen's ghost.
- Whether the dark splash's full refresh leaves anything of the screen
  before the restart.
- How a memo open reads at arm's length: Main's stand-in on 40 px lines,
  the two-line bar, and whether the back mark and the bar's left half are
  easy to hit and hard to hit by mistake.
- How the keyboard types: whether 48 x 64 px keys are easy to hit, how the
  light stipple reads on the keys that type no letter, and how typing
  feels with keys drawn while the panel refreshes and shown a refresh's
  worth at a time. Each letter redraws the whole screen, as every change
  does in WxOS.
- The low battery on a real discharge: that the gauge's 10% and 3% come
  when they should, that the alert and the battery's sleep screen read at
  arm's length, and that a wake at 3% goes back to sleep without touching
  the panel.

