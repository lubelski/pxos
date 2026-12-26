#include "reader_covers.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "../book/epub.h"
#include "reader.h"

namespace ui {

namespace {

std::string hexKey(uint32_t key) {
  char s[9];
  std::snprintf(s, sizeof(s), "%08lx", static_cast<unsigned long>(key));
  return s;
}

bool endsWith(const std::string& s, const char* tail) {
  const size_t n = std::char_traits<char>::length(tail);
  return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

}  // namespace

std::string coverFileName(uint32_t key, int w, int h) {
  return hexKey(key) + "-" + std::to_string(w) + "x" + std::to_string(h) + ".bmp";
}
std::string noCoverFileName(uint32_t key) { return hexKey(key) + "-none"; }
std::string badCoverFileName(uint32_t key, const char* format) { return hexKey(key) + "-bad-" + format; }

bool coverFileKey(const std::string& name, uint32_t& key) {
  if (name.size() < 10 || name[8] != '-') return false;
  uint32_t k = 0;
  for (int i = 0; i < 8; ++i) {
    const char c = name[static_cast<size_t>(i)];
    const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (v < 0) return false;
    k = k << 4 | static_cast<uint32_t>(v);
  }
  const std::string rest = name.substr(9);
  if (rest != "none" && rest.rfind("bad-", 0) != 0 && !endsWith(rest, ".bmp")) return false;
  key = k;
  return true;
}

const char* coverMadeName(CoverMade::Is is) {
  switch (is) {
    case CoverMade::Is::Made:
      return "made";
    case CoverMade::Is::None:
      return "none";
    case CoverMade::Is::Bad:
      return "bad";
    case CoverMade::Is::Failed:
      return "failed";
    case CoverMade::Is::NotSaved:
      return "not_saved";
  }
  return "?";
}

void ReaderCovers::setSize(int w, int h) {
  if (w == w_ && h == h_) return;
  w_ = w;
  h_ = h;
  held_.clear();
  made_.clear();
  drawn_.clear();
  for (const std::string& n : names_) {
    uint32_t key = 0;
    if (!coverFileKey(n, key)) continue;
    if (n == coverFileName(key, w_, h_)) made_.insert(key);
    if (!endsWith(n, ".bmp")) drawn_.insert(key);
  }
}

void ReaderCovers::list(book::Books& books) {
  names_.clear();
  books.listCache(kCoversFolder, names_);  // none: no folder yet, or it does not read
  listed_ = true;
  const int w = w_, h = h_;
  w_ = h_ = -1;
  setSize(w, h);
}

int ReaderCovers::prune(book::Books& books, const std::vector<uint32_t>& keys) {
  const std::set<uint32_t> keep(keys.begin(), keys.end());
  int removed = 0;
  std::vector<std::string> left;
  for (const std::string& n : names_) {
    uint32_t key = 0;
    if (coverFileKey(n, key) && !keep.count(key) && books.removeCache(kCoversFolder, n)) {
      ++removed;
      continue;
    }
    left.push_back(n);
  }
  names_.swap(left);
  return removed;
}

void ReaderCovers::forget() {
  listed_ = false;
  names_.clear();
  made_.clear();
  drawn_.clear();
  held_.clear();
}

ReaderCovers::Look ReaderCovers::look(book::Books& books, uint32_t key, const picture::Bitmap*& out) {
  out = nullptr;
  if (const auto it = held_.find(key); it != held_.end()) {
    out = &it->second;
    return Look::Picture;
  }
  if (drawn_.count(key)) return Look::Drawn;
  if (!made_.count(key)) return listed_ ? Look::Wanted : Look::Drawn;
  if (!books.ready()) return Look::Drawn;  // for now: it is read when the card is back
  // In the cache: read it. One that does not read, or is not what was made
  // (cut short), is made again.
  std::vector<uint8_t> file;
  picture::Bitmap b;
  if (books.readCache(kCoversFolder, coverFileName(key, w_, h_), file) &&
      picture::readBmp(file.data(), file.size(), w_, h_, b)) {
    out = &(held_[key] = std::move(b));
    return Look::Picture;
  }
  made_.erase(key);
  return Look::Wanted;
}

CoverMade ReaderCovers::make(book::Books& books, const ReaderShelfBook& b) {
  CoverMade m;
  if (!books.ready()) return m;  // Failed, and tried again when the card is back
  const uint32_t began = books.nowMs();
  auto done = [&](CoverMade::Is is) {
    m.is = is;
    m.ms = books.nowMs() - began;
    if (is != CoverMade::Is::Made && is != CoverMade::Is::NotSaved) drawn_.insert(b.key);
    return m;
  };
  auto mark = [&](const std::string& name, CoverMade::Is is, const char* why) {
    // Kept so the book is not opened again for nothing; the file says why.
    // A mark that is not written costs a try after the next restart, no more.
    const std::string text = std::string(why) + "\n";
    if (books.writeCache(kCoversFolder, name, reinterpret_cast<const uint8_t*>(text.data()), text.size()))
      names_.push_back(name);
    return done(is);
  };
  std::unique_ptr<book::Source> src = books.open(b.file);
  book::Book bk;
  if (!src || !bk.open(*src)) return done(CoverMade::Is::Failed);
  const std::string path = bk.coverPath();
  m.source = bk.coverSource();
  if (path.empty()) return mark(noCoverFileName(b.key), CoverMade::Is::None, "no cover named");
  store::Text bytes;
  if (!bk.readFile(path, bytes, book::kMaxCoverBytes)) return done(CoverMade::Is::Failed);
  m.bytes = bytes.size();
  const uint8_t* data = reinterpret_cast<const uint8_t*>(bytes.data());
  m.format = picture::formatOf(data, bytes.size());
  picture::Bitmap pic;
  m.result = picture::render(data, bytes.size(), w_, h_, picture::Fit::Fill, 1, pic, &m.info);
  bytes.clear();
  bytes.shrink_to_fit();
  if (m.result == picture::Result::NoMemory) return done(CoverMade::Is::Failed);
  if (m.result != picture::Result::Ok)
    return mark(badCoverFileName(b.key, picture::formatName(m.format)), CoverMade::Is::Bad, picture::resultName(m.result));
  size_t len = 0;
  const picture::Bytes file = picture::writeBmp(pic, len);
  const std::string name = coverFileName(b.key, w_, h_);
  const bool saved = file && books.writeCache(kCoversFolder, name, file.get(), len);
  if (saved) {
    names_.push_back(name);
    made_.insert(b.key);
  }
  held_[b.key] = std::move(pic);
  return done(saved ? CoverMade::Is::Made : CoverMade::Is::NotSaved);
}

void ReaderCovers::keepOnly(const std::vector<uint32_t>& keys) {
  for (auto it = held_.begin(); it != held_.end();)
    it = std::find(keys.begin(), keys.end(), it->first) == keys.end() ? held_.erase(it) : std::next(it);
}

}  // namespace ui
