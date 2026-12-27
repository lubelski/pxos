# PxOS without the device bar

PxOS is moving away from the device bar along the bottom of every screen,
toward a full screen with quick access kept close at hand. This page
records what the design rounds of 2026-12-24 decided, what is still open,
and the order of the build. All three pieces are built: the title row,
the action bar and the hide key (2026-12-24), then the home button and the
floating bar, with the device bar gone, and the launcher's bar
(2026-12-25).

WxOS ([wxos.md](wxos.md)) tried several of these ideas first. The owner's
reading of it: "WxOS proved the point that some modernization would be
nice, but also didn't land any of them perfectly, so I want to iterate from
PxOS as well." So this work starts from PxOS's own screens and look, not
from WxOS's.

The mockups are in Figma, in the PxOS Apps file, on the page "Without the
device bar: round 1" (rows 1 to 16, top to bottom). Their type is Inter
standing in for PxOS's own fonts.

## Why the bar can go

The bar's default slots were Menu, Keyboard, the time, Up and Down.

- **Up and Down:** a flick anywhere on a paged screen's content now turns
  a page ([scrolling.md](scrolling.md)), and the side buttons still do.
- **The time:** it moves to the launcher's bar (below).
- **Menu and Keyboard:** see the title row and the keyboard below.
- **Home:** the home button below the glass.
- **Everything else** a slot could hold (Light, Full refresh, Rotation and
  the rest) moves to the floating bar.

## Decided

Each item gives the owner's words where they settled it. The rest is
marked as the session's reading.

### An app's title row

No rounded tab. The app's name on the left and its category on the right,
in black on white, over the 2 px rule the title row already has. No time
and no battery: "this title line looks fine, but no need to have battery or
time in this title bar for an app. then we just exempt the launcher entirely
and use a custom title bar there."

