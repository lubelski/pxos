// Preferences' first screen: a search field under the title row (the App
// draws it), then the panels, one row each across the area, under their
// groups' headings. A row is the panel's name and, at its right, its most
// telling value and a mark that it opens (docs/launcher.md, "Preferences'
// first screen"). Search results use the same layout: a heading per panel
// and section, a row per setting. Pure C++.
//
// The panels and their groups are a table (PrefsCatalog), so a panel or a
// group is added with a row, not with code. The layout is worked out from
// the table and the space it has:
//   - a heading per group that has panels, in the table's order of groups,
//     ruled to the right; a group with no panels is not shown;
//   - under it the group's panels, in the table's order, a row each;
//   - a heading's line is 32 px and a row 48 px at Classic's line (the
//     default font's line scales them, line_layout.h), a row at least
//     56 px in every font, above the touch floor; a row's tap target is the
//     whole row, the area's width (short of the scroll bar when it shows).
// A list longer than its window stops at its last whole line, and Up and
// Down (or the scroll bar) turn a page: each page starts with the first
// line the last one did not show whole, or with its heading when that
// would have ended the last one.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <algorithm>

#include "gfx.h"
#include "line_layout.h"

namespace ui {

// One row: a panel's place on the first screen, or a search result.
struct PrefsEntry {
  const char* name;  // "Screen": the row, the panel picker and the title bar
  uint8_t section;   // its group, an index into PrefsCatalog::sections
  uint8_t panel;     // what it opens: App's panel number (a result: its setting)
};

// The groups, in the order they are shown, and the rows in the order each
// group lists them.
struct PrefsCatalog {
  const char* const* sections;
  int sectionCount;
  const PrefsEntry* entries;
  int count;
};

// The entries in the list's order: group by group, the table's order in
// each. The panel picker lists them in this order too.
std::vector<int> prefsIndexOrder(const PrefsCatalog& c);

// At Classic's line.
constexpr int kIndexHeadingH = 32;  // a heading's line
constexpr int kIndexRowH = 48;      // a row
// A row is at least this tall in every font, above the touch floor: the
// first screen is tapped more than anything else in Preferences (owner,
// 2026-12-08, of Compact's 44 px lines: "these guys probably need more
// touch target size").
constexpr int kIndexRowMinH = 56;
constexpr int kIndexFirstGap = 3;  // the first line's top, below the window's top
// Where the rows, the rules and the search field end: this far from the
// area's right edge, the scroll bar's place and 8 px, whether the list pages
// or not, so nothing moves when it starts to (design axiom 3). The form's
// boxes end there too (App::formBox()).
constexpr int kIndexRightGap = 28 + 8;

// One line of the list: a group's heading, or one row.
struct IndexLine {
  bool heading;
  int section;
  int place;  // the row's place in prefsIndexOrder() (-1 for a heading)
};

// The list laid out for one window.
struct PrefsIndexLayout {
  int nameLeft = 24;    // a row's name
  int headingLeft = 16;
  int right = 444;      // where the rules and the rows' marks end
  int cellsRight = 480; // where the rows' tap targets end
  int windowTop = 56, windowBottom = 720;
  LineLayout type;                  // the line it is laid out for
  std::vector<int> order;           // prefsIndexOrder()
  std::vector<IndexLine> lines;
  std::vector<int> pageStarts;      // the first line of each page

  int pages() const { return static_cast<int>(pageStarts.size()); }
  // A line's height: a heading's, or a row's (tapped).
  int headingH() const { return type.px(kIndexHeadingH); }
  int rowH() const { return std::max(type.tapH(kIndexRowH), kIndexRowMinH); }
  // A row's text top, from the row's top: its line in the middle.
  int rowTextTop() const { return (rowH() - type.line) / 2; }
  int height(const IndexLine& l) const { return l.heading ? headingH() : rowH(); }
  int firstGap() const { return type.px(kIndexFirstGap); }
  // The lines page `page` shows: [first, end).
  int pageEnd(int page) const;
  // The page that shows line `line`.
  int pageOfLine(int line) const;
  // Line `line`'s top on its page.
  int lineTop(int line) const;
  // The line of the row for entry `entry` (an index into the catalog's
  // entries), or -1.
  int lineOfEntry(int entry) const;
  // Line `line`'s tap target: the whole row.
  Rect rowRect(int line) const;
  // The entry (an index into the catalog's entries) under (x, y) on
  // `page`, or -1.
  int entryAt(int page, int x, int y) const;
};

// The list in an area `areaW` wide whose window runs from `windowTop` to
// `windowBottom`, laid out for `type` (the default font's line).
PrefsIndexLayout layoutPrefsIndex(const PrefsCatalog& c, int areaW, int windowTop, int windowBottom,
                                  const LineLayout& type = kClassicLayout);

// Draws page `page` of the list in the area's coordinates: headings in
// Bold with their rules, each row's name in Standard (docs/fonts.md) and
// its value, `values[i]` for entry i (none when `values` is null or the
// value is empty), at its right before the mark that it opens
// (chrome::opensRow()).
void drawPrefsIndex(Surface& s, const PrefsCatalog& c, const PrefsIndexLayout& l, int page,
                    const std::string* values = nullptr);

// Whether `query` (lower case, at least one character) starts a word of
// `text`, ignoring case: at its start, or after a character that is not a
// letter or a digit. "sleep" is found in "Auto-sleep" and in "Sleep
// screen"; "eep" is not. Search matches a setting's name and its other
// words this way (App, kPrefsSearch).
bool prefsWordStarts(const char* text, const std::string& query);

}  // namespace ui
