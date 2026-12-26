// Host tests for src/ui/reader_layout.h: a chapter's blocks set into pages,
// in each font of the collection. Every byte of every block is on some
// line, in order, once; no line is wider than the page; headings are bold,
// with room after them; and a page's start, as a place, opens that page.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/book/epub.h"
#include "../../src/ui/fonts.h"
#include "../../src/ui/reader_layout.h"
#include "../../src/ui/reader_map.h"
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
    if (i == 9)
      body += "<blockquote><p>A quoted paragraph, long enough to wrap onto a second line at any width.</p>"
              "<blockquote><p>A quote in the quote.</p><blockquote><p>And one deeper still.</p></blockquote>"
              "</blockquote></blockquote>";
  }
  book::Chapter c;
  book::parseChapter(body, c);
  return c;
}

// `pageWidth` across, in `columns` columns `gutter` apart: each column is
// checked as a page of its own width is.
void checkLayout(FontFamily fam, int pageWidth, int height, int columns = 1, int gutter = 0) {
  const fonts::Family& f = fonts::family(fam);
  ReaderType t{f.standard, f.bold, f.layoutLine};
  const book::Chapter c = sampleChapter();
  ReaderPages p;
  layoutChapter(c, t, pageWidth, height, p, columns, gutter);
  CHECK(p.pages() > 1);
  CHECK(p.columns == columns);
  const int width = p.columnW;
  CHECK(columns == 1 ? width == pageWidth : width == (pageWidth - gutter * (columns - 1)) / columns);
  CHECK(p.columnStep == width + (columns > 1 ? gutter : 0));
  CHECK((columns - 1) * p.columnStep + width <= pageWidth);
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
    if (l.kind == ReaderLineKind::Rule) {
      CHECK(l.start == l.end);
      continue;
    }
    CHECK((l.kind != ReaderLineKind::Text) == (b.kind == book::BlockKind::Heading));
    // The first heading is the chapter's, and no other is.
    CHECK((l.kind == ReaderLineKind::Title || l.kind == ReaderLineKind::LongTitle) == (block == 0));
    const std::string s(c.text.data() + l.start, l.end - l.start);
    const bool bold = l.kind != ReaderLineKind::Text && l.kind != ReaderLineKind::Subtitle;
    CHECK(textSpanWidth(bold ? *t.bold : *t.body, s, 0, static_cast<int>(s.size())) *
              (l.kind == ReaderLineKind::Title ? 2 : 1) <=
          std::max(width - 2 * l.x, t.line));
    // A quote's lines are set in by its depth, two at most.
    CHECK(l.x == std::min<int>(b.quote, kReaderMaxQuote) * t.line);
    CHECK(l.y + t.line <= height);
    CHECK(l.column < columns);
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
  // Each page: lines going down each column, the first at the left
  // column's top, and the next column's first at its top; a page's start
  // opens it; an offset inside a page opens that page.
  for (int pg = 0; pg < p.pages(); ++pg) {
    CHECK(p.begin(pg) < p.end(pg));
    CHECK(p.lines[p.begin(pg)].column == 0);
    CHECK(p.lines[p.begin(pg)].y == (pg == 0 ? std::min(3 * t.line, height / 4) : 0));
    for (uint32_t i = p.begin(pg) + 1; i < p.end(pg); ++i) {
      const ReaderLine& a = p.lines[i - 1];
      const ReaderLine& b = p.lines[i];
      CHECK(b.column == a.column ? b.y > a.y : b.column == a.column + 1 && b.y == 0);
    }
    // A page before the last fills every column.
    if (pg + 1 < p.pages()) CHECK(p.lines[p.end(pg) - 1].column == columns - 1);
    CHECK(p.pageOf(p.pageStart(pg)) == pg);
    uint32_t at = p.end(pg) - 1;
    if (p.lines[at].kind == ReaderLineKind::Rule) --at;  // which has no text
    const ReaderLine& lastLine = p.lines[at];
    CHECK(p.pageOf(lastLine.end > lastLine.start ? lastLine.end - 1 : lastLine.start) == pg);
    // A heading never ends a page when the chapter goes on.
    if (pg + 1 < p.pages()) CHECK(lastLine.kind != ReaderLineKind::Heading);
  }
  CHECK(p.pageOf(0) == 0);
  CHECK(p.pageOf(0xFFFFFFFFu) == p.pages() - 1);
  // The same input, the same pages.
  ReaderPages again;
  layoutChapter(c, t, pageWidth, height, again, columns, gutter);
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
    // Turned in two columns: full screen, and with the bar beside it.
    checkLayout(static_cast<FontFamily>(f), 760, 448, 2, 40);
    checkLayout(static_cast<FontFamily>(f), 640, 360, 2, 72);
  }
}