Built 2026-12-24 ([layout.md](layout.md#the-title-row-and-the-action-bar)).
The launcher kept its tab until its own bar was built, 2026-12-25.

A tap on the title row opens the menu bar, as on Palm OS 3.5, in place of
the bar's Menu slot. The owner: "menu should always be available by tapping
at the top". The category picker on the right keeps its own job (the
session's reading), and so do Preferences' panel picker and Datebook's
previous and next arrows. A screen with no menus does nothing.

Built 2026-12-25, in every app and on the launcher.

### The action bar

Command buttons (Done, Details…, New) move to an action bar at the bottom
of the screen, marked off by a 2 px rule above it. With the keyboard open
it sits directly on the keyboard. The owner: "why wouldn't we move these
action buttons down to be closer to the keyboard ? and I almost want to
invent a motif where they're in some kind of action bar that's explicitly
delimited", then, of the version with rules: "yeah let's give this a shot.
the scroll bar should extend to it". So a screen's scroll bar runs down to
the action bar's rule.

- The session's reading: every screen with command buttons uses the
  action bar, keyboard or not.

Built 2026-12-24 ([layout.md](layout.md#the-action-bar)): the buttons 8 px
under the rule and 8 px above the area's foot or the keyboard, in every
font. Datebook's trial row became it. Sync's Wi-Fi… stays in its page.

Tried on the device, the owner, 2026-12-25: "let's try the mini font on
the labels for the action bar". The labels are in Glance, and the buttons
44 px tall in every font, the touch floor, Classic's down from 56
([layout.md](layout.md#the-action-bar)).

### Closing the keyboard

A thin key between 123 and the space bar closes the keyboard: "if this is
instead a thiner button inbetween the 123 and the space bar it'll work
fine". Its icon is the keyboard with a down chevron.

Built 2026-12-24 ([memos.md](memos.md)): a letter key's width, 45 px, taken
from the space bar. A dialog typed into, whose keyboard is the dialog's,
has a keyboard without it, the space bar whole (owner: "let's have a
variant/option that doesn't have the key"); the turned strip has none.

A tap on a text field opens the keyboard, in place of the bar's Keyboard
slot. Opening it with no field to type into takes more steps, through the
floating bar's Keyboard action. The owner: "keyboard is more steps to \"just
open\" but tapping any text field should open it contextually".

Built: the fields already did. A memo's or a note's text, a task's or an
event's title, a card app's typed field, and the dialogs typed into (a
category's name, a Wi-Fi password) open the keyboard when tapped. The
floating bar's Keyboard opens it anywhere.

### The home button and the floating bar

The capacitive button below the glass becomes the one home button. Today
it is one more control in Preferences > Keyboard and Buttons > Side Buttons; in this mode it stops
being reassignable. The device bar goes away entirely, not kept as an
option: asked whether today's bar should stay as a setting, the owner said
"go away entirely". The owner: "the X4's capaciativbe button could become
more of a singleton".

- **A tap** goes Home, as today.
- **A hold** opens the floating bar: a bar of actions floating over the
  bottom of the screen. It is white on black, with no shadow, and corners
  "a smidge more round rect than G4 but not as much as G3", which the
  mockups draw at 12 px (G4 was 8 px, G3 18 px). It holds no time: "I don't
  think we need the time but the format is quite nice." The owner on
  white on black: "that's actually very cool. it clearly sets itself
  apart from the rest of the UI". It is the one shape in PxOS this round,
  so "it's fine to have it be a little special".
- The mockups show five actions with labels: Menu, Keyboard, Light,
  Rotate, Refresh. Its slots are set the way the bar's were, a slot count
  and any action in any slot, on a Preferences panel of its own: the owner,
  "configurable in the same way on its own new prefs panel".
- The 5-way Nav layout ([navigator.md](navigator.md)) is a layout of the
  bar, so it goes with the bar (the session's reading).
- The session's reading: it closes after an action, a tap elsewhere, or
  another hold.
- Black on white with a solid shadow was not chosen for this, but "this
  style I bet we bring back somewhere else".

Built 2026-12-25. The choices the build made, each the session's reading:

- **The hold** is 700 ms, the time the firmware's input layer already took
  for a long press of the home button (FreeInk's `HOME_KEY_LONG_PRESS_MS`).
  The tap goes Home on release, as before; a hold does not also go Home.
- **Its shape:** 12 px clear of the area's sides and foot, at most 456 px
  wide and centred, 100 px tall, the same bar held either way. Each slot
  is its action's icon over its label in Compact, white on black. Dark
  turned it over with the rest at first. The owner, 2026-12-25: it "should
  remain in WOB when in dark mode, it should just have a border", so there
  it is white on black with a 1 px white border.
- **What it closes and what it leaves:** an action closes it and then
  runs; a tap anywhere off it closes it and does nothing else; another
  hold closes it. A hold over a menu or a picker's list closes that and
  opens the bar. Over a dialog or an alert it does nothing, since those
  are modal; nor while the screen is busy.
- **Its slots:** 4, 5 or 6 (5 by default), each one of Menu, Keyboard,
  Light, Rotate, Refresh, Home, Page up and Page down, and Dark since
  2026-12-25.
- **More:** the owner, 2026-12-25: "a \"more\" item at the end that lets you
  open even more of them (or maybe we support a double height, but I
  prefer progressive disclosure)". It is always the last item. Opening it
  adds a second row over the first, which does not move, holding every
  action the slots do not. That the second row fills itself, with nothing
  to set, is the session's reading.
- **Its panel:** Preferences > Screen > Floating Bar, in the Personal section
  between Buttons and Keyboard (the index is alphabetical). It draws the
  bar as it will look; a tap on a slot lists its actions. Preferences >
  Buttons keeps the two side buttons and shows the home button's tap and
  hold, which are fixed.
- **Settings saved before:** the bar's slots carry over where they were
  chosen. A bar as it shipped, or the 5-way Nav layout, gets the floating
  bar's defaults. Otherwise the slots shown keep their actions in order,
  less the ones the floating bar does not offer (the time, Scroll, Esc,
  Nothing), topped up to 4 from the defaults. The home button's old action
  is dropped; a side button set to something no longer offered becomes
  Nothing.
- **What went with the bar:** the 5-way Nav layout and the focus it moved
  (nothing else reached it), the bar's flick, the Bar Slots panel, and the
  bar's own clock. The app area is the whole screen, 480 x 800 upright and
  800 x 480 turned; the action bar, the scroll bar and the keyboard sit at
  its foot.

### The launcher's bar

The launcher has no title row. It has its own thin bar floating at the
top, 8 px in from the edges, with 6 px corners and a 1 px border (a
solid black shadow 2 px deep along its bottom edge came off the day
after; see below). Inside it, in black
on white and in Compact, everything centered on the bar's height:

- on the left, the time with am or pm after it, smaller and bold;
- then a battery drawn as a small upright tank with a 1 px wall, filled
  from the bottom;
- on the right, the category in its own pill, 1 px outline, small round
  corners, with no chevron. A tap opens the category list as today;
- just left of the category, the Wi-Fi status as a fan of three bands
  over a dot. Joined, filled bands show the signal strength and the bands
  above it are outlined. Joining or not joined, every band is outlined.
  With Wi-Fi off, the fan's outline is a single wedge with no bands;
- room left of that for other things as they come up. Search (typing to
  filter) is the first candidate.

The owner's idea, after the Palm app AppShelf: "a thin, floating, gray bar
that's at the top. left is time. then a compact vertical battery tank. the
right is a catgory toggle. this is all done in compact font." Gray became a
border once the gray was tried: PxOS draws in 1-bit ("we're gonna take
stipple as far as it can be taken"), the stippled bars looked "a little
rough", and the bordered bar with the stippled shadow was chosen ("B2*
looks great").

The Wi-Fi status came next: "what would be an indicator we'd want in the
launcher's top bar and that's the Wi-Fi status". Of a fan after the battery,
a fan beside the category and signal bars, the fan beside the category was
chosen ("yes, this side. and this icon style"). The same round asked for the
bar's contents to be vertically centered, and for the stipple to give way to
"a small full black shadow only on the bottom of the bar"; of 2 px and 3 px,
2 px was chosen ("D2 looks great"). For Wi-Fi off the owner suggested "a
'pie wedge but not bands' motif"; the empty wedge is how it was drawn.

Built 2026-12-25 ([launcher.md](launcher.md#the-launchers-bar)). The
choices the build made, each the session's reading:

- Sizes from the D2 drawing: the bar 36 px tall, the pill 28, the tank's
  body 12 x 20, the fan's bands at radii 6, 11 and 16. The bar is 8 px in
  from the sides, as this page says, where the drawing has 10.
- Am or pm in Glance, the one font smaller than Compact, on the time's
  baseline.
- Joined, the fan fills one band for a weak signal, two for fair, three
  for good and excellent. Joined is the last join's answer, since the
  radio is on only for a scan, a join or a sync.
- The build id, which the title tab showed, is left out but for
  Developer Mode, which shows it in the room after the battery.
- The time moves on at the next refresh, as the tab's did, with no
  refresh each minute of its own.

Tried on the device, it "looks great", with two tweaks, built 2026-12-25:
"let's bold the am/pm" and "let's nix the shadow". Glance has one weight,
so am or pm is drawn twice, 1 px apart (the session's reading of bold).
The bar keeps its border and corners, and the grid its place under it.

## Open

- How a person learns the hold on the home button, with nothing on screen
  saying so.

## The build, in order

Each piece can go on the device on its own.

1. **The title row and the action bar,** with the thin hide key. These
   change every app's screens and need no setting. Built 2026-12-24.
2. **The home button and the floating bar,** with the device bar removed,
   the menu from the title row, the keyboard from a field, and the floating
   bar's Preferences panel. Built 2026-12-25.
3. **The launcher's bar.** Built 2026-12-25
   ([launcher.md](launcher.md#the-launchers-bar)).

Typing to filter in Apps and Preferences follows, and would put its search
on the launcher's bar.
