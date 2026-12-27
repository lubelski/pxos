#include "reader_pictures.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace ui {

namespace {

std::string hex8(uint32_t v) {
  char s[9];
  std::snprintf(s, sizeof(s), "%08lx", static_cast<unsigned long>(v));
  return s;
}

bool isHex8(const std::string& s, size_t at) {
  if (s.size() < at + 8) return false;
  for (size_t i = at; i < at + 8; ++i)
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
  return true;
}

// The bytes picture::writeBmp() gives a 1-bit picture of w x h: its
// headers and palette, and rows padded to four bytes.
size_t bmpBytes(int w, int h) { return 62 + static_cast<size_t>((w + 31) / 32 * 4) * static_cast<size_t>(h); }

// What a file of the book's takes, by its name: a picture's size, or a
// mark's few bytes.
size_t fileBytes(const std::string& name) {
  int w = 0, h = 0;
  if (name.size() > 18 && std::sscanf(name.c_str() + 18, "%dx%d.bmp", &w, &h) == 2 && w > 0 && h > 0)
    return bmpBytes(w, h);
  return 16;
}

}  // namespace

uint32_t picturePathKey(std::string_view path) {
  uint32_t h = 2166136261u;
  for (const char c : path) {
    h ^= static_cast<uint8_t>(c);
    h *= 16777619u;
  }
  return h;
}

std::string pictureFileName(uint32_t book, uint32_t path, int w, int h) {
  char s[48];
  std::snprintf(s, sizeof(s), "%08lx-%08lx-%dx%d.bmp", static_cast<unsigned long>(book), static_cast<unsigned long>(path),
                w, h);
  return s;
}

std::string badPictureFileName(uint32_t book, uint32_t path) { return hex8(book) + "-" + hex8(path) + "-bad"; }

bool pictureFileBook(const std::string& name, uint32_t& key) {
  if (!isHex8(name, 0) || name.size() < 18 || name[8] != '-' || !isHex8(name, 9) || name[17] != '-') return false;
  const std::string rest = name.substr(18);
  if (rest != "bad" && (rest.size() < 8 || rest.compare(rest.size() - 4, 4, ".bmp") != 0)) return false;
  key = static_cast<uint32_t>(std::strtoul(name.substr(0, 8).c_str(), nullptr, 16));
  return true;
}

const char* pictureMadeName(PictureMade::Is is) {
  switch (is) {
    case PictureMade::Is::Made:
      return "made";
    case PictureMade::Is::NotSaved:
      return "not_saved";
    case PictureMade::Is::Bad:
      return "bad";
    case PictureMade::Is::Failed:
      return "failed";
    case PictureMade::Is::Stopped:
      return "stopped";
  }
  return "?";
}

void ReaderPictures::setBook(book::Books& books, uint32_t key) {
  if (listed_ && key == book_) return;
  forget();
  book_ = key;
  if (!books.ready()) return;  // listed when the card is back
  std::vector<std::string> names;
  books.listCache(kPicturesFolder, names);  // none: no folder yet, or it does not read
  const std::string mine = hex8(key) + "-";
  for (const std::string& n : names) {
    uint32_t k = 0;
    if (pictureFileBook(n, k) && k == key) {
      names_.insert(n);
      bookBytes_ += fileBytes(n);
    }
  }
  listed_ = true;
}

void ReaderPictures::forget() {
  ++generation_;
  fresh_ = 0;
  book_ = 0;
  listed_ = false;
  names_.clear();
  bookBytes_ = 0;
  failed_.clear();
  notKept_.clear();
  held_.clear();
}

bool ReaderPictures::cached(std::string_view path, int w, int h) const {
  const uint32_t p = picturePathKey(path);
  const PictureKey key{p, w, h};
  return names_.count(pictureFileName(book_, p, w, h)) || names_.count(badPictureFileName(book_, p)) ||
         failed_.count(key) || notKept_.count(key) || held_.count(key);
}

ReaderPictures::Look ReaderPictures::look(book::Books& books, std::string_view path, int w, int h,
                                          const picture::Bitmap*& out) {
  out = nullptr;
  const PictureKey key{picturePathKey(path), w, h};
  if (const auto it = held_.find(key); it != held_.end()) {
    out = &it->second;
    return Look::Picture;
  }
  if (names_.count(badPictureFileName(book_, key.path)) || failed_.count(key)) return Look::Bad;
  if (!listed_) return Look::Wanted;
  const std::string name = pictureFileName(book_, key.path, w, h);
  if (!names_.count(name) || !books.ready()) return Look::Wanted;
  std::vector<uint8_t> file;
  picture::Bitmap b;
  if (books.readCache(kPicturesFolder, name, file) && picture::readBmp(file.data(), file.size(), w, h, b) &&
      b.bits == 1) {
    out = &(held_[key] = std::move(b));
    return Look::Picture;
  }
  // Cut short, or not a picture: made again.
  names_.erase(name);
  return Look::Wanted;
}