// Two columns: each as wide as the page less the gutter, halved; set as a
// page of that width is, column after column, so a page turn moves on by
// both; and a place opens the turned page that holds it, and the upright
// page again when turned back.
void test_columns() {
  const book::Chapter c = sampleChapter();
  for (int fam = 0; fam < kFontFamilyCount; ++fam) {
    const fonts::Family& f = fonts::family(static_cast<FontFamily>(fam));
    const ReaderType turned{f.standard, f.bold, f.layoutLine, 1};
    ReaderPages two, one;
    layoutChapter(c, turned, 760, 448, two, 2, 40);
    CHECK(two.columns == 2 && two.columnW == 360 && two.columnStep == 400);
    layoutChapter(c, turned, 760, 448, one, 1, 40);  // no gutter in one column
    CHECK(one.columns == 1 && one.columnW == 760 && one.columnStep == 760);
    // The columns are the pages of one column 360 px wide, two by two.
    ReaderPages narrow;
    layoutChapter(c, turned, 360, 448, narrow);
    CHECK(two.lines.size() == narrow.lines.size());
    CHECK(two.pages() == (narrow.pages() + 1) / 2);
    for (int np = 0; np < narrow.pages(); ++np)
      for (uint32_t i = narrow.begin(np); i < narrow.end(np) && i < two.lines.size(); ++i) {
        const ReaderLine& a = two.lines[i];
        const ReaderLine& b = narrow.lines[i];
        CHECK(a.start == b.start && a.end == b.end && a.y == b.y && a.x == b.x && a.kind == b.kind);
        CHECK(a.column == np % 2);
      }
    for (int pg = 0; pg < two.pages(); ++pg) CHECK(two.pageStart(pg) == narrow.pageStart(2 * pg));
    // A page turn: the next page starts where the right column stopped.
    CHECK(two.pages() > 1);
    if (two.pages() > 1) {
      const ReaderLine& lastRight = two.lines[two.end(0) - 1];
      CHECK(lastRight.column == 1 && two.pageStart(1) >= lastRight.end);
      CHECK(two.pageOf(two.pageStart(1)) == 1 && two.pageOf(lastRight.start) == 0);
    }
    // The place across a turn of the screen: each upright page's start opens
    // the turned page that holds it, and opens the same upright page again.
    const ReaderType upright{f.standard, f.bold, f.layoutLine, 3};
    ReaderPages up;
    layoutChapter(c, upright, 440, 768, up);
    for (int pg = 0; pg < up.pages(); ++pg) {
      const uint32_t place = up.pageStart(pg);
      for (const ReaderPages* turnedPages : {&two, &one}) {
        const int q = turnedPages->pageOf(place);
        CHECK(turnedPages->pageStart(q) <= place);
        CHECK(q + 1 == turnedPages->pages() || turnedPages->pageStart(q + 1) > place);
      }
      CHECK(up.pageOf(place) == pg);
    }
  }
}

