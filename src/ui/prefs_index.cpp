#include "prefs_index.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "chrome.h"
#include "fonts.h"

namespace ui {

namespace {

// From the line's top, at Classic's line: the heading's text and its rule.
constexpr int kHeadingTextTop = 5, kRuleTop = 16, kRuleH = 2;
constexpr int kRuleGap = 12;  // from the heading's text to its rule

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || (c & 0x80) != 0; }

}  // namespace

std::vector<int> prefsIndexOrder(const PrefsCatalog& c) {
  std::vector<int> order;
  for (int sec = 0; sec < c.sectionCount; ++sec)
    for (int i = 0; i < c.count; ++i)
      if (c.entries[i].section == sec) order.push_back(i);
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

int PrefsIndexLayout::lineOfEntry(int entry) const {
  for (size_t i = 0; i < lines.size(); ++i)
    if (!lines[i].heading && order[static_cast<size_t>(lines[i].place)] == entry) return static_cast<int>(i);
  return -1;
}

Rect PrefsIndexLayout::rowRect(int line) const { return {0, lineTop(line), cellsRight, rowH()}; }

int PrefsIndexLayout::entryAt(int page, int x, int y) const {
  if (page < 0 || page >= pages()) return -1;
  for (int i = pageStarts[static_cast<size_t>(page)]; i < pageEnd(page); ++i) {
    const IndexLine& l = lines[static_cast<size_t>(i)];
    if (!l.heading && rowRect(i).contains(x, y)) return order[static_cast<size_t>(l.place)];
  }
  return -1;
}

PrefsIndexLayout layoutPrefsIndex(const PrefsCatalog& c, int areaW, int windowTop, int windowBottom,
                                  const LineLayout& type) {
  PrefsIndexLayout l;
  l.type = type;
  l.windowTop = windowTop;
  l.windowBottom = windowBottom;
  l.right = areaW - kIndexRightGap;
  l.order = prefsIndexOrder(c);
  for (size_t i = 0; i < l.order.size();) {
    const int sec = c.entries[l.order[i]].section;
    l.lines.push_back({true, sec, -1});
    for (; i < l.order.size() && c.entries[l.order[i]].section == sec; ++i)
      l.lines.push_back({false, sec, static_cast<int>(i)});
  }
  // Pages: as many whole lines as fit from the window's top, at least one.
  // A heading that would end a page starts the next one with its rows.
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
  l.cellsRight = areaW - (l.pages() > 1 ? 28 : 0);
  return l;
}

void drawPrefsIndex(Surface& s, const PrefsCatalog& c, const PrefsIndexLayout& l, int page, const std::string* values) {
  if (page < 0 || page >= l.pages()) return;
  for (int i = l.pageStarts[static_cast<size_t>(page)]; i < l.pageEnd(page); ++i) {
    const IndexLine& line = l.lines[static_cast<size_t>(i)];
    const int top = l.lineTop(i);
    if (line.heading) {
      const char* h = c.sections[line.section];
      const int right = s.text(fonts::kBold, l.headingLeft, top + l.type.px(kHeadingTextTop), h, kBlack);
      const int x = right + kRuleGap;
      if (x < l.right) s.fill({x, top + l.type.px(kRuleTop), l.right - x, kRuleH}, kBlack);
      continue;
    }
    const int e = l.order[static_cast<size_t>(line.place)];
    const char* value = values ? values[e].c_str() : "";
    chrome::opensRow(s, l.nameLeft, l.right, top + l.rowTextTop(), fonts::kStandard, c.entries[e].name, value);
  }
}

bool prefsWordStarts(const char* text, const std::string& query) {
  if (query.empty()) return false;
  for (const char* p = text; *p; ++p) {
    if (p != text && wordChar(p[-1])) continue;
    size_t k = 0;
    while (k < query.size() && p[k] && lower(p[k]) == query[k]) ++k;
    if (k == query.size()) return true;
  }
  return false;
}

}  // namespace ui
