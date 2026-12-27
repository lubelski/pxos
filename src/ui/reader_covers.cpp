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
std::string grayCoverFileName(uint32_t key, int w, int h) {
  return hexKey(key) + "-" + std::to_string(w) + "x" + std::to_string(h) + "-gray.bmp";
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
    case CoverMade::Is::Cached:
      return "cached";
    case CoverMade::Is::Stopped:
      return "stopped";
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
  // A GIF marked bad before GIF was read ("unsupported") is tried again:
  // its mark goes. One marked since was read, and stays.
  std::vector<std::string> kept;
  for (const std::string& n : names_) {
    std::vector<uint8_t> why;
    if (endsWith(n, "-bad-gif") && books.readCache(kCoversFolder, n, why) &&
        std::string(why.begin(), why.end()).rfind("unsupported", 0) == 0 && books.removeCache(kCoversFolder, n))
      continue;
    kept.push_back(n);
  }
  names_.swap(kept);
  ++listing_;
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
  ++listing_;
  fresh_ = 0;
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

namespace {

bool stopped(const picture::KeepGoing* keepGoing) { return keepGoing && !(*keepGoing)(); }

// Opens `file`, finds its cover picture, and makes it at w x h into `pic`:
// Made (in `pic`, not yet kept), None, Bad, Failed or Stopped, with what
// the log says. With `gray`, the same picture in 2 bits too, from the same
// bytes; left empty when it cannot be made.
CoverMade coverPicture(book::Books& books, const std::string& file, int w, int h, picture::Bitmap& pic,
                       picture::Bitmap* gray, const picture::KeepGoing* stop) {
  CoverMade m;
  m.is = CoverMade::Is::Stopped;
  if (stopped(stop)) return m;
  m.is = CoverMade::Is::Failed;
  std::unique_ptr<book::Source> src = books.open(file);
  book::Book bk;
  if (!src || !bk.open(*src)) return m;  // Failed
  const std::string path = bk.coverPath();
  m.source = bk.coverSource();
  if (path.empty()) {
    m.is = CoverMade::Is::None;
    return m;
  }
  store::Text bytes;
  if (stopped(stop)) {
    m.is = CoverMade::Is::Stopped;
    return m;
  }
  if (!bk.readFile(path, bytes, book::kMaxCoverBytes)) return m;  // Failed
  m.bytes = bytes.size();
  const uint8_t* data = reinterpret_cast<const uint8_t*>(bytes.data());
  m.format = picture::formatOf(data, bytes.size());
  m.result = picture::render(data, bytes.size(), w, h, picture::Fit::Fill, 1, pic, &m.info, stop);
  if (m.result == picture::Result::NoMemory) return m;  // Failed
  if (m.result == picture::Result::Stopped) {
    m.is = CoverMade::Is::Stopped;
    return m;
  }
  m.is = m.result == picture::Result::Ok ? CoverMade::Is::Made : CoverMade::Is::Bad;
  // A 2-bit one stopped is had no more than one with no memory for it.
  if (gray && m.is == CoverMade::Is::Made)
    m.gray = picture::render(data, bytes.size(), w, h, picture::Fit::Fill, 2, *gray, nullptr, stop) ==
             picture::Result::Ok;
  return m;
}

// Kept so the book is not opened again for nothing; the file says why. A
// mark that is not written costs a try after the next restart, no more.
bool writeMark(book::Books& books, const std::string& name, const char* why) {
  const std::string text = std::string(why) + "\n";
  return books.writeCache(kCoversFolder, name, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

// Its mark's name, for a None or Bad cover.
std::string markName(uint32_t key, const CoverMade& m) {
  return m.is == CoverMade::Is::None ? noCoverFileName(key) : badCoverFileName(key, picture::formatName(m.format));
}
const char* markWhy(const CoverMade& m) {
  return m.is == CoverMade::Is::None ? "no cover named" : picture::resultName(m.result);
}

// The BMP of `pic` written as `name`; false when it was not.
bool writePicture(book::Books& books, const std::string& name, const picture::Bitmap& pic) {
  size_t len = 0;
  const picture::Bytes file = picture::writeBmp(pic, len);
  return file && books.writeCache(kCoversFolder, name, file.get(), len);
}

}  // namespace

CoverMade makeCover(book::Books& books, const std::string& file, uint32_t key, int w, int h, picture::Bitmap& pic,
                    std::string& kept, const picture::KeepGoing* stop) {
  kept.clear();
  pic = {};
  if (!books.ready()) return {};  // Failed, and tried again when the card is back
  const uint32_t began = books.nowMs();
  CoverMade m = coverPicture(books, file, w, h, pic, nullptr, stop);
  if (m.is == CoverMade::Is::None || m.is == CoverMade::Is::Bad) {
    const std::string name = markName(key, m);
    if (writeMark(books, name, markWhy(m))) kept = name;
  } else if (m.is == CoverMade::Is::Made) {
    const std::string name = coverFileName(key, w, h);
    if (writePicture(books, name, pic))
      kept = name;
    else
      m.is = CoverMade::Is::NotSaved;
  }
  m.ms = books.nowMs() - began;
  return m;
}

bool ReaderCovers::took(uint32_t key, int w, int h, uint32_t listing, const CoverMade& m, picture::Bitmap&& pic,
                        const std::string& kept) {
  // The folder read again since (another card, perhaps): what is in it is
  // what that listing says.
  if (listing != listing_ || m.is == CoverMade::Is::Stopped) return false;
  if (!kept.empty()) names_.push_back(kept);
  if (w != w_ || h != h_) return false;  // for another size: found when that size is set again
  if (m.is == CoverMade::Is::Made || m.is == CoverMade::Is::NotSaved) {
    if (m.is == CoverMade::Is::Made && !kept.empty()) made_.insert(key);
    held_[key] = std::move(pic);
    return true;
  }
  drawn_.insert(key);
  return false;
}

CoverMade ReaderCovers::make(book::Books& books, const ReaderShelfBook& b) {
  if (!books.ready()) return {};  // Failed, and tried again when the card is back
  picture::Bitmap pic;
  std::string kept;
  const CoverMade m = makeCover(books, b.file, b.key, w_, h_, pic, kept);
  took(b.key, w_, h_, listing_, m, std::move(pic), kept);
  return m;
}

CoverMade readOrMakeCover(book::Books& books, const std::string& file, uint32_t key, int w, int h,
                          picture::Bitmap& out, picture::Bitmap* gray, const picture::KeepGoing* stop) {
  CoverMade m;
  if (!books.ready()) return m;
  const uint32_t began = books.nowMs();
  const std::string name = coverFileName(key, w, h), grayName = grayCoverFileName(key, w, h);
  std::vector<uint8_t> bytes, grayBytes;
  const bool one = books.readCache(kCoversFolder, name, bytes) &&
                   picture::readBmp(bytes.data(), bytes.size(), w, h, out) && out.bits == 1;
  const bool two = !gray || (books.readCache(kCoversFolder, grayName, grayBytes) &&
                             picture::readBmp(grayBytes.data(), grayBytes.size(), w, h, *gray) && gray->bits == 2);
  if (one && two) {
    m.is = CoverMade::Is::Cached;
    m.bytes = bytes.size();
    m.gray = gray != nullptr;
    m.ms = books.nowMs() - began;
    return m;
  }
  out = {};
  if (gray) *gray = {};
  // The library's marks: a book with none, or a bad one, is not opened.
  std::vector<std::string> names;
  books.listCache(kCoversFolder, names);
  const std::string none = noCoverFileName(key), bad = hexKey(key) + "-bad-";
  for (const std::string& n : names) {
    if (n == none) m.is = CoverMade::Is::None;
    if (n.rfind(bad, 0) == 0) m.is = CoverMade::Is::Bad;
  }
  if (m.is == CoverMade::Is::None || m.is == CoverMade::Is::Bad) {
    m.source = "cache";
    m.ms = books.nowMs() - began;
    return m;
  }
  picture::Bitmap pic;
  m = coverPicture(books, file, w, h, pic, gray, stop);
  if (m.is == CoverMade::Is::None || m.is == CoverMade::Is::Bad) {
    writeMark(books, markName(key, m), markWhy(m));
  } else if (m.is == CoverMade::Is::Made) {
    // The 1-bit file last: the cache has it only when both were written.
    const bool grayKept = !m.gray || writePicture(books, grayName, *gray);
    if (!grayKept || !writePicture(books, name, pic)) m.is = CoverMade::Is::NotSaved;
    out = std::move(pic);
  }
  m.ms = books.nowMs() - began;
  return m;
}

void ReaderCovers::keepOnly(const std::vector<uint32_t>& keys) {
  fresh_ = 0;
  for (auto it = held_.begin(); it != held_.end();)
    it = std::find(keys.begin(), keys.end(), it->first) == keys.end() ? held_.erase(it) : std::next(it);
}

// --- Off the UI's loop -----------------------------------------------------------------

bool CoverWork::start(book::Books& books, CoverJob job) {
  if (busy()) return false;
  books_ = &books;
  job_ = std::move(job);
  result_ = {};
  stop_ = false;
  state_ = State::Waiting;
  return true;
}

bool CoverWork::keepGoing(void* self) {
  CoverWork& w = *static_cast<CoverWork*>(self);
  if (w.yield_ && w.books_->nowMs() - w.yieldedMs_ >= kYieldEveryMs) {
    w.yield_();
    w.yieldedMs_ = w.books_->nowMs();
  }
  return !w.stop_.load();
}

bool CoverWork::work() {
  State waiting = State::Waiting;
  if (!state_.compare_exchange_strong(waiting, State::Running)) return false;
  CoverResult& r = result_;
  yieldedMs_ = books_->nowMs();
  const picture::KeepGoing going{keepGoing, this};
  switch (job_.kind) {
    case CoverJob::Kind::Sleep:
      r.made = readOrMakeCover(*books_, job_.file, job_.key, job_.w, job_.h, r.pic, &r.gray, &going);
      break;
    case CoverJob::Kind::Library:
      r.made = makeCover(*books_, job_.file, job_.key, job_.w, job_.h, r.pic, r.kept, &going);
      break;
    case CoverJob::Kind::Text:
      r.text = makeBookPicture(*books_, job_.file, job_.entry, job_.key, job_.path, job_.w, job_.h, job_.room, r.pic,
                                  r.kept, &going);
      break;
  }
  r.stackFree = stackFree_ ? stackFree_() : 0;
  // Asked to stop after its last step, it says what it made all the same:
  // the file is in the cache, and the App decides what to show of it.
  state_ = State::Done;
  return true;
}

bool CoverWork::take(CoverResult& out) {
  if (state_.load() != State::Done) return false;
  out = std::move(result_);
  out.job = job_;
  result_ = {};
  state_ = State::Idle;
  return true;
}

}  // namespace ui