void test_layout_spacing() {
  const fonts::Family& f = fonts::family(FontFamily::Classic);
  ReaderType t{f.standard, f.bold, 33};
  book::Chapter c;
  book::parseChapter("<p>Title.</p><p>One.</p><p>Two.</p><h2>Next</h2><p>Three.</p>", c);
  ReaderPages p;
  layoutChapter(c, t, 448, 1000, p);
  CHECK(p.pages() == 1);
  CHECK(p.lines.size() == 5);
  if (p.lines.size() != 5) return;
  CHECK(p.lines[0].y == 0 && p.lines[0].kind == ReaderLineKind::Text);
  CHECK(p.lines[1].y == 33 + 16);       // half a line between paragraphs
  CHECK(p.lines[2].y == 49 + 33 + 16);
  CHECK(p.lines[3].y == 98 + 33 + 33 && p.lines[3].kind == ReaderLineKind::Heading);  // a whole line above a heading
  CHECK(p.lines[4].y == 164 + 33 + 16);  // half a line after it
  // A heading that would end the page goes to the next one with its line.
  layoutChapter(c, t, 448, 164 + 33 + 16, p);
  CHECK(p.pages() == 2);
  CHECK(p.pages() == 2 && p.lines[p.begin(1)].kind == ReaderLineKind::Heading && p.lines[p.begin(1)].y == 0);
  // An empty chapter (no blocks) is one empty page.
  book::Chapter none;
  layoutChapter(none, t, 448, 600, p);
  CHECK(p.pages() == 1 && p.lines.empty() && p.pageOf(42) == 0 && p.pageStart(0) == 0);
  // A page shorter than a line still holds a line a page.
  layoutChapter(c, t, 448, 10, p);
  CHECK(p.pages() == 5);
}

// A block quote: set in from both sides, half a line above and below, and
// with Indented paragraphs, no indent into or out of it.
void test_block_quote() {
  const fonts::Family& f = fonts::family(FontFamily::Classic);
  book::Chapter c;
  book::parseChapter("<p>Before.</p><p>Said:</p><blockquote><p>Quoted.</p><p>More.</p></blockquote><p>After.</p>"
                     "<p>Last.</p>",
                     c);
  ReaderPages p;
  for (int indent : {0, 33}) {
    layoutChapter(c, ReaderType{f.standard, f.bold, 33, 3, indent}, 448, 1000, p);
    CHECK(p.lines.size() == 6);
    if (p.lines.size() != 6) return;
    const int between = indent ? 0 : 16;
    CHECK(p.lines[2].x == 33 && p.lines[3].x == 33);
    CHECK(p.lines[1].x == 0 && p.lines[4].x == 0);
    CHECK(p.lines[2].y == p.lines[1].y + 33 + 16);  // into the quote
    CHECK(p.lines[3].y == p.lines[2].y + 33 + between);
    CHECK(p.lines[4].y == p.lines[3].y + 33 + 16);  // out of it
    CHECK(p.lines[5].y == p.lines[4].y + 33 + between);
    if (indent) {
      CHECK(p.lines[1].kind == ReaderLineKind::Indented);
      CHECK(p.lines[2].kind == ReaderLineKind::Text);  // the quote's first
      CHECK(p.lines[3].kind == ReaderLineKind::Indented);
      CHECK(p.lines[4].kind == ReaderLineKind::Text);  // the one after it
      CHECK(p.lines[5].kind == ReaderLineKind::Indented);
    }
  }
}

