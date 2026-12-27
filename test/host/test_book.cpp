// Host tests for src/book/: inflate, the ZIP reader, the XML reader's text,
// chapters read into blocks, and whole EPUBs built here from strings
// (epub_builder.h): title, author, spine, table of contents, and the books
// that must fail with a reason, never a crash.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../../src/book/card_books.h"
#include "../../src/book/epub.h"
#include "../../src/book/inflate.h"
#include "../../src/book/xml.h"
#include "../../src/book/zip.h"
#include "../../src/store/memory.h"
#include "epub_builder.h"
#include "fake_card.h"
#include "picture_builder.h"

using namespace book;
using epub_builder::BookSpec;
using epub_builder::makeEpub;
using epub_builder::ZipWriter;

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

std::string blockText(const Chapter& c, int i) {
  if (i < 0 || static_cast<size_t>(i) >= c.blocks.size()) return "<no block>";
  const Block& b = c.blocks[static_cast<size_t>(i)];
  return std::string(c.text.data() + b.start, b.len);
}

std::string inflateString(const std::vector<uint8_t>& in, size_t outLen, InflateResult& r) {
  std::string out(outLen, '\0');
  size_t produced = 0;
  r = inflate(in.data(), in.size(), reinterpret_cast<uint8_t*>(out.data()), outLen, produced);
  out.resize(produced);
  return out;
}

// Bulk memory (store/memory.h), counted, or refused.
int bulkCount = 0;
size_t bulkLive = 0, bulkLargest = 0;
void* countingAlloc(size_t bytes) {
  auto* p = static_cast<size_t*>(std::malloc(bytes + 16));
  if (!p) return nullptr;
  *p = bytes;
  ++bulkCount;
  bulkLive += bytes;
  bulkLargest = std::max(bulkLargest, bytes);
  return reinterpret_cast<char*>(p) + 16;
}
void countingFree(void* block) {
  if (!block) return;
  auto* p = reinterpret_cast<size_t*>(static_cast<char*>(block) - 16);
  bulkLive -= *p;
  std::free(p);
}
void* failingAlloc(size_t) { return nullptr; }

// --- Inflate --------------------------------------------------------------------

void test_inflate_fixed() {
  // Literals, short and long matches, a run (a match overlapping itself).
  const std::string text = "abcabcabcabc, the tide came in. The tide came in again. " + std::string(600, 'z') +
                           " The tide went out, and the tide came in.";
  const std::vector<uint8_t> packed = epub_builder::deflateFixed(text);
  CHECK(packed.size() < text.size() / 2);
  InflateResult r;
  CHECK(inflateString(packed, text.size(), r) == text);
  CHECK(r == InflateResult::Ok);
  // One byte short of room: too long. One more: short.
  inflateString(packed, text.size() - 1, r);
  CHECK(r == InflateResult::TooLong);
  inflateString(packed, text.size() + 1, r);
  CHECK(r == InflateResult::Short);
  // Cut off: damaged, never a read past the end.
  for (size_t cut : {size_t{1}, packed.size() / 3, packed.size() - 2}) {
    std::vector<uint8_t> part(packed.begin(), packed.begin() + static_cast<long>(cut));
    inflateString(part, text.size(), r);
    CHECK(r == InflateResult::Damaged);
  }
  // An empty text is one end-of-block code.
  const std::vector<uint8_t> empty = epub_builder::deflateFixed("");
  CHECK(inflateString(empty, 0, r).empty());
  CHECK(r == InflateResult::Ok);
}

