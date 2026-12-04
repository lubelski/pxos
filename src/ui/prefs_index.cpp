#include "prefs_index.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "fonts.h"

namespace ui {

namespace {

// Alphabetical, ignoring case.
bool nameBefore(const char* a, const char* b) {
  for (;; ++a, ++b) {
    const int ca = std::tolower(static_cast<unsigned char>(*a)), cb = std::tolower(static_cast<unsigned char>(*b));
    if (ca != cb || !ca) return ca < cb;
  }
}

// From the line's top, at Classic's line: the heading's text, its rule, and
// a name's text.
constexpr int kHeadingTextTop = 5, kRuleTop = 16, kRuleH = 2, kNameTextTop = 10;
// The names' type: one step bolder than the design's Regular, after the
// owner tried it on the device ("the font a little bolder", 2026-11-30).
const Font& nameFont() { return fonts::kStandard; }
constexpr int kRuleGap = 12;  // from the heading's text to its rule
constexpr int kNameTargetInset = 8;  // a name's target starts this far left of its text
constexpr int kNameGap = 12;         // at least this between a name and the next column's

// `text`, cut with an ellipsis to fit `width`.
std::string fitted(const Font& f, const char* text, int width) {
  std::string line = text;
  if (Surface::textWidth(f, line.c_str()) <= width) return line;
  while (!line.empty() && Surface::textWidth(f, (line + "…").c_str()) > width) line.pop_back();
  while (!line.empty() && line.back() == ' ') line.pop_back();
  return line + "…";
}

}  // namespace

std::vector<int> prefsIndexOrder(const PrefsCatalog& c) {
  std::vector<int> order;
  for (int sec = 0; sec < c.sectionCount; ++sec) {
    const size_t from = order.size();
    for (int i = 0; i < c.count; ++i)
      if (c.entries[i].section == sec) order.push_back(i);
    std::stable_sort(order.begin() + static_cast<long>(from), order.end(),
                     [&](int a, int b) { return nameBefore(c.entries[a].name, c.entries[b].name); });
  }
  return order;
}

int PrefsIndexLayout::pageEnd(int page) const {
  return page + 1 < pages() ? pageStarts[static_cast<size_t>(page + 1)] : static_cast<int>(lines.size());
}

int PrefsIndexLayout::pageOfLine(int line) const {
  int p = 0;
  while (p + 1 < pages() && pageStarts[static_cast<size_t>(p + 1)] <= line) ++p;
  return p;
}

int PrefsIndexLayout::lineTop(int line) const {
  int y = windowTop + firstGap();
  for (int i = pageStarts[static_cast<size_t>(pageOfLine(line))]; i < line; ++i) y += height(lines[static_cast<size_t>(i)]);
  return y;
}

Rect PrefsIndexLayout::nameRect(int line, int slot) const {
  // The whole cell: the column's width and the line's height, the first
  // column from the area's left edge and the last to its right edge, or
  // to the scroll bar.
  const int x0 = slot == 0 ? 0 : nameLeft - kNameTargetInset + slot * pitch;
  const int x1 = slot == cols - 1 ? cellsRight : nameLeft - kNameTargetInset + (slot + 1) * pitch;
  return {x0, lineTop(line), x1 - x0, namesH()};
}

int PrefsIndexLayout::entryAt(int page, int x, int y) const {
  if (page < 0 || page >= pages()) return -1;
  for (int i = pageStarts[static_cast<size_t>(page)]; i < pageEnd(page); ++i) {
    const IndexLine& l = lines[static_cast<size_t>(i)];
    for (int k = 0; k < l.count; ++k)
      if (nameRect(i, k).contains(x, y)) return order[static_cast<size_t>(l.first + k)];
  }
  return -1;
}

PrefsIndexLayout layoutPrefsIndex(const PrefsCatalog& c, int areaW, int cols, int windowTop, int windowBottom,
                                  const LineLayout& type) {
  PrefsIndexLayout l;
  l.type = type;
  l.cols = std::max(1, cols);
  // Full width, 232 px columns from 24 px in (upright 480, turned 720);
  // narrower beside the keyboard strip, the names then in line with the
  // headings, 12 px in.
  l.pitch = std::min(232, (areaW - 12) / l.cols);
  const bool full = l.pitch == 232;
  l.nameLeft = full ? 24 : 12;
  l.headingLeft = full ? 16 : 12;
  l.windowTop = windowTop;
  l.windowBottom = windowBottom;
  l.order = prefsIndexOrder(c);
  for (size_t i = 0; i < l.order.size();) {
    const int sec = c.entries[l.order[i]].section;
    l.lines.push_back({true, sec, static_cast<int>(i), 0});
    size_t end = i;
    while (end < l.order.size() && c.entries[l.order[end]].section == sec) ++end;
    for (size_t k = i; k < end; k += static_cast<size_t>(l.cols))
      l.lines.push_back({false, sec, static_cast<int>(k), static_cast<int>(std::min(end - k, static_cast<size_t>(l.cols)))});
    i = end;
  }
  // Pages: as many whole lines as fit from the window's top, at least one.
  // A heading that would end a page starts the next one with its names.
  l.pageStarts.push_back(0);
  int y = windowTop + l.firstGap();
  for (size_t i = 0; i < l.lines.size(); ++i) {
    const int h = l.height(l.lines[i]);
    if (y + h > windowBottom && static_cast<int>(i) > l.pageStarts.back()) {
      int start = static_cast<int>(i);
      if (l.lines[i - 1].heading && start - 1 > l.pageStarts.back()) --start;
      l.pageStarts.push_back(start);
      y = windowTop + l.firstGap();
      for (int k = start; k < static_cast<int>(i); ++k) y += l.height(l.lines[static_cast<size_t>(k)]);
    }
    y += h;
  }
  l.ruleRight = areaW - (l.pages() > 1 ? 32 : 16);
  l.cellsRight = areaW - (l.pages() > 1 ? 28 : 0);
  return l;
}

void drawPrefsIndex(Surface& s, const PrefsCatalog& c, const PrefsIndexLayout& l, int page) {
  if (page < 0 || page >= l.pages()) return;
  for (int i = l.pageStarts[static_cast<size_t>(page)]; i < l.pageEnd(page); ++i) {
    const IndexLine& line = l.lines[static_cast<size_t>(i)];
    const int top = l.lineTop(i);
    if (line.heading) {
      const char* h = c.sections[line.section];
      const int right = s.text(fonts::kBold, l.headingLeft, top + l.type.px(kHeadingTextTop), h, kBlack);
      const int x = right + kRuleGap;
      if (x < l.ruleRight) s.fill({x, top + l.type.px(kRuleTop), l.ruleRight - x, kRuleH}, kBlack);
      continue;
    }
    for (int k = 0; k < line.count; ++k) {
      const PrefsEntry& e = c.entries[l.order[static_cast<size_t>(line.first + k)]];
      const std::string name = fitted(nameFont(), e.name, l.pitch - kNameGap);
      s.text(nameFont(), l.nameLeft + k * l.pitch, top + l.type.px(kNameTextTop) + l.type.tapPad(kIndexNamesH), name.c_str(),
             kBlack);
    }
  }
}

}  // namespace ui
