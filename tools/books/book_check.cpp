// book_check: runs the Reader's book code (src/book/) and page layout
// (src/ui/reader_layout.cpp) over real EPUB files on this computer, for
// books the host tests cannot carry. Built with the sanitizers by
// scripts/book_check.sh, which runs it:
//
//   ./scripts/book_check.sh DIR-OR-FILE...
//
// Each .epub (folders are searched) is opened, its title, author, spine
// and contents read, and every chapter read and set into pages at Classic
// and Compact, upright, in the text area the Reader uses (448 px wide).
// One line a book:
//
//   ok chapters=12 contents=12 pages_classic=310 pages_compact=180
//      largest_xhtml=88123 largest_text=60211 total_text=512000 pictures=14 shown=12
//      picture_bytes_read=114688 peak_bulk=412345 ms=231 file=...
//   refused reason=protected ...     (a reason the Reader states on screen)
//   failed reason=... chapter=3 ...  (a chapter that did not read)
//
// pictures counts the pictures in the text, shown those whose size was read
// from their files (the rest show their alt text: a format not read, such
// as SVG, missing, or larger than book::kMaxPictureBytes), and
// picture_bytes_read what reading their sizes took from the book.
// peak_bulk is the most bytes held at once in bulk memory (store/memory.h),
// where everything the book code allocates by the book's size lives.
// `--quiet-names` prints no file names (for books that are private);
// `--chapters` adds a line a chapter: its XHTML's size, its text's, and
// its blocks.
// Nothing is written anywhere. Exits 1 if any book failed.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "../../src/book/epub.h"
#include "../../src/ui/fonts.h"
#include "../../src/ui/reader_layout.h"

namespace {

// Bulk memory, counted: each block carries its size in front of it.
size_t gNow = 0, gPeak = 0;
void* countedAlloc(size_t bytes) {
  auto* p = static_cast<size_t*>(std::malloc(bytes + 16));
  if (!p) return nullptr;
  *p = bytes;
  gNow += bytes;
  gPeak = std::max(gPeak, gNow);
  return reinterpret_cast<char*>(p) + 16;
}
void countedFree(void* block) {
  if (!block) return;
  auto* p = reinterpret_cast<size_t*>(static_cast<char*>(block) - 16);
  gNow -= *p;
  std::free(p);
}

class FileSource : public book::Source {
 public:
  explicit FileSource(const std::string& path) : f_(std::fopen(path.c_str(), "rb")) {
    if (f_ && std::fseek(f_, 0, SEEK_END) == 0) size_ = static_cast<uint64_t>(std::ftell(f_));
  }
  ~FileSource() override {
    if (f_) std::fclose(f_);
  }
  bool ok() const { return f_ != nullptr; }
  uint64_t size() const override { return size_; }
  bool read(uint64_t offset, uint8_t* out, size_t len) override {
    if (!f_ || offset > size_ || len > size_ - offset) return false;
    if (std::fseek(f_, static_cast<long>(offset), SEEK_SET) != 0) return false;
    return std::fread(out, 1, len, f_) == len;
  }

 private:
  FILE* f_;
  uint64_t size_ = 0;
};

// The Reader's text area upright, for a font: as App::readerTextRect().
void textArea(ui::FontFamily fam, int& w, int& h) {
  const ui::LineLayout l = ui::fonts::lineLayout(fam);
  const int areaH = 720;
  const int top = l.titleH() + l.px(12);
  const int indicator = areaH - l.px(8) - ui::fonts::family(fam).standard->lineHeight;
  w = 480 - 32;
  h = std::max(l.line, indicator - l.px(8) - top);
}

bool isEpub(const std::filesystem::path& p) {
  std::string e = p.extension().string();
  for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return e == ".epub" && p.filename().string()[0] != '.';
}

}  // namespace

