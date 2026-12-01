// Wrapping a text into lines, and finding a byte offset from a point and
// back, for the memo editor. Text is UTF-8: a character the font lacks is
// measured as Surface::text draws it (its fallback glyph). Pure C++.
#pragma once

#include <string>
#include <vector>

#include "font.h"

namespace ui {

// One line of wrapped text: bytes [start, end) of the text. A line broken
// by a newline ends before it. A line wrapped at a space keeps the space
// (it hangs past the edge, drawn as nothing), and the next line starts after
// it.
struct TextLine {
  int start, end;
};

// Wraps `text` to `width` pixels in `font`: at each newline, else after the
// last space that lets the line fit. A word wider than the line is broken
// where it stops fitting. There is always at least one line, and a text
// ending in a newline ends with an empty line.
void wrapText(const Font& font, const std::string& text, int width, std::vector<TextLine>& out);

// The width of bytes [start, end) of `text`, as Surface::text draws them.
int textSpanWidth(const Font& font, const std::string& text, int start, int end);

// The line holding a cursor at byte `offset`: the last line starting at or
// before it.
int lineOfOffset(const std::vector<TextLine>& lines, int offset);

// The cursor offset in `line` nearest to x pixels from the line's left,
// always at the start of a character (UTF-8).
int offsetAtX(const Font& font, const std::string& text, const TextLine& line, int x);

// The start of the character before byte `offset` (UTF-8), where Delete
// takes the cursor: offset - 1 for ASCII, 0 at the text's start.
int charStartBefore(const std::string& text, int offset);

}  // namespace ui
