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
