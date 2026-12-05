#include "reader_layout.h"

#include <string>
#include <vector>

#include "text.h"

namespace ui {

uint32_t ReaderPages::pageStart(int p) const {
  if (p < 0 || p >= pages()) return 0;
  const uint32_t first = firstLine[static_cast<size_t>(p)];
  return first < lines.size() ? lines[first].start : 0;
}

int ReaderPages::pageOf(uint32_t offset) const {
  int lo = 0, hi = pages() - 1;
  while (lo < hi) {
    const int mid = (lo + hi + 1) / 2;
    if (pageStart(mid) <= offset) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return lo < 0 ? 0 : lo;
}

void layoutChapter(const book::Chapter& c, const ReaderType& t, int width, int height, ReaderPages& out) {
  out.lines.clear();
  out.firstLine.clear();
  out.firstLine.push_back(0);
  const int pitch = t.line > 0 ? t.line : 1;
  const int half = pitch / 2;
  int y = 0;
  bool pageEmpty = true;
  auto newPage = [&]() {
    out.firstLine.push_back(static_cast<uint32_t>(out.lines.size()));
    y = 0;
    pageEmpty = true;
  };
  std::string text;
  std::vector<TextLine> wrapped;
  for (size_t bi = 0; bi < c.blocks.size(); ++bi) {
    const book::Block& b = c.blocks[bi];
    const bool heading = b.kind == book::BlockKind::Heading;
    const Font& f = heading ? *t.bold : *t.body;
    text.assign(c.text.data() + b.start, b.len);
    wrapText(f, text, width, wrapped);
    const int n = static_cast<int>(wrapped.size());
    int gap = pageEmpty ? 0 : heading ? pitch : half;
    // A heading with the first line after it, or on the next page; any
    // other block needs room for its first line.
    const int need = heading ? gap + n * pitch + (bi + 1 < c.blocks.size() ? half + pitch : 0) : gap + pitch;
    if (!pageEmpty && y + need > height) {
      newPage();
      gap = 0;
    }
    y += gap;
    for (const TextLine& l : wrapped) {
      if (!pageEmpty && y + pitch > height) newPage();
      int end = l.end;
      while (end > l.start && (text[static_cast<size_t>(end - 1)] == ' ' || text[static_cast<size_t>(end - 1)] == '\n'))
        --end;
      ReaderLine line;
      line.start = b.start + static_cast<uint32_t>(l.start);
      line.end = b.start + static_cast<uint32_t>(end);
      line.y = static_cast<uint16_t>(y);
      line.bold = heading;
      out.lines.push_back(line);
      y += pitch;
      pageEmpty = false;
    }
  }
}

}  // namespace ui
