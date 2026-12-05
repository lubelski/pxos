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
  std::vector<std::string> names;
  d_.listFolder(kBooksFolder, names);  // a folder that is not there: none
  std::sort(names.begin(), names.end());
  for (const std::string& n : names) {
    if (!isBookName(n)) continue;
    size_t bytes = 0;
    if (!d_.fileSize((std::string(kBooksFolder) + "/" + n).c_str(), bytes)) continue;  // a folder named .epub
    out.push_back({n, bytes});
    if (static_cast<int>(out.size()) >= kMaxBooks) break;
  }
  return true;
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
