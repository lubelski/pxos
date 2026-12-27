# Design notes for every screen

Leans that hold across PxOS's screens, as the owner has stated them. They
are leans, not rules: a screen that has a reason to depart says why.

## The title row's upper right is for getting around

The right end of the title row is for navigation: where a list is filtered
to (Memos', Tasks' and the launcher's category picker), Datebook's previous
and next, a panel's or a page's name, a book's place in its chapter. It is
not for a setting whose effect reaches beyond the screen, such as the device
bar's layout. The owner, 2026-12-07, choosing push buttons for the bar's
layout over a picker in the title row: "I want to mostly use the upper
right for... nav-ish things. not effectful/stateful things that matter
elsewhere."

## An empty screen says so in the middle

Where a list or a screen has nothing to show, a message sits in the middle
of the empty space. What is missing comes first, in Bold ("No books"). If
there is something to do about it, a line or two in Standard says what ("Put
.epub files in the folder pxos/books on the card."). `chrome::emptyState()`
draws it, and Files was the first to have it.

A screen keeps its own answer where this one does not fit. Datebook's empty
hours are places to write, and a message over them would be in the way. The
owner, 2026-12-10: "let's make centered empty state a general policy. not
iron clad if the design doesn't mesh with it, but a good default".

## Dialogs stand in one place, and their action is on the right

Every dialog and alert is as wide as the screen less a margin, its top at
the same place in the upper half, and a taller one grows downward. Its
default action is the rightmost button, filled; the others are outlined
to its left. Its frame is square with a small solid shadow, its title on
paper at the left over a rule, and a rule over its buttons. The owner,
2026-12-27, of how dialogs looked until then: "they often appear too small
in width and low on the screen", and of the mockups: "right aligned,
primary action on right", "probably simpler smaller black shadow. and no
round rects". A dialog that needs more room moves up only as far as it
must, and one with a text field stands where it would without the
keyboard, above it. [layout.md](layout.md#dialogs) has the numbers.
