// An EPUB book, as the Reader reads it (docs/reader.md): its title and
// author, its reading order (the spine), its table of contents, and one
// chapter at a time as plain blocks of text. No layout: that is the
// Reader's (src/ui/reader_layout.h), so a later reader that does real
// typography can use this as it is. Original code for this project. Pure
// C++.
//
// What it reads:
//   - META-INF/container.xml, for the package document (the OPF);
//   - the OPF: dc:title and dc:creator, the manifest, the spine, and
//     where the cover picture is;
//   - the table of contents, when asked: EPUB 3's navigation document
//     (nav epub:type="toc"), else EPUB 2's NCX;
//   - a chapter's XHTML, into blocks: headings (h1 to h6), paragraphs and
//     list items, with line breaks kept, and pictures (<img>, and SVG's
//     <image>, as a cover page wraps one), each a block of its own with
//     its alt text, and its size read from its file's first bytes
//     (loadChapter()). Every other element gives its text, flattened
//     (tables cell by cell); scripts, styles, the rest of SVG and MathML
//     give nothing. CSS is not read.
// A book whose chapters are listed in META-INF/encryption.xml is
// protected (DRM) and is refused; font obfuscation alone is not.
//
// Memory: the chapter in hand and its XHTML while it is read, each held to
// a limit (kMaxChapterBytes), in bulk memory (store/memory.h).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../store/memory.h"
#include "zip.h"

namespace book {

// The most bytes a chapter's XHTML, the OPF, the NCX or the navigation
// document may have. A chapter larger than this is not opened.
constexpr size_t kMaxChapterBytes = 1024 * 1024;
constexpr size_t kMaxPackageBytes = 512 * 1024;
// The most items in a spine, and entries in a table of contents.
constexpr int kMaxSpine = 1000;
constexpr int kMaxContents = 2000;
// The most bytes a cover picture may have. (It is read whole into bulk
// memory, beside its packed bytes when it is deflated, which a JPEG
// seldom is.)
constexpr size_t kMaxCoverBytes = 2 * 1024 * 1024;
// The most bytes a picture in a chapter may have, for the same reason. One
// larger is not shown: its alt text is, as for a format not read.
constexpr size_t kMaxPictureBytes = 2 * 1024 * 1024;

enum class BlockKind : uint8_t { Paragraph, Heading, ListItem, Picture };

// One block of a chapter: bytes [start, start + len) of Chapter::text,
// UTF-8, its spaces collapsed, '\n' where the book had a line break. A list
// item's text begins with its marker ("• ", "3. ").
// A block inside <blockquote>s keeps its own kind, and counts them in
// `quote`. A Picture's text is its alt text, or kNoAltText when it has
// none, so every block has bytes of its own and a page can start at it;
// the picture itself is Chapter::pictures', in the same order.
struct Block {
  BlockKind kind = BlockKind::Paragraph;
  uint8_t level = 0;  // a heading's 1 to 6
  uint8_t quote = 0;  // how many <blockquote>s it is inside
  uint32_t start = 0, len = 0;
};

// The text of a picture with no alt text: U+FFFC, the object replacement
// character. Never drawn.
constexpr const char* kNoAltText = "\xEF\xBF\xBC";

// A picture in a chapter: its file, as the XHTML names it and then as a
// ZIP path, and its own size in pixels, read from the file by
// loadChapter(), 0 x 0 when it cannot be shown (missing, too large, a
// format not read such as SVG, or damaged): its alt text is shown then.
struct Picture {
  uint32_t srcStart = 0, srcLen = 0;  // in Chapter::sources
  uint16_t width = 0, height = 0;
  bool shown() const { return width > 0 && height > 0; }
};

struct Chapter {
  store::Text text;
  store::List<Block> blocks;
  // One for each Picture block, in order, and their paths.
  store::List<Picture> pictures;
  store::Text sources;
  std::string_view source(size_t i) const {
    return std::string_view(sources.data() + pictures[i].srcStart, pictures[i].srcLen);
  }
  void clear() {
    text.clear();
    blocks.clear();
    pictures.clear();
    sources.clear();
  }
};

// Reads XHTML into blocks (above). A chapter with no text and no picture
// gets one paragraph saying so. Pictures keep their src as written; their
// sizes are 0 x 0 until loadChapter() reads them.
void parseChapter(std::string_view xhtml, Chapter& out);

// An entry of the table of contents: its title, the spine item it is in,
// and how deep it is (0 at the top). An entry that points into the middle
// of a chapter opens the chapter at its start.
struct ContentsEntry {
  std::string title;
  int spine = 0;
  int depth = 0;
};

class Book {
 public:
  // Opens the book: the ZIP's directory, the container and the OPF. False,
  // with error() set to a sentence for the screen, when it cannot be read.
  bool open(Source& src);
  const std::string& error() const { return error_; }
  // A short word for the log: "not_zip", "no_container", "protected", ...
  const char* errorCode() const { return errorCode_; }