int main(int argc, char** argv) {
  bool quiet = false, perChapter = false;
  std::vector<std::string> files;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--quiet-names") {
      quiet = true;
      continue;
    }
    if (a == "--chapters") {
      perChapter = true;
      continue;
    }
    std::error_code ec;
    if (std::filesystem::is_directory(a, ec)) {
      for (const auto& e : std::filesystem::recursive_directory_iterator(a, ec))
        if (e.is_regular_file() && isEpub(e.path())) files.push_back(e.path().string());
    } else {
      files.push_back(a);
    }
  }
  std::sort(files.begin(), files.end());
  store::setBulkMemory(countedAlloc, countedFree);
  int ok = 0, refused = 0, failed = 0, n = 0;
  for (const std::string& path : files) {
    ++n;
    const std::string name = quiet ? "#" + std::to_string(n) : path;
    gNow = 0;
    gPeak = 0;
    const auto t0 = std::chrono::steady_clock::now();
    FileSource src(path);
    book::Book b;
    std::string status = "ok", reason;
    int failChapter = -1;
    size_t largest = 0, largestText = 0, totalText = 0, pictures = 0, shown = 0, pictureBytes = 0;
    long pages[2] = {0, 0};
    int contents = 0;
    if (!src.ok()) {
      status = "failed";
      reason = "unreadable_file";
    } else if (!b.open(src)) {
      // Not a book, or a book this reader refuses: each says why.
      const std::string code = b.errorCode();
      status = code == "protected" || code == "too_large" ? "refused" : "failed";
      reason = code;
    } else {
      contents = static_cast<int>(b.contents().size());
      for (int i = 0; i < b.spineCount(); ++i) {
        largest = std::max<size_t>(largest, b.chapterBytes(i));
        book::Chapter c;
        if (!b.loadChapter(i, c)) {
          const std::string code = b.errorCode();
          if (code == "chapter_too_large" || code == "protected") {
            if (status == "ok") status = "refused";
            reason = code;
          } else {
            status = "failed";
            reason = code;
          }
          if (failChapter < 0) failChapter = i + 1;
          continue;
        }
        largestText = std::max(largestText, c.text.size());
        totalText += c.text.size();
        pictures += c.pictures.size();
        for (const book::Picture& pic : c.pictures) shown += pic.shown();
        pictureBytes += b.pictureBytesRead();
        if (perChapter)
          std::printf("  chapter=%d xhtml=%u text=%zu blocks=%zu\n", i + 1, b.chapterBytes(i), c.text.size(),
                      c.blocks.size());
        const ui::FontFamily fams[2] = {ui::FontFamily::Classic, ui::FontFamily::Compact};
        for (int f = 0; f < 2; ++f) {
          int w, h;
          textArea(fams[f], w, h);
          const ui::fonts::Family& fam = ui::fonts::family(fams[f]);
          ui::ReaderPages p;
          ui::layoutChapter(c, ui::ReaderType{fam.standard, fam.bold, fam.layoutLine}, w, h, p);
          pages[f] += p.pages();
        }
      }
    }
    const long ms = static_cast<long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    if (status == "ok") ++ok;
    if (status == "refused") ++refused;
    if (status == "failed") ++failed;
    std::printf("%s%s%s chapters=%d contents=%d pages_classic=%ld pages_compact=%ld largest_xhtml=%zu largest_text=%zu total_text=%zu "
                "pictures=%zu shown=%zu picture_bytes_read=%zu peak_bulk=%zu ms=%ld",
                status.c_str(), reason.empty() ? "" : " reason=", reason.c_str(), b.spineCount(), contents, pages[0],
                pages[1], largest, largestText, totalText, pictures, shown, pictureBytes, gPeak, ms);
    if (failChapter >= 0) std::printf(" chapter=%d", failChapter);
    std::printf(" file=%s\n", name.c_str());
  }
  std::printf("books=%d ok=%d refused=%d failed=%d\n", n, ok, refused, failed);
  return failed ? 1 : 0;
}