// A chapter that starts with a heading.
void test_chapter_start() {
  using K = ReaderLineKind;
  const fonts::Family& f = fonts::family(FontFamily::Compact);
  ReaderType t{f.standard, f.bold, 22};
  book::Chapter c;
  ReaderPages p;
  const auto set = [&](const char* xhtml, int w = 440, int h = 756) {
    book::parseChapter(xhtml, c);
    layoutChapter(c, t, w, h, p);
  };
  const auto kinds = [&] {
    std::vector<K> k;
    for (const ReaderLine& l : p.lines) k.push_back(l.kind);
    return k;
  };
  const auto tops = [&] {
    std::vector<int> y;
    for (const ReaderLine& l : p.lines) y.push_back(l.y);
    return y;
  };
  // Two headings, as the design has them, and a third that is like any other.
  set("<h1>Autumn</h1><h2>Storms</h2><p>One.</p><p>Two.</p><h2>More</h2><p>Three.</p>");
  CHECK((kinds() == std::vector<K>{K::Title, K::Subtitle, K::Rule, K::Text, K::Text, K::Heading, K::Text}));
  CHECK((tops() == std::vector<int>{66, 116, 152, 196, 229, 273, 306}));
  set("<h1>Autumn</h1><h2>Storms</h2><h3>Wind</h3><p>One.</p>");
  CHECK((kinds() == std::vector<K>{K::Title, K::Subtitle, K::Rule, K::Heading, K::Text}));
  // One; on a page turned sideways, with less room above.
  set("<h1>Autumn</h1><p>One.</p>");
  CHECK((kinds() == std::vector<K>{K::Title, K::Rule, K::Text} && tops() == std::vector<int>{66, 130, 174}));
  t.lead = 1;
  set("<h1>Autumn</h1><p>One.</p>");
  CHECK((tops() == std::vector<int>{22, 86, 130}));
  t.lead = 3;
  // Indented: no gaps, and a line's height in, but after a heading.
  t.indent = 22;
  set("<h1>Autumn</h1><p>One.</p><p>Two.</p><h2>More</h2><p>Three.</p><p>Four.</p><ul><li>Oil</li></ul><p>Five.</p>");
  CHECK((kinds() == std::vector<K>{K::Title, K::Rule, K::Text, K::Indented, K::Heading, K::Text, K::Indented, K::Text,
                                   K::Indented}));
  CHECK((tops() == std::vector<int>{66, 130, 174, 196, 240, 273, 295, 317, 339}));
  // Its first line is as much shorter, and the others are not.
  set("<p>One.</p><p>The keeper climbed the stairs at dusk, one hundred and twelve of them, and lit the lamp, and the "
      "first ship's lights came up out of the south.</p>");
  for (size_t i = 1; i < p.lines.size(); ++i) {
    const std::string line(c.text.data() + p.lines[i].start, p.lines[i].end - p.lines[i].start);
    CHECK(p.lines[i].kind == (i == 1 ? K::Indented : K::Text));
    CHECK(textSpanWidth(*t.body, line, 0, static_cast<int>(line.size())) <= (i == 1 ? 418 : 440));
    CHECK(i == 1 || p.lines[i].start == p.lines[i - 1].end + 1);
  }
  CHECK(p.lines.size() >= 4);
  t.indent = 0;
  // Two lines at twice its pixels; more, and it is its own size.
  set("<h1>The Lamp and the Log of the Keeper</h1><p>One.</p>");
  CHECK((kinds() == std::vector<K>{K::Title, K::Title, K::Rule, K::Text} && tops()[1] == 66 + 44));
  set("<h1>The Lamp and the Log of the Keeper on the Rock, and What He Saw From It in the Winter</h1><p>One.</p>");
  CHECK((kinds() == std::vector<K>{K::LongTitle, K::LongTitle, K::Rule, K::Text} && tops()[1] == 66 + 22));
  // A word too wide for the line at twice its pixels is not broken.
  t = {fonts::family(FontFamily::Classic).standard, fonts::family(FontFamily::Classic).bold, 33};
  set("<h1>Acknowledgments</h1><p>One.</p>", 440);
  CHECK((kinds() == std::vector<K>{K::LongTitle, K::Rule, K::Text}));
  set("<h1>The Acknowledgments</h1><h2>And Thanks</h2><p>One.</p>", 440);
  CHECK((kinds() == std::vector<K>{K::LongTitle, K::Subtitle, K::Rule, K::Text}));
  set("<h1>Thanks</h1><p>One.</p>", 440);
  CHECK((kinds() == std::vector<K>{K::Title, K::Rule, K::Text}));
  set("<h1>First<br/>Last</h1><p>One.</p>", 440);
  CHECK((kinds() == std::vector<K>{K::Title, K::Title, K::Rule, K::Text}));
  t = {f.standard, f.bold, 22};
  // Not at its start: as it was.
  set("<p>Before.</p><h1>Autumn</h1><p>One.</p>");
  CHECK((kinds() == std::vector<K>{K::Text, K::Heading, K::Text} && tops() == std::vector<int>{0, 44, 77}));
  // Nothing under it, and pages too short for it, hold every line.
  set("<h1>Autumn</h1>");
  CHECK(p.pages() == 1 && kinds().front() == K::Title);
  for (int h = 10; h < 300; h += 7) {
    set("<h1>The Lamp and the Log of the Keeper</h1><h2>Storms</h2><p>One.</p><p>Two.</p>", 440, h);
    int lines = 0;
    for (const K k : kinds())
      if (k != K::Rule) ++lines;
    CHECK(lines == 5 && p.pageStart(0) == 0);
  }
}