void test_inflate_dynamic() {
  // Made by zlib (raw deflate, level 9) from the text below, written for
  // this test: a dynamic Huffman block.
  static const uint8_t kPacked[] = {
      0xed, 0x90, 0x41, 0x8e, 0x02, 0x31, 0x0c, 0x04, 0xbf, 0xd2, 0x0f, 0x18, 0xcd, 0x03, 0x76, 0x9f, 0x01, 0x12, 0x67,
      0xa3, 0xf1, 0x4c, 0x22, 0x32, 0x76, 0x36, 0x0e, 0xca, 0xf7, 0x71, 0x02, 0x07, 0xb8, 0xa0, 0xdd, 0xeb, 0x8a, 0x5b,
      0x4b, 0x6e, 0xb7, 0xdb, 0x75, 0x0c, 0x8c, 0x44, 0x7b, 0x86, 0x0a, 0xaa, 0xeb, 0x10, 0x53, 0xc2, 0xf9, 0x5a, 0x84,
      0x17, 0x90, 0x4b, 0x89, 0x5b, 0xa8, 0x13, 0x48, 0x96, 0x31, 0xbe, 0x30, 0x67, 0x2e, 0x68, 0x45, 0x2b, 0x23, 0x8a,
      0xdb, 0x0d, 0x67, 0xd5, 0xcb, 0x17, 0x5a, 0x74, 0xcb, 0x5a, 0x74, 0x1f, 0xbe, 0xc6, 0xe6, 0x5b, 0x85, 0xdc, 0x42,
      0x15, 0x0b, 0x35, 0x99, 0x50, 0x9b, 0xc2, 0x42, 0xcc, 0x86, 0x4c, 0x66, 0xbc, 0xcc, 0x38, 0xfe, 0xe6, 0x38, 0x68,
      0xf3, 0x98, 0x7b, 0x85, 0x21, 0xdf, 0x16, 0x99, 0x71, 0xd0, 0x9d, 0xef, 0x9b, 0x36, 0x9c, 0xc6, 0x84, 0x46, 0x86,
      0x9f, 0x6b, 0xe4, 0x3a, 0x52, 0xec, 0xc9, 0x11, 0xeb, 0x18, 0x8a, 0xd6, 0xef, 0xe1, 0xee, 0x19, 0x08, 0x9c, 0xc6,
      0xbb, 0x7b, 0x6f, 0x31, 0x79, 0xdd, 0x8d, 0x41, 0x6b, 0xf5, 0x7b, 0x5d, 0x4e, 0x78, 0x74, 0x30, 0xf2, 0x9c, 0x9c,
      0x7a, 0xa5, 0xe0, 0xb9, 0x33, 0x4e, 0x2f, 0x0c, 0x98, 0x3a, 0x83, 0x55, 0xb7, 0x8e, 0x40, 0x54, 0xfd, 0x07, 0x15,
      0x1e, 0x08, 0xfe, 0x46, 0xe0, 0x83, 0xff, 0x83, 0xff, 0x5f, 0xe2, 0xbf, 0x01};
  std::string one =
      "The lamp on the hill burned all night, and the keeper wrote in his book: wind from the west, rain at dawn, two "
      "ships passed. The lamp on the hill burned all night again, and again the keeper wrote in his book. Some nights "
      "the sea was quiet and some nights it was not; the book held them all, page after page, in the same plain hand. "
      "Wind from the east, fog at noon, one ship passed. ";
  const std::string text = one + one + one;
  CHECK((kPacked[0] >> 1 & 3) == 2);  // dynamic
  const std::vector<uint8_t> packed(std::begin(kPacked), std::end(kPacked));
  InflateResult r;
  CHECK(inflateString(packed, text.size(), r) == text);
  CHECK(r == InflateResult::Ok);
  CHECK(crc32(reinterpret_cast<const uint8_t*>(text.data()), text.size()) == 0x57d97a02u);
  // Damage in the code lengths, anywhere: a result, never a crash.
  for (size_t at = 0; at < packed.size(); at += 7) {
    std::vector<uint8_t> bad = packed;
    bad[at] ^= 0x5A;
    inflateString(bad, text.size(), r);
  }
  // The block's tables are taken from bulk memory, once, and given back:
  // never the stack, which on the device is 16 KB for the whole UI.
  bulkCount = bulkLive = bulkLargest = 0;
  store::setBulkMemory(countingAlloc, countingFree);
  CHECK(inflateString(packed, text.size(), r) == text);
  CHECK(r == InflateResult::Ok);
  CHECK(bulkCount == 1);
  CHECK(bulkLargest > 4096);  // the three codes and their lengths
  CHECK(bulkLive == 0);
  // A fixed block needs none.
  bulkCount = 0;
  inflateString(epub_builder::deflateFixed("The tide came in."), 17, r);
  CHECK(r == InflateResult::Ok);
  CHECK(bulkCount == 0);
  // None to be had: a result, never a crash.
  store::setBulkMemory(failingAlloc, countingFree);
  inflateString(packed, text.size(), r);
  CHECK(r == InflateResult::NoMemory);
  CHECK(std::strcmp(inflateResultName(r), "no_memory") == 0);
  store::setBulkMemory(nullptr, nullptr);
}

void test_inflate_stored() {
  // A stored block, then a fixed one: "Hello, " then "light".
  std::vector<uint8_t> s = {0x00, 0x07, 0x00, 0xF8, 0xFF};  // not last, stored, LEN 7
  for (char c : std::string("Hello, ")) s.push_back(static_cast<uint8_t>(c));
  const std::vector<uint8_t> tail = epub_builder::deflateFixed("light");
  s.insert(s.end(), tail.begin(), tail.end());
  InflateResult r;
  CHECK(inflateString(s, 12, r) == "Hello, light");
  CHECK(r == InflateResult::Ok);
  // LEN and NLEN that disagree.
  std::vector<uint8_t> bad = s;
  bad[3] = 0x00;
  inflateString(bad, 12, r);
  CHECK(r == InflateResult::Damaged);
  // Block type 3 does not exist.
  inflateString({0x07}, 1, r);
  CHECK(r == InflateResult::Damaged);
}

// --- ZIP ------------------------------------------------------------------------