  const std::string& title() const { return title_; }    // may be empty
  const std::string& author() const { return author_; }  // may be empty
  int spineCount() const { return static_cast<int>(spine_.size()); }
  // The spine item's path in the ZIP ("OEBPS/text/ch01.xhtml").
  const std::string& spinePath(int i) const { return spine_[static_cast<size_t>(i)]; }

  // The table of contents, read at the first call: the navigation
  // document's or the NCX's entries that point at a spine item. Empty when
  // the book has neither, or neither reads.
  const std::vector<ContentsEntry>& contents();

  // Spine item `i`'s XHTML size, as the ZIP directory gives it (0 when it
  // is not in the archive).
  uint32_t chapterBytes(int i) const;

  // Spine item `i` into `out`. False, with error(), when it cannot be read
  // or is larger than kMaxChapterBytes. Each picture's path is made a ZIP
  // path and its size read from the first bytes of its file (8 KB, then
  // 128 KB for a JPEG with a large thumbnail first): what the pages are
  // laid out with, before any picture is made.
  bool loadChapter(int i, Chapter& out);
  // How many bytes of pictures' files loadChapter() last read for their
  // sizes, for the log.
  uint32_t pictureBytesRead() const { return pictureBytesRead_; }

  // The cover picture's path in the ZIP, "" when the book names none. Found
  // as CrossPoint Reader finds it, the first of: the item EPUB 2's
  // <meta name="cover"> names, when it is a picture; the item EPUB 3 marks
  // "cover-image"; the first picture in the page the <guide> calls the
  // cover (read at the first call, so opening a book does not read it).
  // Which of the three it was is coverSource(): "meta", "cover-image",
  // "guide" or "none".
  const std::string& coverPath();
  const char* coverSource() const { return coverSource_; }
  // The file at `path` (a ZIP path) into `out`, whole, when it has at most
  // `maxBytes`. False when it is missing, too large, or cannot be read.
  bool readFile(const std::string& path, store::Text& out, size_t maxBytes);
  // The ZIP entry of the file at `path`, to read it later through another
  // Source of the same book (extractEntry()). False when it is missing.
  bool fileEntry(const std::string& path, ZipEntry& out) const;

 private:
  bool fail(const char* code, const char* sentence);
  void measurePictures(int spine, Chapter& out);
  // The spine item whose path is `path` (a ZIP path, fragment dropped), or -1.
  int spineIndexOf(const std::string& path) const;
  void readNav(const std::string& path);
  void readNcx(const std::string& path);

  Zip zip_;
  uint32_t pictureBytesRead_ = 0;
  std::string title_, author_, error_;
  const char* errorCode_ = "none";
  std::vector<std::string> spine_;
  std::string navPath_, ncxPath_;
  std::string coverPath_, coverPage_;  // the picture, or the guide's page to find it in
  const char* coverSource_ = "none";
  bool coverRead_ = false;
  std::vector<ContentsEntry> contents_;
  bool contentsRead_ = false;
};

// A ZIP path from `href` as written in a file at `base` (a ZIP path): its
// folder joined, "." and ".." resolved, %XX decoded, any #fragment dropped.
std::string resolvePath(const std::string& base, const std::string& href);

}  // namespace book
