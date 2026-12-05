// Host tests for src/ui/reader_layout.h: a chapter's blocks set into pages,
// in each font of the collection. Every byte of every block is on some
// line, in order, once; no line is wider than the page; headings are bold,
// with room after them; and a page's start, as a place, opens that page.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/book/epub.h"
#include "../../src/ui/fonts.h"
#include "../../src/ui/reader_layout.h"
#include "../../src/ui/text.h"

using namespace ui;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

// A chapter written here: a heading, paragraphs of several lengths, a word
// too long for any line, a list, line breaks and a second heading.
book::Chapter sampleChapter() {
  std::string body = "<h1>The Keeper's First Night</h1>";
  for (int i = 0; i < 12; ++i) {
    body += "<p>Paragraph " + std::to_string(i + 1) + ". The lamp turned slowly over the water, and every turn " +
            std::string(static_cast<size_t>(i % 4), 'x') +
            " showed the same grey rocks, the same white line of foam, and once a small boat going home.</p>";
    if (i == 4) body += "<p>Antidisestablishmentarianismantidisestablishmentarianism is one long word.</p>";
    if (i == 6) body += "<h2>Morning</h2><ul><li>Wind west</li><li>Rain at dawn</li></ul>";
    if (i == 8) body += "<p>A line<br/>and another<br/><br/>after a blank one.</p>";
  }
  book::Chapter c;
  book::parseChapter(body, c);
  return c;
}

void checkLayout(FontFamily fam, int width, int height) {
  const fonts::Family& f = fonts::family(fam);
  ReaderType t{f.standard, f.bold, f.layoutLine};
  const book::Chapter c = sampleChapter();
  ReaderPages p;
  layoutChapter(c, t, width, height, p);
  CHECK(p.pages() > 1);
  // Lines in order, never overlapping, each inside one block, and the
  // blocks' non-space bytes all covered.
  std::string covered;
  uint32_t last = 0;
  size_t block = 0;
  for (size_t i = 0; i < p.lines.size(); ++i) {
    const ReaderLine& l = p.lines[i];
    CHECK(l.start >= last && l.end >= l.start);
    while (block < c.blocks.size() && l.start >= c.blocks[block].start + c.blocks[block].len &&
           !(l.start == l.end && l.start == c.blocks[block].start + c.blocks[block].len))
      ++block;
    CHECK(block < c.blocks.size());
    if (block >= c.blocks.size()) break;
    const book::Block& b = c.blocks[block];
    CHECK(l.end <= b.start + b.len);
    CHECK(l.bold == (b.kind == book::BlockKind::Heading));
    const std::string s(c.text.data() + l.start, l.end - l.start);
    CHECK(textSpanWidth(l.bold ? *t.bold : *t.body, s, 0, static_cast<int>(s.size())) <= width);
    CHECK(l.y + t.line <= height);
    covered += s;
    last = l.end;
  }
  std::string all;
  for (const book::Block& b : c.blocks) all.append(c.text.data() + b.start, b.len);
  auto squash = [](const std::string& s) {
    std::string o;
    for (char ch : s)
      if (ch != ' ' && ch != '\n') o += ch;
    return o;
  };
  CHECK(squash(covered) == squash(all));
  // Each page: lines going down, the first at the top; a page's start
  // opens it; an offset inside a page opens that page.
  for (int pg = 0; pg < p.pages(); ++pg) {
    CHECK(p.begin(pg) < p.end(pg));
    CHECK(p.lines[p.begin(pg)].y == 0);
    for (uint32_t i = p.begin(pg) + 1; i < p.end(pg); ++i) CHECK(p.lines[i].y > p.lines[i - 1].y);
    CHECK(p.pageOf(p.pageStart(pg)) == pg);
    const ReaderLine& lastLine = p.lines[p.end(pg) - 1];
    CHECK(p.pageOf(lastLine.end > lastLine.start ? lastLine.end - 1 : lastLine.start) == pg);
    // A heading never ends a page when the chapter goes on.
    if (pg + 1 < p.pages()) CHECK(!lastLine.bold);
  }
  CHECK(p.pageOf(0) == 0);
  CHECK(p.pageOf(0xFFFFFFFFu) == p.pages() - 1);
  // The same input, the same pages.
  ReaderPages again;
  layoutChapter(c, t, width, height, again);
  CHECK(again.pages() == p.pages());
  CHECK(again.lines.size() == p.lines.size());
  // The long word is broken, not lost: it lies on two lines or more.
  const std::string word = "Antidisestablishmentarianismantidisestablishmentarianism";
  const size_t at = std::string(c.text.data(), c.text.size()).find(word);
  CHECK(at != std::string::npos);
  int pieces = 0;
  for (const ReaderLine& l : p.lines)
    if (l.start < at + word.size() && l.end > at) ++pieces;
  CHECK(pieces >= (textSpanWidth(*t.body, word, 0, static_cast<int>(word.size())) > width ? 2 : 1));
}

void test_layout_each_font() {
  for (int f = 0; f < kFontFamilyCount; ++f) {
    // Upright and turned text areas, and a narrow one.
    checkLayout(static_cast<FontFamily>(f), 448, 600);
    checkLayout(static_cast<FontFamily>(f), 688, 360);
    checkLayout(static_cast<FontFamily>(f), 120, 300);
  }
}

void test_layout_spacing() {
  const fonts::Family& f = fonts::family(FontFamily::Classic);
  ReaderType t{f.standard, f.bold, 33};
  book::Chapter c;
  book::parseChapter("<h1>Title</h1><p>One.</p><p>Two.</p><h2>Next</h2><p>Three.</p>", c);
  ReaderPages p;
  layoutChapter(c, t, 448, 1000, p);
  CHECK(p.pages() == 1);
  CHECK(p.lines.size() == 5);
  if (p.lines.size() != 5) return;
  CHECK(p.lines[0].y == 0 && p.lines[0].bold);
  CHECK(p.lines[1].y == 33 + 16);       // half a line after the heading
  CHECK(p.lines[2].y == 49 + 33 + 16);  // half a line between paragraphs
  CHECK(p.lines[3].y == 98 + 33 + 33 && p.lines[3].bold);  // a whole line above a heading
  CHECK(p.lines[4].y == 164 + 33 + 16);
  // A heading that would end the page goes to the next one with its line.
  layoutChapter(c, t, 448, 164 + 33 + 16, p);
  CHECK(p.pages() == 2);
  CHECK(p.pages() == 2 && p.lines[p.begin(1)].bold && p.lines[p.begin(1)].y == 0);
  // An empty chapter (no blocks) is one empty page.
  book::Chapter none;
  layoutChapter(none, t, 448, 600, p);
  CHECK(p.pages() == 1 && p.lines.empty() && p.pageOf(42) == 0 && p.pageStart(0) == 0);
  // A page shorter than a line still holds a line a page.
  layoutChapter(c, t, 448, 10, p);
  CHECK(p.pages() == 5);
}

}  // namespace

int main() {
  test_layout_each_font();
  test_layout_spacing();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
