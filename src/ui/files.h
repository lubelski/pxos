// What Files shows (docs/files.md): a folder of the microSD card as it was
// read, and the words for it. Files only looks: it has the card by
// storage::CardFolders, which lists folders and has nothing else.
//
// Every name and path here is the owner's. None is logged or kept in flash;
// App::filesList() logs how many there were. Pure C++.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "../storage/card_folders.h"
#include "../store/memory.h"
#include "card_apps.h"
#include "clock.h"
#include "font.h"
#include "fonts.h"
#include "line_layout.h"

namespace ui {

// The most a folder's list holds: files and folders, and bytes of their
// names. They are in bulk memory (store/memory.h), 300 KB of it at most and
// 450 KB as that grows, of the device's 8 MB.
constexpr int kMaxFiles = 2000;
constexpr size_t kMaxFileNames = 256 * 1024;
// And it stops reading one after this long.
constexpr uint32_t kFolderReadMs = 1000;

// One folder: its folders, then its files, each A to Z ignoring case.
class FileList {
 public:
  struct File {
    uint32_t name;  // where it is among the names
    uint32_t bytes;
    uint16_t date, time;  // FAT's
    bool folder;
  };

  int count() const { return count_; }
  const File& at(int i) const { return files_.get()[i]; }
  const char* name(int i) const { return names_.get() + at(i).name; }
  // Where `name` is, or -1.
  int find(const std::string& name) const;
  int folders() const { return folders_; }
  int hidden = 0;     // left out
  bool more = false;  // the folder holds more than was read
  uint32_t ms = 0;    // reading it took

  // Adds one; false when there is no room for it. Then sort(), once.
  bool add(const storage::FolderEntry& e);
  void sort();
  // The same files, as far as can be seen.
  bool sameAs(const FileList& o) const;

 private:
  struct BulkFree {
    void operator()(void* p) const { store::bulkFree(p); }
  };
  std::unique_ptr<File, BulkFree> files_;
  std::unique_ptr<char, BulkFree> names_;
  int count_ = 0, capacity_ = 0, folders_ = 0;
  size_t nameBytes_ = 0, nameCapacity_ = 0;
};

// The card, for Files. What the card is doing is the derived class's to say.
// It is read under its lock, which the card copy's worker holds for one file
// at a time (store/card_copy.h), as the Reader's books are.
class CardFiles {
 public:
  CardFiles(storage::CardFolders& folders, std::mutex& lock) : folders_(folders), lock_(lock) {}
  virtual ~CardFiles() = default;
  virtual CardAt at() const = 0;
  // Looks in the slot again, in the background.
  virtual void look() = 0;
  // Reads a folder. `hidden`: what the card hides too.
  storage::FolderRead list(const std::string& path, bool hidden, FileList& out);

 protected:
  // Holding the lock.
  virtual bool mounted() = 0;

 private:
  storage::CardFolders& folders_;
  std::mutex& lock_;
};

// What keeps the card from being read: as its check says it
// (storage::CardStatus::reason), what is the matter, and what to do.
struct CardWords {
  const char* reason;
  const char* what;
  const char* then;
};

// A to Z ignoring case: before 0, the same 0, after it.
int fileNameOrder(const char* a, const char* b);

// Paths, as "/" or "/Letters/From home".
std::string folderInside(const std::string& path, const std::string& name);
std::string folderAbove(const std::string& path);   // "/" for "/"
std::string folderNameOf(const std::string& path);  // "" for "/"
int folderDepth(const std::string& path);           // 0 for "/"

// `name` cut in its middle to fit `width`, so that its ending shows.
std::string fitFileName(const Font& f, const std::string& name, int width);
// `path` without folders from its beginning, to fit.
std::string fitFolderPath(const Font& f, const std::string& path, int width);
// "96 KB", "1.1 MB", "312 bytes".
std::string fileSizeText(uint32_t bytes);
// "4 Dec 2026, 9:12 am" ("4 Dec 2026, 9:12" on the 24-hour clock); "" for
// a file that has no date.
std::string fileDateText(uint16_t date, uint16_t time, TimeFormat f);
// The name's ending says it is something to read.
bool fileIsText(const std::string& name);

// What a dialog says of a file, laid out: a label and its words a row, the
// first row the file's name and the second its folder, as {"Name:", "..."}.
// The name is shown whole, on as many lines as it takes. For one too long
// for the dialog the folder is cut to a line, as fitFolderPath() does; then
// the rows are in Compact, the smallest font; and only then are lines left
// off the name. A line break in the words is where a row too long for one
// line goes on to the next first.
using FileWords = std::vector<std::pair<const char*, std::string>>;
struct FileDetails {
  struct Row {
    const char* label;
    int top;  // from the first row's
    std::vector<std::string> lines;
  };
  const Font *text = nullptr, *label = nullptr;
  int line = 0;         // from one of a row's lines to the next
  int labelRight = 0;   // the labels' right and the words' left, from the labels' left
  int textX = 0;
  std::vector<Row> rows;
  int height = 0;
  bool whole = true;    // nothing is left off the name
};
// In `width` by `most` px, in `body` and `bold`, whose line is `l`.
FileDetails layoutFileDetails(const FileWords& says, const Font& body, const Font& bold, const LineLayout& l, int width,
                              int most);

}  // namespace ui
