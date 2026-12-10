// Preferences' index: the screen Preferences opens on, listing its panels
// under section headings, names only, the way the Palm TX listed its
// preferences (Figma page "Prefs index", rows R2-1 and R2-2). Pure C++.
//
// The panels and their sections are a table (PrefsCatalog), so a panel or
// a section is added with a row, not with code. The layout is worked out
// from the table and the space it has:
//   - a heading per section that has panels, in the table's order of
//     sections, ruled to the right edge; a section with no panels is not
//     shown;
//   - under it the section's names, alphabetical, filling each line left to
//     right: two to a line upright, three turned (the columns close up
//     beside the keyboard strip, so no name changes line);
//   - a heading's line is 32 px, a line of names 48 px, at Classic's line
//     (the default font's line scales them, line_layout.h, and a line of
//     names keeps the touch floor); each name's tap target is its whole
//     cell, the column's width and the line's height, the outer columns
//     reaching the area's edges (or the scroll bar).
//     The owner, trying the first version (40 px lines) on the device:
//     "just make the touch targets a little bigger and the font a little
//     bolder" (2026-11-30).
// A list longer than its window stops at its last whole line, and Up and
// Down (or the scroll bar) turn a page: each page starts with the first
// line the last one did not show whole, or with its heading when that
// would have ended the last one.
#pragma once

#include <cstdint>
#include <vector>

#include <algorithm>

#include "gfx.h"
#include "line_layout.h"

namespace ui {

// One panel's place in the index.
struct PrefsEntry {
  const char* name;  // "General": the index, the panel picker and the title bar
  uint8_t section;   // its section, an index into PrefsCatalog::sections
  uint8_t panel;     // the panel it opens (App's panel number)
};

// The index's sections, in the order they are shown, and its panels in any
// order (the index sorts each section's names).
struct PrefsCatalog {
  const char* const* sections;
  int sectionCount;
  const PrefsEntry* entries;
  int count;
};

// The entries in the index's order: section by section, alphabetical in
// each. The panel picker lists them in this order too.
std::vector<int> prefsIndexOrder(const PrefsCatalog& c);

// At Classic's line.
constexpr int kIndexHeadingH = 32;   // a heading's line
constexpr int kIndexNamesH = 48;     // a line of names
// A line of names is at least this tall in every font, above the touch
// floor: the index is tapped more than anything else in Preferences
// (owner, 2026-12-08, of Compact's 44 px lines: "these guys probably need
// more touch target size").
constexpr int kIndexNamesMinH = 56;
constexpr int kIndexFirstGap = 3;    // the first line's top, below the window's top

// One line of the index: a section's heading, or up to a line's worth of
// its names.
struct IndexLine {
  bool heading;
  int section;
  int first;  // the place in prefsIndexOrder() of the line's first name
  int count;  // names on the line (0 for a heading)
};

// The index laid out for one window.
struct PrefsIndexLayout {
  int cols = 2;         // names to a line
  int pitch = 232;      // one column's width
  int nameLeft = 24;    // the first column's names
  int headingLeft = 16;
  int ruleRight = 464;  // where the headings' rules end
  int cellsRight = 480; // where the last column's tap targets end
  int windowTop = 56, windowBottom = 720;
  LineLayout type;                  // the line it is laid out for
  std::vector<int> order;           // prefsIndexOrder()
  std::vector<IndexLine> lines;
  std::vector<int> pageStarts;      // the first line of each page

  int pages() const { return static_cast<int>(pageStarts.size()); }
  // A line's height: a heading's, or a line of names' (tapped).
  int headingH() const { return type.px(kIndexHeadingH); }
  int namesH() const { return std::max(type.tapH(kIndexNamesH), kIndexNamesMinH); }
  // What a line of names adds above its text, shared above and below.
  int namesPad() const { return (namesH() - type.px(kIndexNamesH)) / 2; }
  int height(const IndexLine& l) const { return l.heading ? headingH() : namesH(); }
  int firstGap() const { return type.px(kIndexFirstGap); }
  // The lines page `page` shows: [first, end).
  int pageEnd(int page) const;
  // The page that shows line `line`.
  int pageOfLine(int line) const;
  // Line `line`'s top on its page.
  int lineTop(int line) const;
  // The tap target of the name at `slot` (0 to count - 1) on line `line`.
  Rect nameRect(int line, int slot) const;
  // The entry (an index into the catalog's entries) under (x, y) on
  // `page`, or -1.
  int entryAt(int page, int x, int y) const;
};

// The index in an area `areaW` wide whose window runs from `windowTop` to
// `windowBottom`, with `cols` names to a line (2 upright, 3 turned), laid
// out for `type` (the default font's line). The rules end 16 px from the
// area's right edge, or 32 px when the list pages and the scroll bar is
// drawn there.
PrefsIndexLayout layoutPrefsIndex(const PrefsCatalog& c, int areaW, int cols, int windowTop, int windowBottom,
                                  const LineLayout& type = kClassicLayout);

// Draws page `page` of the index in the area's coordinates: headings in
// Bold with their rules, names in Standard (docs/fonts.md), a name too
// long for its column cut with an ellipsis.
void drawPrefsIndex(Surface& s, const PrefsCatalog& c, const PrefsIndexLayout& l, int page);

}  // namespace ui
