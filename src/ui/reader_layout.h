// The Reader's page layout (docs/reader.md): a chapter's blocks
// (book/epub.h) set into pages for the area and the font. Barebones on
// purpose: the font's Standard for text, its Bold for headings, and
// nothing a typesetter would add (no hyphens, no justification, no
// widows kept). Pure C++.
//
// The rules, all here:
//   - Lines are the font's line apart (LineLayout::line, 33 px at Classic,
//     22 at Compact): the font's own line, which already holds its
//     leading.
//   - Words wrap at spaces; a word wider than the line breaks where it
//     stops fitting (wrapText, text.h). A line break in the book is kept.
//   - Paragraphs and list items are half a line apart, with no indent; or
//     with ReaderType::indent no gap, and a paragraph's first line in by
//     that, but for the first in the chapter or after a heading.
//   - A heading has a whole line above it and half a line below, and goes
//     to the next page rather than end one: it needs room for itself and
//     the first line after it.
//   - A block quote's blocks are set in by a line's pitch from each side,
//     two pitches for a quote in a quote and no further, with half a line
//     above and below the quote even when paragraphs are Indented, and no
//     indent on its first paragraph or the one after it.
//   - Space above a block is dropped at a page's (or a column's) top.
//   - In columns, a page is that many columns side by side, a gutter
//     apart, each set as a page of its own width is: text runs down the
//     first, then the next, and a page turn moves on by all of them. A
//     chapter's opening is in its first column, at that column's width.
//   - A picture (docs/reader.md#pictures-in-the-text) is a block of its
//     own, placed as CrossPoint Reader places one: its own size, made
//     smaller (never larger) to fit the column's width, set in as a
//     quote's lines are, and the page's height; centered; half a line above
//     and below; and on the next page (or column) when it does not fit
//     what is left of this one. A chapter that is one picture and nothing
//     else (a cover page, a plate) has it as large as the page (the
//     column) holds, centered both ways. A picture that cannot be shown
//     is its alt text, centered, or nothing when it has none. Its size is
//     the file's (book::Picture), known before it is made, so the pages
//     do not change when it is.
//   - A chapter that starts with a heading opens like one: ReaderType::lead
//     lines down, the heading in Bold at twice its pixels, centered, a
//     heading right after it centered in Standard, a short rule, and two
//     lines. A heading that takes more than two lines at that size, or has a
//     word wider than one, is drawn at its own.
// The same chapter, area and font always give the same pages, so a place
// kept as a byte offset in the chapter's text (not a page number) opens on
// the same page, and on the nearest one after a change of font or turn.
#pragma once

#include <cstdint>

#include "../book/epub.h"
#include "../store/memory.h"
#include "font.h"

namespace ui {

struct ReaderType {
  const Font* body = nullptr;  // the font's Standard
  const Font* bold = nullptr;  // its Bold, for headings
  int line = 33;               // the line pitch
  int lead = 3;                // the lines above a chapter's heading
  // How far in a paragraph's first line is, and then no gap is between
  // paragraphs; 0 for a gap and no indent.
  int indent = 0;
};

enum class ReaderLineKind : uint8_t {
  Text,      // Standard, from the left
  Indented,  // the same, ReaderType::indent in
  Heading,   // Bold, from the left
  Title,     // a chapter's heading: Bold at twice its pixels, centered
  LongTitle,  // the same, too long for that: Bold, centered
  Subtitle,  // the one after it: Standard, centered
  Rule,      // the rule under them, kReaderRuleW x kReaderRuleH, centered
  Picture,   // a picture's box, at x and y: its size is ReaderPages::pictures'
};
constexpr int kReaderRuleW = 60, kReaderRuleH = 2;
// The deepest a block quote is set in, in line pitches from each side.
constexpr int kReaderMaxQuote = 2;

// One line of a page: bytes [start, end) of the chapter's text, with no
// trailing space or line break, `y` px under the page's top.
struct ReaderLine {
  uint32_t start = 0, end = 0;
  uint16_t y = 0;
  uint16_t x = 0;  // px in from its column's left, for a block quote's lines
  ReaderLineKind kind = ReaderLineKind::Text;
  uint8_t column = 0;  // the page's column it is in, 0 the left
};

// A picture's box on a page: the line that places it, the chapter's
// picture it is (book::Chapter::pictures), and its size in px.
struct ReaderPicture {
  uint32_t line = 0;
  uint16_t picture = 0;
  uint16_t w = 0, h = 0;
};

struct ReaderPages {
  store::List<ReaderLine> lines;     // every page's, in order
  store::List<ReaderPicture> pictures;  // every Picture line's, in order
  store::List<uint32_t> firstLine;   // each page's first line, in `lines`
  // How many columns a page has, how wide each is, and how far one's left
  // is from the next one's (its width and the gutter).
  int columns = 1, columnW = 0, columnStep = 0;
  int pages() const { return static_cast<int>(firstLine.size()); }
  // Page `p`'s lines: [begin, end) of `lines`.
  uint32_t begin(int p) const { return firstLine[static_cast<size_t>(p)]; }
  uint32_t end(int p) const {
    return p + 1 < pages() ? firstLine[static_cast<size_t>(p) + 1] : static_cast<uint32_t>(lines.size());
  }
  // Where page `p` starts in the chapter's text: its first line's start.
  uint32_t pageStart(int p) const;
  // The page holding the place `offset`: the last page that starts at or
  // before it (0 for any offset before the first).
  int pageOf(uint32_t offset) const;
  // The box of the Picture line `line`, or null.
  const ReaderPicture* pictureOf(uint32_t line) const;
};

// Sets chapter `c` into pages of `height` px, lines `width` px wide; or,
// with `columns` above 1, pages `width` px wide of that many columns
// `gutter` px apart. There is always at least one page.
void layoutChapter(const book::Chapter& c, const ReaderType& t, int width, int height, ReaderPages& out,
                   int columns = 1, int gutter = 0);

}  // namespace ui
