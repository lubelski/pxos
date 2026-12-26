#include "reader_links.h"

#include <algorithm>
#include <climits>
#include <string>

namespace ui {

void readerLinkBoxes(const book::Chapter& c, const web::PageLinks& links, const ReaderPages& pages, int page,
                     const Font& body, const Font& bold, int indent, int x, int y, int w,
                     std::vector<ReaderLinkBox>& out) {
  out.clear();
  if (links.size() == 0 || page < 0 || page >= pages.pages()) return;
  const uint32_t first = pages.begin(page), last = pages.end(page);
  if (first >= last) return;
  // The links are in the order of their text: the first that ends past the
  // page's first line's start, found by halves.
  const uint32_t pageFrom = pages.lines[first].start;
  size_t lo = 0, hi = links.size();
  while (lo < hi) {
    const size_t mid = (lo + hi) / 2;
    if (links.list[mid].start + links.list[mid].len <= pageFrom) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  std::string text;
  for (uint32_t i = first; i < last; ++i) {
    const ReaderLine& ln = pages.lines[i];
    if (ln.kind == ReaderLineKind::Title || ln.kind == ReaderLineKind::Rule) continue;
    const bool heading = ln.kind == ReaderLineKind::Heading || ln.kind == ReaderLineKind::LongTitle;
    const Font& f = heading ? bold : body;
    const int cx = x + ln.column * pages.columnStep, cw = pages.columns > 1 ? pages.columnW : w;
    int left = cx + ln.x + (ln.kind == ReaderLineKind::Indented ? indent : 0);
    if (ln.kind == ReaderLineKind::LongTitle || ln.kind == ReaderLineKind::Subtitle) {
      text.assign(c.text.data() + ln.start, ln.end - ln.start);
      left = cx + (cw - Surface::textWidth(f, text.c_str())) / 2;
    }
    // Links before this line are done with; those starting past it wait.
    while (lo < links.size() && links.list[lo].start + links.list[lo].len <= ln.start) ++lo;
    for (size_t k = lo; k < links.size() && links.list[k].start < ln.end; ++k) {
      const web::PageLink& l = links.list[k];
      const uint32_t from = std::max(l.start, ln.start), to = std::min(l.start + l.len, ln.end);
      if (from >= to) continue;
      text.assign(c.text.data() + ln.start, from - ln.start);
      const int before = Surface::textWidth(f, text.c_str());
      text.assign(c.text.data() + from, to - from);
      const int width = Surface::textWidth(f, text.c_str());
      if (width <= 0) continue;
      const int top = y + ln.y;
      out.push_back({{left + before, top, width, f.lineHeight}, top + f.ascent + 2, static_cast<uint32_t>(k)});
    }
  }
}

int readerLinkAt(const std::vector<ReaderLinkBox>& boxes, int px, int py, int slop) {
  int best = -1;
  long bestD = LONG_MAX;
  for (const ReaderLinkBox& b : boxes) {
    if (b.box.contains(px, py)) return static_cast<int>(b.link);
    const long dx = px < b.box.x ? b.box.x - px : px >= b.box.right() ? px - b.box.right() + 1 : 0;
    const long dy = py < b.box.y ? b.box.y - py : py >= b.box.bottom() ? py - b.box.bottom() + 1 : 0;
    if (dx > slop || dy > slop) continue;
    const long d = dx * dx + dy * dy;
    if (d < bestD) {
      bestD = d;
      best = static_cast<int>(b.link);
    }
  }
  return best;
}

}  // namespace ui