// A book by its chapters' sizes, and its contents'.
void test_map() {
  ReaderMap m;
  CHECK(m.chapters() == 0 && m.total() == 0 && m.at(0, 5, 10) == 0 && m.chapterAt(7) == 0);
  for (const uint32_t bytes : {100u, 0u, 300u, 600u}) m.add(bytes);
  CHECK(m.chapters() == 4 && m.total() == 1001);
  // A place in a chapter, however long its text is beside its XHTML.
  CHECK(m.at(0, 0, 50) == 0 && m.at(0, 25, 50) == 50 && m.at(0, 50, 50) == 99 && m.at(0, 500, 50) == 99);
  CHECK(m.at(1, 0, 0) == 100 && m.at(2, 0, 10) == 101 && m.at(3, 5, 10) == 701 && m.at(3, 10, 10) == 1000);
  CHECK(m.at(4, 0, 10) == 0 && m.at(-1, 0, 10) == 0);
  CHECK(m.chapterAt(0) == 0 && m.chapterAt(99) == 0 && m.chapterAt(100) == 1 && m.chapterAt(101) == 2);
  CHECK(m.chapterAt(1000) == 3 && m.chapterAt(5000) == 3);
  // And back.
  for (uint64_t at = 0; at < m.total(); ++at) {
    const int i = m.chapterAt(at);
    const uint32_t offset = m.offsetAt(at, 5000);
    CHECK(offset <= 5000 && m.at(i, offset, 5000) <= at && m.at(i, offset, 5000) + 2 > at);
  }
  // Entries: two in chapter 2, the second with no size; one past the end;
  // out of their order.
  std::vector<ReaderContentsRow> rows = {{0, 0}, {2, 0}, {2, 1}, {3, 0}, {9, 0}};
  sizeContents(rows, m);
  CHECK(rows[0].from == 0 && rows[0].to == 101);  // chapter 1 has no entry, and is this one's
  CHECK(rows[1].from == 101 && rows[1].to == 401 && rows[2].from == rows[2].to);
  CHECK(rows[3].from == 401 && rows[3].to == 1001 && rows[4].to == 0);
  CHECK(contentsRowOf(rows, 0) == 0 && contentsRowOf(rows, 1) == 0 && contentsRowOf(rows, 2) == 1 && contentsRowOf(rows, 3) == 3);
  rows = {{3, 0}, {1, 0}};
  sizeContents(rows, m);
  CHECK(rows[0].from == 401 && rows[0].to == 1001 && rows[1].from == 100 && rows[1].to == 401);
  CHECK(contentsRowOf(rows, 0) == -1 && contentsRowOf(rows, 2) == 1 && contentsRowOf(rows, 3) == 0);
  // A book whose sizes are not known: its chapters are all alike.
  ReaderMap none;
  for (int i = 0; i < 5; ++i) none.add(0);
  CHECK(none.total() == 5 && none.at(3, 7, 10) == 3 && none.chapterAt(4) == 4);
}

}  // namespace

// A chapter of paragraphs with pictures of the sizes given (0 x 0: one that
// cannot be shown) between them, after paragraph `after[i]`.
book::Chapter picturesChapter(const std::vector<std::pair<int, int>>& sizes, const std::vector<int>& after,
                              const std::vector<std::string>& alts = {}) {
  std::string body;
  size_t k = 0;
  for (int i = 0; i < 14; ++i) {
    body += "<p>Paragraph " + std::to_string(i + 1) +
            ". The lamp turned slowly over the water, and every turn showed the same grey rocks.</p>";
    for (; k < sizes.size() && after[k] == i; ++k)
      body += "<p><img src=\"p" + std::to_string(k) + ".png\" alt=\"" + (k < alts.size() ? alts[k] : "") + "\"/></p>";
  }
  book::Chapter c;
  book::parseChapter(body, c);
  for (size_t i = 0; i < c.pictures.size() && i < sizes.size(); ++i) {
    c.pictures[i].width = static_cast<uint16_t>(sizes[i].first);
    c.pictures[i].height = static_cast<uint16_t>(sizes[i].second);
  }
  return c;
}