namespace {

bool stopped(const picture::KeepGoing* keepGoing) { return keepGoing && !(*keepGoing)(); }

}  // namespace

PictureMade makeBookPicture(book::Books& books, const std::string& file, const book::ZipEntry& entry, uint32_t book,
                            uint32_t path, int w, int h, bool room, picture::Bitmap& pic, std::string& kept,
                            const picture::KeepGoing* stop) {
  PictureMade m;
  kept.clear();
  pic = {};
  const uint32_t began = books.nowMs();
  if (stopped(stop)) {
    m.is = PictureMade::Is::Stopped;
    return m;
  }
  if (!books.ready()) return m;  // Failed, and tried again when the book is opened again
  store::Text bytes;
  {
    std::unique_ptr<book::Source> src = books.open(file);
    if (!src || !book::extractEntry(*src, entry, bytes, book::kMaxPictureBytes)) {
      m.readMs = m.ms = books.nowMs() - began;
      return m;  // Failed
    }
  }
  m.readMs = books.nowMs() - began;
  m.bytes = bytes.size();
  if (stopped(stop)) {
    m.is = PictureMade::Is::Stopped;
    m.ms = books.nowMs() - began;
    return m;
  }
  const uint32_t decodeBegan = books.nowMs();
  m.result = picture::render(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), w, h, picture::Fit::Contain,
                             1, pic, &m.info, stop);
  m.decodeMs = books.nowMs() - decodeBegan;
  bytes.clear();
  bytes.shrink_to_fit();
  if (m.result == picture::Result::Stopped) {
    m.is = PictureMade::Is::Stopped;
    pic = {};
  } else if (m.result == picture::Result::NoMemory) {
    pic = {};  // Failed
  } else if (m.result != picture::Result::Ok) {
    m.is = PictureMade::Is::Bad;
    pic = {};
    const std::string name = badPictureFileName(book, path);
    static const char kWhy[] = "bad\n";
    if (books.writeCache(kPicturesFolder, name, reinterpret_cast<const uint8_t*>(kWhy), sizeof(kWhy) - 1)) kept = name;
  } else {
    m.is = PictureMade::Is::NotSaved;
    if (room) {
      const std::string name = pictureFileName(book, path, w, h);
      size_t len = 0;
      const picture::Bytes bmp = picture::writeBmp(pic, len);
      if (bmp && books.writeCache(kPicturesFolder, name, bmp.get(), len)) {
        kept = name;
        m.is = PictureMade::Is::Made;
      }
    }
  }
  m.ms = books.nowMs() - began;
  return m;
}

bool ReaderPictures::took(uint32_t generation, const PictureKey& key, const PictureMade& m, picture::Bitmap&& pic,
                          const std::string& kept) {
  // Forgotten since (another book, the card listed again): what is in the
  // cache is what the next listing says.
  if (generation != generation_ || m.is == PictureMade::Is::Stopped) return false;
  if (!kept.empty() && names_.insert(kept).second) bookBytes_ += fileBytes(kept);
  switch (m.is) {
    case PictureMade::Is::Failed:
      failed_.insert(key);  // not again until the book is opened again
      return false;
    case PictureMade::Is::Bad:
      // Its mark, listed above; one the card did not take is not tried
      // again until the book is opened again. Drawn as its frame and alt text.
      if (kept.empty()) failed_.insert(key);
      return false;
    case PictureMade::Is::NotSaved:
      notKept_.insert(key);  // not made ahead again
      [[fallthrough]];
    case PictureMade::Is::Made:
      held_[key] = std::move(pic);
      return true;
    case PictureMade::Is::Stopped:
      break;
  }
  return false;
}

bool ReaderPictures::hasRoom(int w, int h) const { return bookBytes_ + bmpBytes(w, h) <= kMaxBookPictureBytes; }

void ReaderPictures::keepOnly(const std::vector<PictureKey>& keep) {
  fresh_ = 0;
  for (auto it = held_.begin(); it != held_.end();)
    it = std::find_if(keep.begin(), keep.end(),
                      [&](const PictureKey& k) { return !(k < it->first) && !(it->first < k); }) == keep.end()
             ? held_.erase(it)
             : std::next(it);
}

int ReaderPictures::prune(book::Books& books, const std::vector<uint32_t>& keys) {
  std::vector<std::string> names;
  if (!books.listCache(kPicturesFolder, names)) return 0;
  const std::set<uint32_t> keep(keys.begin(), keys.end());
  int removed = 0;
  for (const std::string& n : names) {
    uint32_t key = 0;
    if (pictureFileBook(n, key) && !keep.count(key) && books.removeCache(kPicturesFolder, n)) ++removed;
  }
  return removed;
}

}  // namespace ui