void test_zip() {
  ZipWriter w;
  w.add("a.txt", "plain stored text", 0);
  w.add("dir/b.txt", "deflated text, deflated text, deflated text", 8);
  const std::vector<uint8_t> bytes = w.finish();
  MemorySource src(bytes.data(), bytes.size());
  Zip z;
  CHECK(z.open(src));
  CHECK(z.count() == 2);
  CHECK(z.name(1) == "dir/b.txt");
  CHECK(z.find("dir/b.txt") == 1);
  CHECK(z.find("DIR/B.TXT") == -1);
  store::Text out;
  CHECK(z.extract("a.txt", out, 1000));
  CHECK(std::string(out.data(), out.size()) == "plain stored text");
  CHECK(z.extract("dir/b.txt", out, 1000));
  CHECK(std::string(out.data(), out.size()) == "deflated text, deflated text, deflated text");
  CHECK(!z.extract("dir/b.txt", out, 10));
  CHECK(z.error() == ZipError::TooLarge);
  CHECK(out.empty());
  CHECK(!z.extract("c.txt", out, 1000));
  CHECK(z.error() == ZipError::Missing);
  // An entry found before, read through another Source of the same file,
  // as the cover's worker reads a picture while the UI keeps the book open.
  {
    MemorySource again(bytes.data(), bytes.size());
    ZipError e = ZipError::Damaged;
    CHECK(extractEntry(again, z.entry(1), out, 1000, &e) && e == ZipError::None);
    CHECK(std::string(out.data(), out.size()) == "deflated text, deflated text, deflated text");
    CHECK(extractEntry(again, z.entry(0), out, 1000) && std::string(out.data(), out.size()) == "plain stored text");
    CHECK(!extractEntry(again, z.entry(1), out, 10, &e) && e == ZipError::TooLarge && out.empty());
    // An entry whose local header is not where it says: damaged.
    ZipEntry moved = z.entry(1);
    moved.localOffset += 3;
    CHECK(!extractEntry(again, moved, out, 1000, &e) && e == ZipError::Damaged && out.empty());
  }

  // A byte of an entry's data changed: its CRC-32 catches it.
  std::vector<uint8_t> bad = bytes;
  const size_t data = 30 + 5;  // a.txt's local header and name
  bad[data + 2] ^= 0x20;
  MemorySource badSrc(bad.data(), bad.size());
  Zip bz;
  CHECK(bz.open(badSrc));
  CHECK(!bz.extract("a.txt", out, 1000));
  CHECK(bz.error() == ZipError::BadData);

  // Encrypted, and a method other than stored and deflate.
  std::vector<uint8_t> flags = bytes;
  const size_t dir = flags.size() - 22 - (46 + 5) - (46 + 9);
  flags[dir + 8] = 1;           // a.txt: encrypted
  flags[dir + 46 + 5 + 10] = 12;  // b.txt: bzip2
  MemorySource flagSrc(flags.data(), flags.size());
  Zip fz;
  CHECK(fz.open(flagSrc));
  CHECK(!fz.extract("a.txt", out, 1000));
  CHECK(fz.error() == ZipError::Encrypted);
  CHECK(!fz.extract("dir/b.txt", out, 1000));
  CHECK(fz.error() == ZipError::Method);

  // A comment after the directory, longer than the first look at the end.
  std::vector<uint8_t> commented = bytes;
  const uint16_t commentLen = 3000;
  commented[commented.size() - 2] = static_cast<uint8_t>(commentLen & 0xFF);
  commented[commented.size() - 1] = static_cast<uint8_t>(commentLen >> 8);
  commented.insert(commented.end(), commentLen, 'c');
  MemorySource commentSrc(commented.data(), commented.size());
  Zip cz;
  CHECK(cz.open(commentSrc));
  CHECK(cz.extract("a.txt", out, 1000) && std::string(out.data(), out.size()) == "plain stored text");

  // Not a ZIP; one cut short; nothing at all.
  const std::string text = "Just some text, not an archive at all, long enough to look for a directory in.";
  MemorySource textSrc(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  CHECK(!z.open(textSrc));
  CHECK(z.error() == ZipError::NotZip);
  MemorySource cutSrc(bytes.data(), bytes.size() - 30);
  CHECK(!z.open(cutSrc));
  MemorySource none(bytes.data(), 0);
  CHECK(!z.open(none));
  CHECK(z.error() == ZipError::NotZip);
  // A directory that says it is past the file's end.
  std::vector<uint8_t> far = bytes;
  far[far.size() - 22 + 16] = 0xF0;
  MemorySource farSrc(far.data(), far.size());
  CHECK(!z.open(farSrc));
  CHECK(z.error() == ZipError::Damaged);
}

// --- Text -----------------------------------------------------------------------

void test_text() {
  CHECK(plainText("  Caf&eacute; &amp; Bar  ") == "Café & Bar");
  CHECK(plainText("A&#233;&#xE9;&#XE9;") == "Aééé");
  CHECK(plainText("&mdash;&hellip;&nbsp;") == "—… ");
  CHECK(plainText("&unknown; & alone &;") == "&unknown; & alone &;");
  CHECK(plainText("&#150;") == "–");  // a C1 reference, as Windows-1252
  CHECK(plainText("soft&shy;hyphen") == "softhyphen");
  CHECK(plainText("one\n\t two   three") == "one two three");
  // Bytes that are not UTF-8: Latin-1, and Windows-1252 quotes.
  CHECK(plainText("caf\xE9 \x93quoted\x94") == "café “quoted”");
  // UTF-8 cut off at the end.
  CHECK(plainText("ok\xE2\x80") == "okâ€");
  std::string v;
  CHECK(attr(" id=\"x1\" href='a%20b.xhtml#p2' empty", "href", v));
  CHECK(v == "a%20b.xhtml#p2");
  CHECK(attr("xlink:href=\"pic.png\"", "href", v) && v == "pic.png");
  CHECK(attr(" epub:type=\"toc\"", "epub:type", v) && v == "toc");
  CHECK(!attr(" id=\"x1\"", "class", v));
  CHECK(resolvePath("OEBPS/content.opf", "text/ch1.xhtml") == "OEBPS/text/ch1.xhtml");
  CHECK(resolvePath("OEBPS/text/nav.xhtml", "../text/ch%201.xhtml#start") == "OEBPS/text/ch 1.xhtml");
  CHECK(resolvePath("OEBPS/content.opf", "./a/../b.xhtml") == "OEBPS/b.xhtml");
  CHECK(resolvePath("", "/OEBPS/x.xhtml") == "OEBPS/x.xhtml");
  CHECK(resolvePath("content.opf", "ch.xhtml") == "ch.xhtml");
}

// --- Chapters -------------------------------------------------------------------

// Blocks inside <blockquote>s count them, and keep their own kinds.
void test_chapter_quotes() {
  Chapter c;
  parseChapter(epub_builder::xhtml("Q", "<p>Out.</p><blockquote>Loose.<p>In.</p><blockquote><h3>Deep</h3>"
                                        "<ul><li>Item</li></ul></blockquote><p>Back.</p></blockquote><p>Out again.</p>"),
               c);
  CHECK(c.blocks.size() == 7);
  if (c.blocks.size() != 7) return;
  const int depth[] = {0, 1, 1, 2, 2, 1, 0};
  for (int i = 0; i < 7; ++i) CHECK(c.blocks[static_cast<size_t>(i)].quote == depth[i]);
  CHECK(blockText(c, 1) == "Loose.");
  CHECK(c.blocks[3].kind == BlockKind::Heading && c.blocks[4].kind == BlockKind::ListItem);
  CHECK(blockText(c, 6) == "Out again.");
}

void test_chapter_blocks() {
  Chapter c;
  parseChapter(epub_builder::xhtml("One",
                                   "<section><h1 class=\"t\">Chapter <em>One</em></h1>\n"
                                   "<p>The  first\n   paragraph, with <b>bold</b> and <i>italic</i> words.</p>\n"
                                   "<p>A line<br/>broken<br />twice.</p>\n"
                                   "<div><p>Nested in a div.</p>Loose text after it.</div>\n"
                                   "<h2>A smaller heading</h2>"
                                   "<ul><li>First item</li><li><p>Second, in a paragraph</p></li></ul>"
                                   "<ol start=\"3\"><li>Third</li><li>Fourth</li></ol>"
                                   "<p>   </p>"
                                   "</section>"),
               c);
  CHECK(c.blocks.size() == 10);
  CHECK(c.blocks[0].kind == BlockKind::Heading && c.blocks[0].level == 1);
  CHECK(blockText(c, 0) == "Chapter One");
  CHECK(c.blocks[1].kind == BlockKind::Paragraph);
  CHECK(blockText(c, 1) == "The first paragraph, with bold and italic words.");
  CHECK(blockText(c, 2) == "A line\nbroken\ntwice.");
  CHECK(blockText(c, 3) == "Nested in a div.");
  CHECK(blockText(c, 4) == "Loose text after it.");
  CHECK(c.blocks[5].kind == BlockKind::Heading && c.blocks[5].level == 2);
  CHECK(c.blocks[6].kind == BlockKind::ListItem);
  CHECK(blockText(c, 6) == "• First item");
  CHECK(blockText(c, 7) == "• Second, in a paragraph");
  CHECK(blockText(c, 8) == "3. Third");
  CHECK(blockText(c, 9) == "4. Fourth");
  // The blocks lie in order in the text, with nothing between them.
  uint32_t at = 0;
  for (const Block& b : c.blocks) {
    CHECK(b.start == at);
    at = b.start + b.len;
  }
  CHECK(at == c.text.size());
}

void test_chapter_skipped_and_flattened() {
  Chapter c;
  parseChapter(epub_builder::xhtml("Two",
                                   "<script>var x = '<p>not text</p>';</script>"
                                   "<p>Before<img src=\"pic.png\" alt=\"a picture\"/>after.</p>"
                                   "<svg><text>drawn words</text></svg>"
                                   "<table><tr><td>Tide</td><td>6:10</td></tr><tr><th>Wind</th><td>west</td></tr></table>"
                                   "<pre>  two  spaces\n\tand a tab</pre>"
                                   "<p><![CDATA[a < b & c]]></p>"
                                   "<!-- a comment <p>hidden</p> -->"
                                   "<p>Caf&eacute; &#8212; &unknown;</p>"),
               c);
  // The picture a block of its own, its alt text its text, between the
  // text before it and after.
  CHECK(c.blocks.size() == 8);
  if (c.blocks.size() != 8) return;
  CHECK(blockText(c, 0) == "Before");
  CHECK(c.blocks[1].kind == BlockKind::Picture && blockText(c, 1) == "a picture");
  CHECK(c.pictures.size() == 1 && c.source(0) == "pic.png" && !c.pictures[0].shown());
  CHECK(blockText(c, 2) == "after.");
  CHECK(blockText(c, 3) == "Tide 6:10");
  CHECK(blockText(c, 4) == "Wind west");
  CHECK(blockText(c, 5) == "two  spaces\n and a tab");
  CHECK(blockText(c, 6) == "a < b & c");
  CHECK(blockText(c, 7) == "Café — &unknown;");
}

void test_chapter_empty_and_broken() {
  Chapter c;
  // A cover page: its picture, and no "no text".
  parseChapter(epub_builder::xhtml("Cover", "<div><img src=\"cover.jpg\" alt=\"Cover\"/></div>"), c);
  CHECK(c.blocks.size() == 1 && c.blocks[0].kind == BlockKind::Picture && blockText(c, 0) == "Cover");
  // Nothing at all: says so.
  parseChapter(epub_builder::xhtml("Blank", "<div> </div>"), c);
  CHECK(c.blocks.size() == 1);
  CHECK(blockText(c, 0) == "(This part of the book has no text.)");
  // Not XML at all, tags that do not nest, a tag cut off: something, never
  // a crash.
  parseChapter("plain words with no tags", c);
  CHECK(c.blocks.size() == 1 && blockText(c, 0) == "plain words with no tags");
  parseChapter("<p>open <b>bold <i>both</p> after</b></i><p>cut <a href=\"x", c);
  CHECK(c.blocks.size() == 3);
  CHECK(blockText(c, 0) == "open bold both");
  CHECK(blockText(c, 1) == "after");
  CHECK(blockText(c, 2) == "cut");
  parseChapter("", c);
  CHECK(c.blocks.size() == 1);
  // Every byte value, as a chapter: still blocks of text.
  std::string noise;
  for (int i = 0; i < 4096; ++i) noise.push_back(static_cast<char>((i * 151 + 7) & 0xFF));
  parseChapter(noise, c);
  CHECK(!c.blocks.empty());
}

// --- Books ----------------------------------------------------------------------

BookSpec threeChapters() {
  BookSpec b;
  b.chapters = {{"Wind", "<h1>Wind</h1><p>The wind came from the west all day.</p>"},
                {"Rain", "<h1>Rain</h1><p>Rain at dawn, and then the long quiet.</p>"},
                {"Ships", "<h1>Ships</h1><p>Two ships passed, and one turned back.</p>"}};
  return b;
}

void test_book_open() {
  for (int method : {0, 8}) {
    BookSpec spec = threeChapters();
    spec.method = method;
    const std::vector<uint8_t> bytes = makeEpub(spec);
    MemorySource src(bytes.data(), bytes.size());
    Book b;
    CHECK(b.open(src));
    CHECK(b.title() == "The Lamp Keeper's Log");
    CHECK(b.author() == "A. Placeholder");
    CHECK(b.spineCount() == 3);
    CHECK(b.spinePath(1) == "OEBPS/text/ch2.xhtml");
    const std::vector<ContentsEntry>& toc = b.contents();
    CHECK(toc.size() == 3);
    CHECK(toc.size() == 3 && toc[2].title == "Ships" && toc[2].spine == 2 && toc[2].depth == 0);
    Chapter c;
    CHECK(b.loadChapter(1, c));
    CHECK(c.blocks.size() == 2 && blockText(c, 0) == "Rain");
    CHECK(!b.loadChapter(3, c));
  }
}

void test_book_contents_sources() {
  // The NCX alone, and neither.
  BookSpec spec = threeChapters();
  spec.nav = false;
  std::vector<uint8_t> bytes = makeEpub(spec);
  MemorySource src(bytes.data(), bytes.size());
  Book b;
  CHECK(b.open(src));
  CHECK(b.contents().size() == 3);
  CHECK(!b.contents().empty() && b.contents()[0].title == "Wind");
  spec.ncx = false;
  bytes = makeEpub(spec);
  MemorySource src2(bytes.data(), bytes.size());
  CHECK(b.open(src2));
  CHECK(b.contents().empty());
  CHECK(b.spineCount() == 3);
}

void test_book_cover() {
  using Cover = BookSpec::Cover;
  const std::string picture = "\xFF\xD8\xFF not really a JPEG, which the book does not look at";
  for (Cover way : {Cover::Meta, Cover::CoverImage, Cover::Guide}) {
    BookSpec spec = threeChapters();
    spec.coverWay = way;
    spec.cover = picture;
    const std::vector<uint8_t> bytes = makeEpub(spec);
    MemorySource src(bytes.data(), bytes.size());
    Book b;
    CHECK(b.open(src));
    CHECK(b.spineCount() == 3);  // the cover page is not in the spine
    CHECK(b.coverPath() == "OEBPS/images/cover.jpg");
    CHECK(std::string(b.coverSource()) ==
          (way == Cover::Meta ? "meta" : way == Cover::CoverImage ? "cover-image" : "guide"));
    store::Text out;
    CHECK(b.readFile(b.coverPath(), out, kMaxCoverBytes));
    CHECK(std::string(out.data(), out.size()) == picture);
    CHECK(!b.readFile(b.coverPath(), out, 10));  // more than asked for
    CHECK(!b.readFile("OEBPS/images/none.jpg", out, kMaxCoverBytes));
    CHECK(!b.readFile("", out, kMaxCoverBytes));
  }
  // No cover; and a <meta name="cover"> that names a page, not a picture.
  BookSpec spec = threeChapters();
  const std::vector<uint8_t> bytes = makeEpub(spec);
  MemorySource src(bytes.data(), bytes.size());
  Book b;
  CHECK(b.open(src));
  CHECK(b.coverPath().empty());
  CHECK(std::string(b.coverSource()) == "none");
  spec.coverWay = Cover::Meta;
  spec.cover = picture;
  spec.coverType = "application/xhtml+xml";
  const std::vector<uint8_t> bytes2 = makeEpub(spec);
  MemorySource src2(bytes2.data(), bytes2.size());
  CHECK(b.open(src2));
  CHECK(b.coverPath().empty());
  // A book opened again forgets the last one's cover.
  spec.coverType = "image/jpeg";
  const std::vector<uint8_t> bytes3 = makeEpub(spec);
  MemorySource src3(bytes3.data(), bytes3.size());
  CHECK(b.open(src3));
  CHECK(!b.coverPath().empty());
  CHECK(b.open(src));
  CHECK(b.coverPath().empty());
}

// Pictures in a chapter's text: each a block with its alt text, its path
// made a ZIP path, and its size read from its file's first bytes, stored
// or deflated, JPEG, PNG or GIF, and an SVG's <image>; one that is not
// there, not a format read, or too large keeps its alt text, 0 x 0.
void test_book_pictures() {
  const auto halves = picture_builder::halves(64);
  // A JPEG with a 20 KB segment before its frame: its size is found in
  // the second, longer read.
  const std::string jpeg = picture_builder::makeJpeg({.w = 640, .h = 480}, halves);
  const std::string exif = jpeg.substr(0, 2) + std::string("\xFF\xE1\x50\x00", 4) + std::string(0x5000 - 2, 'x') +
                           jpeg.substr(2);
  BookSpec spec = threeChapters();
  spec.files = {{"images/plate.png", picture_builder::makePng({.w = 300, .h = 450}, halves), 0},
                {"images/photo.jpg", exif, 8},
                {"images/moving.gif", picture_builder::makeGif({.w = 120, .h = 60}, halves), 8},
                {"images/drawing.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"/>", 8},
                {"images/huge.png", std::string(kMaxPictureBytes + 1, 'x'), 0}};
  spec.chapters[1].second =
      "<h2>Pictures</h2><p>Before <img src=\"../images/photo.jpg\" alt=\"  The  tower \"/> after.</p>"
      "<p><img src=\"../images/moving.gif\"/></p>"
      "<div><svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 300 450\">"
      "<image width=\"300\" height=\"450\" xlink:href=\"../images/plate.png\"/><image xlink:href=\"../images/x.png\"/></svg></div>"
      "<p><img src=\"../images/drawing.svg\" alt=\"A drawing\"/><img src=\"../images/gone.png\" alt=\"Gone\"/>"
      "<img src=\"../images/huge.png\" alt=\"Huge\"/><img alt=\"no src\"/></p>";
  const std::vector<uint8_t> bytes = makeEpub(spec);
  MemorySource src(bytes.data(), bytes.size());
  Book b;
  CHECK(b.open(src));
  Chapter c;
  CHECK(b.loadChapter(1, c));
  CHECK(c.pictures.size() == 6);
  if (c.pictures.size() != 6) return;
  std::vector<size_t> at;
  for (size_t i = 0; i < c.blocks.size(); ++i)
    if (c.blocks[i].kind == BlockKind::Picture) at.push_back(i);
  CHECK(at.size() == 6);
  CHECK(blockText(c, at[0]) == "The tower");
  CHECK(blockText(c, at[0] - 1) == "Before" && blockText(c, at[0] + 1) == "after.");
  CHECK(blockText(c, at[1]) == kNoAltText);
  CHECK(c.source(0) == "OEBPS/images/photo.jpg" && c.pictures[0].width == 640 && c.pictures[0].height == 480);
  CHECK(c.source(1) == "OEBPS/images/moving.gif" && c.pictures[1].width == 120 && c.pictures[1].height == 60);
  // The SVG's first <image> only.
  CHECK(c.source(2) == "OEBPS/images/plate.png" && c.pictures[2].width == 300 && c.pictures[2].height == 450);
  CHECK(c.source(3) == "OEBPS/images/drawing.svg" && !c.pictures[3].shown() && blockText(c, at[3]) == "A drawing");
  CHECK(c.source(4) == "OEBPS/images/gone.png" && !c.pictures[4].shown());
  CHECK(c.source(5) == "OEBPS/images/huge.png" && !c.pictures[5].shown());
  // Only the first bytes were read: 8 KB of each, and 128 KB of the JPEG
  // (its whole, here) and the SVG (its whole, a few bytes).
  CHECK(b.pictureBytesRead() < 4 * 8192 + jpeg.size() + 0x5000);
  // The picture's file, whole, for making it.
  store::Text file;
  CHECK(b.readFile(std::string(c.source(1)), file, kMaxPictureBytes) && file.size() > 0);
  // Its ZIP entry, to read it through another Source of the book: the same
  // bytes. None for a file not in the book.
  ZipEntry entry;
  CHECK(b.fileEntry(std::string(c.source(1)), entry) && entry.size == file.size());
  MemorySource second(bytes.data(), bytes.size());
  store::Text same;
  CHECK(extractEntry(second, entry, same, kMaxPictureBytes) && same.size() == file.size() &&
        std::equal(same.data(), same.data() + same.size(), file.data()));
  CHECK(!b.fileEntry(std::string(c.source(4)), entry) && !b.fileEntry("", entry));
}

void test_book_failures() {
  Book b;
  // Not a ZIP.
  const std::string text = "This is a text file someone named .epub by mistake, and it is not one at all.";
  MemorySource textSrc(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  CHECK(!b.open(textSrc));
  CHECK(std::strcmp(b.errorCode(), "not_zip") == 0);
  CHECK(b.error() == "This file is not an EPUB book.");
  // A ZIP that is not a book.
  ZipWriter w;
  w.add("notes.txt", "a zip of notes");
  std::vector<uint8_t> zip = w.finish();
  MemorySource zipSrc(zip.data(), zip.size());
  CHECK(!b.open(zipSrc));
  CHECK(std::strcmp(b.errorCode(), "no_container") == 0);
  // Protected: a chapter listed in encryption.xml.
  {
    ZipWriter d;
    d.add("META-INF/container.xml",
          "<container><rootfiles><rootfile full-path=\"content.opf\"/></rootfiles></container>");
    d.add("META-INF/encryption.xml",
          "<encryption><EncryptedData><CipherData><CipherReference URI=\"ch1.xhtml\"/></CipherData></EncryptedData>"
          "</encryption>");
    d.add("content.opf",
          "<package><metadata><dc:title>Locked</dc:title></metadata><manifest><item id=\"c\" href=\"ch1.xhtml\" "
          "media-type=\"application/xhtml+xml\"/></manifest><spine><itemref idref=\"c\"/></spine></package>");
    d.add("ch1.xhtml", "scrambled");
    const std::vector<uint8_t> drm = d.finish();
    MemorySource drmSrc(drm.data(), drm.size());
    CHECK(!b.open(drmSrc));
    CHECK(std::strcmp(b.errorCode(), "protected") == 0);
  }
  // No spine.
  {
    ZipWriter d;
    d.add("META-INF/container.xml", "<container><rootfiles><rootfile full-path=\"a.opf\"/></rootfiles></container>");
    d.add("a.opf", "<package><metadata/><manifest/><spine/></package>");
    const std::vector<uint8_t> e = d.finish();
    MemorySource eSrc(e.data(), e.size());
    CHECK(!b.open(eSrc));
    CHECK(std::strcmp(b.errorCode(), "no_spine") == 0);
  }
  // A chapter past the limit: refused with its size, not loaded.
  {
    BookSpec spec;
    spec.method = 0;
    std::string big;
    while (big.size() <= kMaxChapterBytes) big += "<p>A paragraph that repeats, to make a chapter far too long.</p>\n";
    spec.chapters = {{"Short", "<p>Fine.</p>"}, {"Long", big}};
    const std::vector<uint8_t> bytes = makeEpub(spec);
    MemorySource src(bytes.data(), bytes.size());
    CHECK(b.open(src));
    Chapter c;
    CHECK(b.loadChapter(0, c));
    CHECK(!b.loadChapter(1, c));
    CHECK(std::strcmp(b.errorCode(), "chapter_too_large") == 0);
    CHECK(b.error().find("too large") != std::string::npos);
    CHECK(c.blocks.empty());
  }
  // Every prefix of a book, and a book with bytes flipped: each opens or
  // fails, and each chapter loads or fails, never anything worse.
  const std::vector<uint8_t> good = makeEpub(threeChapters());
  for (size_t cut = 0; cut < good.size(); cut += 37) {
    MemorySource s(good.data(), cut);
    Book p;
    if (p.open(s)) {
      Chapter c;
      for (int i = 0; i < p.spineCount(); ++i) p.loadChapter(i, c);
      p.contents();
    }
  }
  for (size_t at = 0; at < good.size(); at += 11) {
    std::vector<uint8_t> bad = good;
    bad[at] ^= 0xA5;
    MemorySource s(bad.data(), bad.size());
    Book p;
    if (p.open(s)) {
      Chapter c;
      for (int i = 0; i < p.spineCount(); ++i) p.loadChapter(i, c);
      p.contents();
    }
  }
  CHECK(true);
}

// --- The card ---------------------------------------------------------------------

void test_card_books() {
  fake_card::FakeCard card;
  storage::Card c(card, nullptr);
  c.check();
  std::mutex lock;
  bool ready = true;
  book::CardBooks books(card, card, lock, [&] { return ready; }, [] { return 0u; });
  std::vector<BookFile> list;
  // No folder: no books, and nothing made.
  CHECK(books.list(list));
  CHECK(list.empty());
  CHECK(card.folders.count("/pxos/books") == 0);
  const std::vector<uint8_t> epub = makeEpub(threeChapters());
  card.folders.insert("/pxos");
  card.folders.insert("/pxos/books");
  card.folders.insert("/pxos/books/Folder.epub");
  card.files["/pxos/books/b-second.EPUB"] = epub;
  card.files["/pxos/books/a-first.epub"] = epub;
  card.files["/pxos/books/._a-first.epub"] = {0, 5, 22, 7};
  card.files["/pxos/books/notes.txt"] = {'h', 'i'};
  CHECK(books.list(list));
  CHECK(list.size() == 2);
  CHECK(list.size() == 2 && list[0].name == "a-first.epub" && list[1].name == "b-second.EPUB");
  CHECK(list.size() == 2 && list[0].size == epub.size());
  std::unique_ptr<Source> src = books.open("a-first.epub");
  CHECK(src != nullptr);
  Book b;
  CHECK(src && b.open(*src));
  CHECK(b.title() == "The Lamp Keeper's Log");
  Chapter ch;
  CHECK(b.loadChapter(2, ch));
  CHECK(card.readAtCalls > 0);
  CHECK(books.open("missing.epub") == nullptr);
  CHECK(books.open("../store.txt") == nullptr);
  // A folder that stops reading partway: none, and said so.
  card.failReadAt = 2;
  CHECK(!books.list(list) && list.empty());
  card.failReadAt = 0;
  // Not ready (no card, or ejected): nothing listed or opened.
  ready = false;
  CHECK(!books.list(list));
  CHECK(books.open("a-first.epub") == nullptr);
  // Nothing written.
  CHECK(card.fileWrites == 0);
  CHECK(card.outsideCalls == 0);
  CHECK(isBookName("x.epub") && isBookName("Long Name.EpUb") && !isBookName(".x.epub") && !isBookName("epub"));

  // The cache: the one place written, its folders made on the first write.
  ready = true;
  std::vector<std::string> names;
  CHECK(!books.listCache("covers", names) && names.empty());
  const std::vector<uint8_t> data = {1, 2, 3, 4};
  CHECK(books.writeCache("covers", "0000abcd-10x20.bmp", data.data(), data.size()));
  CHECK(card.folders.count("/pxos/cache") == 1 && card.folders.count("/pxos/cache/covers") == 1);
  CHECK(card.files.count("/pxos/cache/covers/0000abcd-10x20.bmp") == 1);
  CHECK(books.listCache("covers", names) && names.size() == 1 && names[0] == "0000abcd-10x20.bmp");
  std::vector<uint8_t> back;
  CHECK(books.readCache("covers", "0000abcd-10x20.bmp", back) && back == data);
  CHECK(!books.readCache("covers", "missing.bmp", back) && back.empty());
  // Names, never paths.
  CHECK(!books.writeCache("covers", "../books/x.epub", data.data(), data.size()));
  CHECK(!books.writeCache("..", "x", data.data(), data.size()));
  CHECK(!books.readCache("../books", "a-first.epub", back));
  CHECK(!books.writeCache("covers", "big", data.data(), kMaxCacheFile + 1));
  CHECK(books.removeCache("covers", "0000abcd-10x20.bmp"));
  CHECK(books.listCache("covers", names) && names.empty());
  CHECK(!books.removeCache("covers", "0000abcd-10x20.bmp"));
  // Not ready: none of it.
  ready = false;
  CHECK(!books.writeCache("covers", "x", data.data(), data.size()));
  CHECK(card.fileWrites == 1);
  CHECK(card.outsideCalls == 0);
  CHECK(isCacheName("a-b.bmp") && !isCacheName("") && !isCacheName(".") && !isCacheName("a/b") && !isCacheName("a\\b"));
}

}  // namespace

int main() {
  test_inflate_fixed();
  test_inflate_dynamic();
  test_inflate_stored();
  test_zip();
  test_text();
  test_chapter_blocks();
  test_chapter_quotes();
  test_chapter_skipped_and_flattened();
  test_chapter_empty_and_broken();
  test_book_open();
  test_book_contents_sources();
  test_book_cover();
  test_book_pictures();
  test_book_failures();
  test_card_books();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
