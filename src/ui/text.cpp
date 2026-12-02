#include "text.h"

namespace ui {

namespace {

bool continuation(unsigned char c) { return (c & 0xC0) == 0x80; }

// The character starting at byte i (UTF-8). Malformed bytes decode as '?'.
uint32_t codepointAt(const std::string& text, int i) {
  const auto c = static_cast<unsigned char>(text[static_cast<size_t>(i)]);
  uint32_t cp = c;
  int extra = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
  if (extra < 0) {
    cp = '?';
  } else if (extra > 0) {
    cp = c & (0x3F >> extra);
    for (int k = 1; k <= extra; ++k) {
      const size_t j = static_cast<size_t>(i + k);
      if (j >= text.size() || !continuation(static_cast<unsigned char>(text[j]))) {
        cp = '?';
        break;
      }
      cp = (cp << 6) | (static_cast<unsigned char>(text[j]) & 0x3F);
    }
  }
  return cp;
}

// The pen advance of the byte at i, in 1/64 px, as Surface::text draws the
// text: a character's whole advance on its first byte, nothing on the rest
// of a UTF-8 sequence. A character the font lacks advances as its fallback,
// the empty box. A character after the first of a span (from byte `start`)
// is kerned against the one before it, for a font with kerning pairs.
int advance64(const Font& f, const std::string& text, int i, int start) {
  if (continuation(static_cast<unsigned char>(text[static_cast<size_t>(i)]))) return 0;
  const uint32_t cp = codepointAt(text, i);
  const Glyph* g = drawnGlyph(f, cp);
  int a = g ? g->advance : 0;
  if (f.kernCount && i > start) a += kerning(f, codepointAt(text, charStartBefore(text, i)), cp) * 64;
  return a;
}

}  // namespace

int charStartBefore(const std::string& text, int offset) {
  if (offset <= 0) return 0;
  int i = offset - 1;
  while (i > 0 && continuation(static_cast<unsigned char>(text[static_cast<size_t>(i)]))) --i;
  return i;
}

int textSpanWidth(const Font& f, const std::string& text, int start, int end) {
  int pen = 0;
  for (int i = start; i < end; ++i) pen += advance64(f, text, i, start);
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
        pen += advance64(f, text, i, start);
        continue;
      }
      const int a = advance64(f, text, i, start);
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
  if (end > line.start && end < n && text[static_cast<size_t>(end)] != '\n') end = charStartBefore(text, end);
  for (int i = line.start; i < end; ++i) {
    if (continuation(static_cast<unsigned char>(text[static_cast<size_t>(i)]))) continue;
    const int a = advance64(f, text, i, line.start);
    if (x * 64 < pen + a / 2) return i;
    pen += a;
  }
  return end;
}

}  // namespace ui
