// Looking at the card outside the project's folder: what a folder holds, by
// name, for Files (src/ui/files.h, docs/files.md), and for the Reader's
// books, whose sizes it has too. The card holds the
// owner's own files, so this is apart from CardDriver (card.h), whose every
// path stays inside kCardFolder, and there is nothing here but a list: no
// call that opens a file, reads one, or writes. Code that has only a
// CardFolders cannot change the card.
//
// A name is the owner's. It goes on the screen and nowhere else: not to the
// serial log, not to flash, not into an error. Pure C++.
#pragma once

#include <cstddef>
#include <cstdint>

namespace storage {

// One of a folder's files and folders. Good only while take() runs.
struct FolderEntry {
  const char* name;  // UTF-8
  bool folder;
  bool hidden;           // the card marks it hidden, or the system's
  uint32_t bytes;        // a file's size; FAT's files are under 4 GB
  uint16_t date, time;   // when it last changed, as FAT has it: local time
};

// Takes them one at a time, in no order. False: no more are wanted.
class FolderEntries {
 public:
  virtual ~FolderEntries() = default;
  virtual bool take(const FolderEntry& e) = 0;
};

// Missing: no such folder. Failed: the card could not be read, or a folder
// on it could not, at all or past a point.
enum class FolderRead : uint8_t { Read, Missing, Failed };

// The longest path of a folder that is read. A card's folders can go deeper
// than that; nobody's do.
constexpr size_t kMaxFolderPath = 1024;
// A card that stops answering is given up on after this long.
constexpr uint32_t kFolderLimitMs = 2000;

// "/" or "/Letters/From home": from the root, with no "." or ".." in it, and
// no drive.
bool cardFolderPath(const char* path);

class CardFolders {
 public:
  virtual FolderRead readFolder(const char* path, FolderEntries& to) = 0;
  virtual uint32_t nowMs() const = 0;

 protected:
  ~CardFolders() = default;
};

}  // namespace storage