// Pictures as CrossPoint places them: their own size, smaller (never
// larger) to fit the column and the page, centered, on the next page when
// what is left of this one is too short; a chapter of one picture filling
// its page; one that cannot be shown its alt text, or nothing.
void test_pictures() {
  const fonts::Family& f = fonts::family(FontFamily::Classic);
  const ReaderType t{f.standard, f.bold, f.layoutLine};
  const int W = 432, H = 640;
  // Small (kept as it is), wide (to the width), tall (to the height), and
  // one not shown with alt text and one with none.
  const book::Chapter c =
      picturesChapter({{120, 80}, {1200, 600}, {600, 2400}, {0, 0}, {0, 0}}, {0, 2, 5, 7, 8}, {"", "", "", "A map", ""});
  ReaderPages p;
  layoutChapter(c, t, W, H, p);
  CHECK(p.pictures.size() == 3);
  if (p.pictures.size() != 3) return;
  const auto box = [&](size_t i) { return p.pictures[i]; };
  const auto line = [&](size_t i) { return p.lines[p.pictures[i].line]; };
  CHECK(box(0).picture == 0 && box(0).w == 120 && box(0).h == 80);
  CHECK(box(1).picture == 1 && box(1).w == W && box(1).h == W / 2);
  CHECK(box(2).picture == 2 && box(2).h == H && box(2).w == H / 4);
  for (size_t i = 0; i < 3; ++i) {
    CHECK(line(i).kind == ReaderLineKind::Picture);
    CHECK(line(i).x == (W - box(i).w) / 2);  // centered
    CHECK(line(i).y + box(i).h <= H);         // inside the page
    CHECK(p.pictureOf(box(i).line) == &p.pictures[i]);
    // A page can start at it: a place at its start opens its page.
    const int pg = p.pageOf(line(i).start);
    CHECK(p.begin(pg) <= box(i).line && box(i).line < p.end(pg));
  }
  // The page-tall one starts a page of its own.
  CHECK(line(2).y == 0 && p.lines[box(2).line - 1].y > line(2).y);
  // Text never overlaps a picture: a line after it starts below it.
  for (size_t i = 0; i < 3; ++i) {
    const uint32_t next = box(i).line + 1;
    if (next < p.lines.size() && p.lines[next].column == line(i).column && p.lines[next].y > line(i).y)
      CHECK(p.lines[next].y >= line(i).y + box(i).h);
  }
  // Alt text, centered; and nothing for the one with none.
  bool alt = false;
  for (const ReaderLine& l : p.lines)
    if (std::string(c.text.data() + l.start, l.end - l.start) == "A map") alt = l.kind == ReaderLineKind::Subtitle;
  CHECK(alt);
  for (const ReaderLine& l : p.lines)
    if (l.kind != ReaderLineKind::Picture) CHECK(std::string(c.text.data() + l.start, l.end - l.start) != book::kNoAltText);
  CHECK(p.pageOf(0xFFFFFFFFu) == p.pages() - 1);

  // In two columns: each fits its column.
  ReaderPages two;
  layoutChapter(c, t, 760, 400, two, 2, 40);
  for (const ReaderPicture& b : two.pictures) {
    CHECK(b.w <= two.columnW && b.h <= 400);
    CHECK(two.lines[b.line].x + b.w <= two.columnW);
  }

  // A chapter of one picture: as large as the page holds, centered both
  // ways, larger than its own size.
  book::Chapter plate;
  book::parseChapter("<div><img src=\"plate.png\" alt=\"\"/></div>", plate);
  CHECK(plate.pictures.size() == 1);
  plate.pictures[0].width = 300;
  plate.pictures[0].height = 400;
  layoutChapter(plate, t, W, H, p);
  CHECK(p.pages() == 1 && p.pictures.size() == 1);
  if (p.pictures.size() == 1) {
    CHECK(p.pictures[0].w == W && p.pictures[0].h == W * 4 / 3);
    CHECK(p.lines[0].y == (H - W * 4 / 3) / 2 && p.lines[0].x == 0);
  }
  // One that cannot be shown, alone: no page of nothing, just its alt
  // text, or (with none) an empty page, never none.
  plate.pictures[0].width = plate.pictures[0].height = 0;
  layoutChapter(plate, t, W, H, p);
  CHECK(p.pages() == 1 && p.pictures.empty());
}

int main() {
  test_map();
  test_pictures();
  test_chapter_start();
  test_layout_each_font();
  test_columns();
  test_layout_spacing();
  test_block_quote();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
