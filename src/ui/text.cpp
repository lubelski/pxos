#include "text.h"

namespace ui {

namespace {

// The pen advance of one byte, in 1/64 px. The editor types ASCII; any other
// byte draws nothing (Surface::text decodes UTF-8 and skips glyphs the font
// lacks, so a non-ASCII byte has no width there either).
int advance64(const Font& f, unsigned char c) {
  if (c >= 0x80) return 0;
  const Glyph* g = findGlyph(f, c);
  return g ? g->advance : 0;
}

}  // namespace

int textSpanWidth(const Font& f, const std::string& text, int start, int end) {
  int pen = 0;
  for (int i = start; i < end; ++i) pen += advance64(f, static_cast<unsigned char>(text[static_cast<size_t>(i)]));
  return (pen + 32) / 64;
}

void wrapText(const Font& f, const std::string& text, int width, std::vector<TextLine>& out) {
  out.clear();
  const int n = static_cast<int>(text.size());
  const int limit = width * 64;
  int start = 0;
  while (true) {
    int pen = 0, lastSpace = -1, i = start;
    bool wrapped = false;
    for (; i < n && text[static_cast<size_t>(i)] != '\n'; ++i) {
      const char c = text[static_cast<size_t>(i)];
      if (c == ' ') {
        lastSpace = i;  // a space may hang past the edge
        pen += advance64(f, ' ');
        continue;
      }
      const int a = advance64(f, static_cast<unsigned char>(c));
      if (pen + a > limit && i > start) {
        wrapped = true;
        break;
      }
      pen += a;
    }
    if (!wrapped) {
      out.push_back({start, i});
      if (i >= n) return;
      start = i + 1;  // past the newline
      continue;
    }
    const int end = lastSpace >= start ? lastSpace + 1 : i;
    out.push_back({start, end});
    start = end;
  }
}

int lineOfOffset(const std::vector<TextLine>& lines, int offset) {
  int l = 0;
  for (int i = 0; i < static_cast<int>(lines.size()); ++i)
    if (lines[static_cast<size_t>(i)].start <= offset) l = i;
  return l;
}

int offsetAtX(const Font& f, const std::string& text, const TextLine& line, int x) {
  int pen = 0;
  // A wrapped line's end is the next line's start, so the cursor there
  // belongs to the next line.
  int end = line.end;
  const int n = static_cast<int>(text.size());
  if (end > line.start && end < n && text[static_cast<size_t>(end)] != '\n') --end;
  for (int i = line.start; i < end; ++i) {
    const int a = advance64(f, static_cast<unsigned char>(text[static_cast<size_t>(i)]));
    if (x * 64 < pen + a / 2) return i;
    pen += a;
  }
  return end;
}

}  // namespace ui
