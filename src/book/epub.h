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
//     list items, with line breaks kept. Every other element gives its
//     text, flattened (tables cell by cell); images, scripts, styles, SVG
//     and MathML give nothing. CSS is not read.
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

enum class BlockKind : uint8_t { Paragraph, Heading, ListItem };

// One block of a chapter: bytes [start, start + len) of Chapter::text,
// UTF-8, its spaces collapsed, '\n' where the book had a line break. A list
// item's text begins with its marker ("• ", "3. ").
// A block inside <blockquote>s keeps its own kind, and counts them in
// `quote`.
struct Block {
  BlockKind kind = BlockKind::Paragraph;
  uint8_t level = 0;  // a heading's 1 to 6
  uint8_t quote = 0;  // how many <blockquote>s it is inside
  uint32_t start = 0, len = 0;
};

struct Chapter {
  store::Text text;
  store::List<Block> blocks;
  void clear() {
    text.clear();
    blocks.clear();
  }
};

// Reads XHTML into blocks (above). A chapter with no text at all (a cover
// picture) gets one paragraph saying so.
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
  // or is larger than kMaxChapterBytes.
  bool loadChapter(int i, Chapter& out);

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

 private:
  bool fail(const char* code, const char* sentence);
  // The spine item whose path is `path` (a ZIP path, fragment dropped), or -1.
  int spineIndexOf(const std::string& path) const;
  void readNav(const std::string& path);
  void readNcx(const std::string& path);

  Zip zip_;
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
