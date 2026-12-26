// The books on the microSD card, as the Reader finds and reads them
// (docs/reader.md): the .epub files in /pxos/books/, each read a piece at
// a time (CardDriver::readAt), never written; and the Reader's cache,
// /pxos/cache/, the one place on the card it writes: what it makes from
// the books (their covers), kept so each is made once. Pure C++.
//
// The card has one user at a time: the card copy's worker holds its lock
// for a file at a time (store/card_copy.h), and every call here takes the
// same lock, so a read waits at most for the file the worker has in hand.
// Nothing here creates the books' folder: the Reader says where books go.
// The cache's folders are made when the first file is written to them.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../storage/card.h"
#include "../storage/card_folders.h"
#include "zip.h"

namespace book {

// Where books go on the card, inside the project's own folder.
constexpr const char* kBooksFolder = "/pxos/books";
// The most books the library lists.
constexpr int kMaxBooks = 200;
// The Reader's cache, and the most bytes a file in it may have.
constexpr const char* kCacheFolder = "/pxos/cache";
constexpr size_t kMaxCacheFile = 256 * 1024;

struct BookFile {
  std::string name;  // "the-lamp-keeper.epub", no folder
  uint64_t size = 0;
};

// What the Reader asks of the card. The firmware's is CardBooks; the host
// tests use it over a model card.
class Books {
 public:
  virtual ~Books() = default;
  // The card is mounted and in use (not ejected): books can be read.
  virtual bool ready() const = 0;
  // The .epub files in kBooksFolder (any case; not ones whose name starts
  // with a dot, as a Mac's "._" copies do), A to Z by name, at most
  // kMaxBooks. False when the card is not ready or does not read; a folder
  // that is not there lists no books.
  virtual bool list(std::vector<BookFile>& out) = 0;
  // A Source for the book named `name` in kBooksFolder, or null when it
  // is not there.
  virtual std::unique_ptr<Source> open(const std::string& name) = 0;
  // What it says changes whenever the card may be another, or hold other
  // books: until then a list of them is still good.
  virtual uint32_t cardLooks() const { return 0; }
  // A clock, to time those by.
  virtual uint32_t nowMs() const { return 0; }

  // The cache (kCacheFolder): files by name in one of its folders,
  // `folder` a single name ("covers"), as is `name`, never a path. None of
  // these does anything when the card is not ready, or by default.
  // The names in the folder; false when it is not there or does not read.
  virtual bool listCache(const char* folder, std::vector<std::string>& names) {
    (void)folder;
    names.clear();
    return false;
  }
  // A whole file of at most kMaxCacheFile bytes.
  virtual bool readCache(const char* folder, const std::string& name, std::vector<uint8_t>& out) {
    (void)folder, (void)name;
    out.clear();
    return false;
  }
  // Creates or replaces a file, making the folders first. A file cut short
  // (the power gone while it was written) is the reader's to notice.
  virtual bool writeCache(const char* folder, const std::string& name, const uint8_t* data, size_t len) {
    (void)folder, (void)name, (void)data, (void)len;
    return false;
  }
  virtual bool removeCache(const char* folder, const std::string& name) {
    (void)folder, (void)name;
    return false;
  }
};

// Books over a CardDriver, under the card's lock, while `ready` says the
// card can be used. Its folder is listed through a CardFolders, which has
// the files' sizes as it goes: FatFs looks for a file by name from its
// folder's start, so asking each one's took 1.3 s for 67 on the device.
class CardBooks : public Books {
 public:
  CardBooks(storage::CardDriver& driver, storage::CardFolders& folders, std::mutex& lock, std::function<bool()> ready,
            std::function<uint32_t()> cardLooks)
      : d_(driver), folders_(folders), lock_(lock), ready_(std::move(ready)), looks_(std::move(cardLooks)) {}
  bool ready() const override { return ready_(); }
  bool list(std::vector<BookFile>& out) override;
  std::unique_ptr<Source> open(const std::string& name) override;
  uint32_t cardLooks() const override { return looks_(); }
  uint32_t nowMs() const override { return d_.nowMs(); }
  bool listCache(const char* folder, std::vector<std::string>& names) override;
  bool readCache(const char* folder, const std::string& name, std::vector<uint8_t>& out) override;
  bool writeCache(const char* folder, const std::string& name, const uint8_t* data, size_t len) override;
  bool removeCache(const char* folder, const std::string& name) override;

 private:
  storage::CardDriver& d_;
  storage::CardFolders& folders_;
  std::mutex& lock_;
  std::function<bool()> ready_;
  std::function<uint32_t()> looks_;
};

// True for a name the library lists: "*.epub", any case, not ".*".
bool isBookName(const std::string& name);
// True for a name that may be a cache folder's or file's: not empty, not
// "." or "..", no '/' or '\\'.
bool isCacheName(const std::string& name);

}  // namespace book
