#include "card_books.h"

#include <algorithm>

namespace book {

namespace {

// One book file, read under the card's lock.
class CardSource : public Source {
 public:
  CardSource(storage::CardDriver& d, std::mutex& lock, std::string path, uint64_t size)
      : d_(d), lock_(lock), path_(std::move(path)), size_(size) {}
  uint64_t size() const override { return size_; }
  bool read(uint64_t offset, uint8_t* out, size_t len) override {
    if (offset > size_ || len > size_ - offset) return false;
    if (len == 0) return true;
    std::lock_guard<std::mutex> g(lock_);
    return d_.readAt(path_.c_str(), offset, out, len);
  }

 private:
  storage::CardDriver& d_;
  std::mutex& lock_;
  std::string path_;
  uint64_t size_;
};

// The books of a folder.
class Listing : public storage::FolderEntries {
 public:
  explicit Listing(std::vector<BookFile>& out) : out_(out) {}
  bool take(const storage::FolderEntry& e) override {
    if (!e.folder && isBookName(e.name)) out_.push_back({e.name, e.bytes});
    return true;
  }

 private:
  std::vector<BookFile>& out_;
};

}  // namespace

bool isBookName(const std::string& name) {
  if (name.size() < 6 || name[0] == '.') return false;
  std::string ext = name.substr(name.size() - 5);
  for (char& c : ext)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return ext == ".epub";
}

bool CardBooks::list(std::vector<BookFile>& out) {
  out.clear();
  if (!ready()) return false;
  std::lock_guard<std::mutex> g(lock_);
  Listing to(out);
  if (folders_.readFolder(kBooksFolder, to) == storage::FolderRead::Failed) {
    out.clear();
    return false;
  }
  std::sort(out.begin(), out.end(), [](const BookFile& a, const BookFile& b) { return a.name < b.name; });
  if (out.size() > kMaxBooks) out.resize(kMaxBooks);
  return true;
}

bool isCacheName(const std::string& name) {
  return !name.empty() && name != "." && name != ".." && name.find('/') == std::string::npos &&
         name.find('\\') == std::string::npos;
}

namespace {

std::string cachePath(const char* folder, const std::string& name = "") {
  std::string p = std::string(kCacheFolder) + "/" + folder;
  if (!name.empty()) p += "/" + name;
  return p;
}

}  // namespace

bool CardBooks::listCache(const char* folder, std::vector<std::string>& names) {
  names.clear();
  if (!ready() || !isCacheName(folder)) return false;
  std::lock_guard<std::mutex> g(lock_);
  return d_.listFolder(cachePath(folder).c_str(), names);
}

bool CardBooks::readCache(const char* folder, const std::string& name, std::vector<uint8_t>& out) {
  out.clear();
  if (!ready() || !isCacheName(folder) || !isCacheName(name)) return false;
  std::lock_guard<std::mutex> g(lock_);
  return d_.readWhole(cachePath(folder, name).c_str(), out, kMaxCacheFile);
}

bool CardBooks::writeCache(const char* folder, const std::string& name, const uint8_t* data, size_t len) {
  if (!ready() || !isCacheName(folder) || !isCacheName(name) || len > kMaxCacheFile) return false;
  std::lock_guard<std::mutex> g(lock_);
  return d_.makeFolder(kCacheFolder) && d_.makeFolder(cachePath(folder).c_str()) &&
         d_.writeFile(cachePath(folder, name).c_str(), data, len);
}

bool CardBooks::removeCache(const char* folder, const std::string& name) {
  if (!ready() || !isCacheName(folder) || !isCacheName(name)) return false;
  std::lock_guard<std::mutex> g(lock_);
  return d_.removeFile(cachePath(folder, name).c_str());
}

std::unique_ptr<Source> CardBooks::open(const std::string& name) {
  if (!ready() || name.find('/') != std::string::npos || name == ".." || name == ".") return nullptr;
  const std::string path = std::string(kBooksFolder) + "/" + name;
  size_t bytes = 0;
  {
    std::lock_guard<std::mutex> g(lock_);
    if (!d_.fileSize(path.c_str(), bytes)) return nullptr;
  }
  return std::make_unique<CardSource>(d_, lock_, path, bytes);
}

}  // namespace book
