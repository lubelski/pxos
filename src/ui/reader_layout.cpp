#include "reader_layout.h"

#include <algorithm>
#include <cstring>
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

const ReaderPicture* ReaderPages::pictureOf(uint32_t line) const {
  const auto it = std::lower_bound(pictures.begin(), pictures.end(), line,
                                   [](const ReaderPicture& p, uint32_t l) { return p.line < l; });
  return it != pictures.end() && it->line == line ? &*it : nullptr;
}

void layoutChapter(const book::Chapter& c, const ReaderType& t, int fullWidth, int height, ReaderPages& out,
                   int columns, int gutter) {
  out.lines.clear();
  out.pictures.clear();
  out.firstLine.clear();
  out.firstLine.push_back(0);
  const int pitch = t.line > 0 ? t.line : 1;
  const int half = pitch / 2;
  columns = std::clamp(columns, 1, 255);
  gutter = columns > 1 ? std::max(gutter, 0) : 0;
  // Each column is set as a page this wide.
  const int width = columns == 1 ? fullWidth : std::max((fullWidth - gutter * (columns - 1)) / columns, pitch);
  out.columns = columns;
  out.columnW = width;
  out.columnStep = width + gutter;
  int y = 0;
  int column = 0;
  bool pageEmpty = true;  // the column, in columns
  // The next column, or the next page's first.
  auto newPage = [&]() {
    if (++column >= columns) {
      out.firstLine.push_back(static_cast<uint32_t>(out.lines.size()));
      column = 0;
    }
    y = 0;
    pageEmpty = true;
  };
  std::string text;
  std::vector<TextLine> wrapped;
  // One of a block's lines, `h` px tall.
  int inset = 0;  // the block's lines' x
  auto put = [&](const book::Block& b, const TextLine& l, ReaderLineKind kind, int h) {
    if (!pageEmpty && y + h > height) newPage();
    int end = l.end;
    while (end > l.start && (text[static_cast<size_t>(end - 1)] == ' ' || text[static_cast<size_t>(end - 1)] == '\n'))
      --end;
    ReaderLine line;
    line.start = b.start + static_cast<uint32_t>(l.start);
    line.end = b.start + static_cast<uint32_t>(end);
    line.y = static_cast<uint16_t>(y);
    line.x = static_cast<uint16_t>(inset);
    line.kind = kind;
    line.column = static_cast<uint8_t>(column);
    out.lines.push_back(line);
    y += h;
    pageEmpty = false;
  };
  // The chapter's heading, and the one after it.
  size_t first = 0;
  bool opened = false;  // and nothing under them yet
  if (!c.blocks.empty() && c.blocks[0].kind == book::BlockKind::Heading) {
    y = std::min(t.lead * pitch, height / 4);
    text.assign(c.text.data() + c.blocks[0].start, c.blocks[0].len);
    wrapText(*t.bold, text, width / 2, wrapped);
    // A word too wide for the line is broken where it stops fitting, with no
    // space at the break.
    bool twice = wrapped.size() <= 2;
    for (size_t i = 0; i + 1 < wrapped.size(); ++i)
      if (wrapped[i + 1].start == wrapped[i].end && text[static_cast<size_t>(wrapped[i].end - 1)] != ' ') twice = false;
    if (!twice) wrapText(*t.bold, text, width, wrapped);
    const int em = t.body->lineHeight;
    for (const TextLine& l : wrapped)
      put(c.blocks[0], l, twice ? ReaderLineKind::Title : ReaderLineKind::LongTitle,
          twice ? 2 * t.bold->lineHeight : pitch);
    y += em * 3 / 11;
    first = 1;
    if (first < c.blocks.size() && c.blocks[first].kind == book::BlockKind::Heading) {
      text.assign(c.text.data() + c.blocks[first].start, c.blocks[first].len);
      wrapText(*t.body, text, width, wrapped);
      for (const TextLine& l : wrapped) put(c.blocks[first], l, ReaderLineKind::Subtitle, pitch);
      ++first;
    }
    y += em * 7 / 11;
    if (y + kReaderRuleH <= height) {
      const book::Block& b = c.blocks[first - 1];
      ReaderLine rule;
      rule.start = rule.end = b.start + b.len;
      rule.y = static_cast<uint16_t>(y);
      rule.kind = ReaderLineKind::Rule;
      rule.column = static_cast<uint8_t>(column);
      out.lines.push_back(rule);
    }
    y += 2 * pitch;
    opened = true;
  }
  // The pictures before `first` (none: those blocks are headings), then
  // each Picture block's, in order.
  size_t pictureAt = 0;
  // A chapter of one picture and nothing else fills its page.
  const bool plate = c.blocks.size() == 1 && c.blocks[0].kind == book::BlockKind::Picture && !c.pictures.empty() &&
                     c.pictures[0].shown();
  for (size_t bi = first; bi < c.blocks.size(); ++bi) {
    const book::Block& b = c.blocks[bi];
    if (b.kind == book::BlockKind::Picture) {
      const size_t k = pictureAt++;
      const book::Picture* pic = k < c.pictures.size() && k <= 0xFFFF ? &c.pictures[k] : nullptr;
      const int depth = std::min<int>(b.quote, kReaderMaxQuote);
      inset = depth * pitch;
      const int room = std::max(width - 2 * inset, 1);
      if (!pic || !pic->shown()) {
        // Its alt text, centered, as a paragraph is spaced; none, nothing.
        if (b.len == std::strlen(book::kNoAltText) &&
            std::memcmp(c.text.data() + b.start, book::kNoAltText, b.len) == 0)
          continue;
        text.assign(c.text.data() + b.start, b.len);
        wrapText(*t.body, text, room, wrapped);
        int gap = pageEmpty || opened ? 0 : half;
        opened = false;
        if (!pageEmpty && y + gap + pitch > height) {
          newPage();
          gap = 0;
        }
        y += gap;
        const int keep = inset;
        inset = 0;
        for (const TextLine& l : wrapped) put(b, l, ReaderLineKind::Subtitle, pitch);
        inset = keep;
        y += half;
        continue;
      }
      // Its own size, smaller to fit the column and the page; or, alone
      // in its chapter, as large as they hold.
      const int64_t iw = pic->width, ih = pic->height;
      int w = 0, h = 0;
      if (plate || iw > room || ih > height) {
        if (iw * height > ih * room) {
          w = room;
          h = static_cast<int>(ih * room / iw);
        } else {
          h = height;
          w = static_cast<int>(iw * height / ih);
        }
      } else {
        w = static_cast<int>(iw);
        h = static_cast<int>(ih);
      }
      w = std::clamp(w, 1, room);
      h = std::clamp(h, 1, std::max(height, 1));
      int gap = pageEmpty || opened ? 0 : half;
      opened = false;
      if (!pageEmpty && y + gap + h > height) {
        newPage();
        gap = 0;
      }
      y += gap;
      if (plate) y = (height - h) / 2;
      ReaderLine line;
      line.start = b.start;
      line.end = b.start + b.len;
      line.y = static_cast<uint16_t>(y);
      line.x = static_cast<uint16_t>(inset + (room - w) / 2);
      line.kind = ReaderLineKind::Picture;
      line.column = static_cast<uint8_t>(column);
      ReaderPicture box;
      box.line = static_cast<uint32_t>(out.lines.size());
      box.picture = static_cast<uint16_t>(k);
      box.w = static_cast<uint16_t>(w);
      box.h = static_cast<uint16_t>(h);
      out.lines.push_back(line);
      out.pictures.push_back(box);
      y += h + half;
      pageEmpty = false;
      continue;
    }
    const bool heading = b.kind == book::BlockKind::Heading;
    const Font& f = heading ? *t.bold : *t.body;
    text.assign(c.text.data() + b.start, b.len);
    const book::BlockKind above = bi > 0 ? c.blocks[bi - 1].kind : book::BlockKind::Heading;
    const int depth = std::min<int>(b.quote, kReaderMaxQuote);
    // Into or out of a quote, as after a heading: a gap, and no indent.
    const bool edge = bi > 0 && std::min<int>(c.blocks[bi - 1].quote, kReaderMaxQuote) != depth;
    inset = depth * pitch;
    const int w = std::max(width - 2 * inset, pitch);
    const bool indented =
        t.indent > 0 && b.kind == book::BlockKind::Paragraph && above != book::BlockKind::Heading && !edge;
    wrapText(f, text, indented ? w - t.indent : w, wrapped);
    if (indented && wrapped.size() > 1) {
      // The lines after the first are the column's whole width.
      const int rest = wrapped[1].start;
      const TextLine first = wrapped[0];
      wrapText(f, text.substr(static_cast<size_t>(rest)), w, wrapped);
      for (TextLine& l : wrapped) l.start += rest, l.end += rest;
      wrapped.insert(wrapped.begin(), first);
    }
    const int n = static_cast<int>(wrapped.size());
    const int between = t.indent > 0 && above != book::BlockKind::Heading && !edge ? 0 : half;
    int gap = pageEmpty || opened ? 0 : heading ? pitch : between;
    opened = false;
    // A heading with the first line after it, or on the next page; any
    // other block needs room for its first line.
    const int need = heading ? gap + n * pitch + (bi + 1 < c.blocks.size() ? half + pitch : 0) : gap + pitch;
    if (!pageEmpty && y + need > height) {
      newPage();
      gap = 0;
    }
    y += gap;
    for (size_t i = 0; i < wrapped.size(); ++i)
      put(b, wrapped[i],
          heading                 ? ReaderLineKind::Heading
          : indented && i == 0 ? ReaderLineKind::Indented
                                  : ReaderLineKind::Text,
          pitch);
  }
}

}  // namespace ui
