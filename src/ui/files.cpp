#include "files.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "clock.h"
#include "gfx.h"
#include "text.h"

namespace ui {

namespace {

// Room for `want` of a T, keeping the `have` there are. False when there is
// no memory for it.
template <class P>
bool grow(P& p, size_t have, size_t want) {
  using T = typename P::element_type;
  T* bigger = static_cast<T*>(store::bulkAlloc(want * sizeof(T)));
  if (!bigger) return false;
  if (have) std::memcpy(bigger, p.get(), have * sizeof(T));
  p.reset(bigger);
  return true;
}

// The start of the character before byte `i`.
size_t charBefore(const std::string& s, size_t i) {
  if (i > 0) --i;
  while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
  return i;
}

// The next byte of a name with its case taken off: ASCII's letters, and the
// accented ones of Latin-1 (C3 80 to C3 9E, but for the multiplication sign).
int foldedByte(const char* s, size_t i) {
  const int c = static_cast<unsigned char>(s[i]);
  if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
  if (c >= 0x80 && c <= 0x9E && c != 0x97 && i > 0 && static_cast<unsigned char>(s[i - 1]) == 0xC3) return c + 0x20;
  return c;
}

class Reading : public storage::FolderEntries {
 public:
  Reading(FileList& out, const storage::CardFolders& clock, bool hidden)
      : out_(out), clock_(clock), start_(clock.nowMs()), hidden_(hidden) {}
  bool take(const storage::FolderEntry& e) override {
    if (!std::strcmp(e.name, ".") || !std::strcmp(e.name, "..")) return true;
    if (clock_.nowMs() - start_ >= kFolderReadMs) return !(out_.more = true);
    if (!hidden_ && (e.hidden || e.name[0] == '.')) {
      ++out_.hidden;
      return true;
    }
    return out_.add(e) || !(out_.more = true);
  }

 private:
  FileList& out_;
  const storage::CardFolders& clock_;
  uint32_t start_;
  bool hidden_;
};

}  // namespace

int fileNameOrder(const char* a, const char* b) {
  for (size_t i = 0;; ++i) {
    const int x = foldedByte(a, i), y = foldedByte(b, i);
    if (x != y) return x - y;
    if (x == 0) return 0;
  }
}

// --- A folder -----------------------------------------------------------------

bool FileList::add(const storage::FolderEntry& e) {
  const size_t n = std::strlen(e.name) + 1;
  if (count_ >= kMaxFiles || nameBytes_ + n > kMaxFileNames) return false;
  if (count_ == capacity_) {
    const int want = std::min(kMaxFiles, capacity_ ? capacity_ * 2 : 64);
    if (!grow(files_, static_cast<size_t>(count_), static_cast<size_t>(want))) return false;
    capacity_ = want;
  }
  if (nameBytes_ + n > nameCapacity_) {
    const size_t want = std::min(kMaxFileNames, std::max(nameCapacity_ * 2, size_t{4096}));
    if (!grow(names_, nameBytes_, want)) return false;
    nameCapacity_ = want;
  }
  std::memcpy(names_.get() + nameBytes_, e.name, n);
  files_.get()[count_++] = {static_cast<uint32_t>(nameBytes_), e.bytes, e.date, e.time, e.folder};
  nameBytes_ += n;
  folders_ += e.folder ? 1 : 0;
  return true;
}

void FileList::sort() {
  const char* const names = names_.get();
  std::sort(files_.get(), files_.get() + count_, [names](const File& a, const File& b) {
    if (a.folder != b.folder) return a.folder;
    const int order = fileNameOrder(names + a.name, names + b.name);
    return order ? order < 0 : std::strcmp(names + a.name, names + b.name) < 0;
  });
}

int FileList::find(const std::string& name) const {
  for (int i = 0; i < count_; ++i)
    if (name == this->name(i)) return i;
  return -1;
}

bool FileList::sameAs(const FileList& o) const {
  if (count_ != o.count_ || more != o.more) return false;
  for (int i = 0; i < count_; ++i) {
    const File &a = at(i), &b = o.at(i);
    if (a.folder != b.folder || a.bytes != b.bytes || std::strcmp(name(i), o.name(i)) != 0) return false;
  }
  return true;
}

storage::FolderRead CardFiles::list(const std::string& path, bool hidden, FileList& out) {
  std::lock_guard<std::mutex> g(lock_);
  if (at() != CardAt::In || !mounted()) return storage::FolderRead::Failed;
  const uint32_t start = folders_.nowMs();
  Reading reading(out, folders_, hidden);
  const storage::FolderRead r = folders_.readFolder(path.c_str(), reading);
  out.sort();
  out.ms = folders_.nowMs() - start;
  return r;
}

// --- Paths --------------------------------------------------------------------

std::string folderInside(const std::string& path, const std::string& name) {
  return path == "/" ? path + name : path + "/" + name;
}

std::string folderAbove(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == 0 || slash == std::string::npos ? "/" : path.substr(0, slash);
}

std::string folderNameOf(const std::string& path) { return path.substr(path.find_last_of('/') + 1); }

int folderDepth(const std::string& path) {
  return path == "/" ? 0 : static_cast<int>(std::count(path.begin(), path.end(), '/'));
}

// --- Words --------------------------------------------------------------------

std::string fitFileName(const Font& f, const std::string& name, int width) {
  if (Surface::textWidth(f, name.c_str()) <= width) return name;
  size_t end = name.size();  // the ending: eight characters
  for (int k = 0; k < 8; ++k) end = charBefore(name, end);
  for (const std::string& tail : {"…" + name.substr(end), std::string("…")}) {
    // The most of the beginning that fits with it. A name may be 255
    // characters, and a screen of them is drawn at once, so this halves.
    size_t low = 0, high = end;
    while (low < high) {
      const size_t mid = (low + high + 1) / 2;
      if (Surface::textWidth(f, (name.substr(0, mid) + tail).c_str()) <= width) {
        low = mid;
      } else {
        high = mid - 1;
      }
    }
    if ((static_cast<unsigned char>(name[low]) & 0xC0) == 0x80) low = charBefore(name, low);
    if (low > 0) return name.substr(0, low) + tail;
  }
  return "…";
}

std::string fitFolderPath(const Font& f, const std::string& path, int width) {
  if (Surface::textWidth(f, path.c_str()) <= width) return path;
  for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1)) {
    const std::string cut = "…" + path.substr(at);
    if (Surface::textWidth(f, cut.c_str()) <= width) return cut;
  }
  return fitFileName(f, (folderDepth(path) > 1 ? "…/" : "/") + folderNameOf(path), width);
}

std::string fileSizeText(uint32_t bytes) {
  char out[24];
  constexpr uint64_t kK = 1024, kM = kK * 1024, kG = kM * 1024;
  if (bytes < kK) {
    std::snprintf(out, sizeof(out), bytes == 1 ? "%u byte" : "%u bytes", static_cast<unsigned>(bytes));
  } else if (bytes < kM) {
    std::snprintf(out, sizeof(out), "%u KB", static_cast<unsigned>(bytes / kK));
  } else {
    const bool gb = bytes >= kG;
    const auto tenths = static_cast<unsigned>(uint64_t{bytes} * 10 / (gb ? kG : kM));
    std::snprintf(out, sizeof(out), "%u.%u %s", tenths / 10, tenths % 10, gb ? "GB" : "MB");
  }
  return out;
}

std::string fileDateText(uint16_t date, uint16_t time, TimeFormat f) {
  // FAT's years are from 1980, and its first day is what something with no
  // clock writes.
  const DateTime t = {1980 + (date >> 9), date >> 5 & 15, date & 31, time >> 11, time >> 5 & 63, 0};
  if (date <= 0x21 || t.month < 1 || t.month > 12 || t.day < 1 || t.hour > 23 || t.minute > 59) return "";
  char clock[16], out[40];
  formatTime(t, f, clock, sizeof(clock));
  std::snprintf(out, sizeof(out), "%d %s %d, %s", t.day, monthAbbrev(t.month), t.year, clock);
  return out;
}

bool fileIsText(const std::string& name) {
  const size_t dot = name.find_last_of('.');
  if (dot == std::string::npos) return false;
  std::string end = name.substr(dot + 1);
  for (char& c : end) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const char* t : {"txt", "md", "epub", "csv", "log", "htm", "html", "json", "lua"})
    if (end == t) return true;
  return false;
}

FileDetails layoutFileDetails(const FileWords& says, const Font& body, const Font& bold, const LineLayout& l, int width,
                              int most) {
  FileDetails d;
  for (int fit = 0; fit < 3; ++fit) {
    const LineLayout t = fit == 2 ? fonts::lineLayout(FontFamily::Compact) : l;
    d.text = fit == 2 ? &fonts::compact::kStandard : &body;
    d.label = fit == 2 ? &fonts::compact::kBold : &bold;
    d.line = t.line;
    d.labelRight = 0;
    for (const auto& [label, words] : says) d.labelRight = std::max(d.labelRight, Surface::textWidth(*d.label, label));
    d.textX = d.labelRight + t.px(20);
    const int gap = t.px(18);
    d.rows.clear();
    d.height = -gap;
    for (const auto& [label, words] : says) {
      FileDetails::Row row = {label, d.height + gap, {}};
      if (fit >= 1 && d.rows.size() == 1) {
        row.lines = {fitFolderPath(*d.text, words, width - d.textX)};
      } else if (std::string one = words;
                 std::replace(one.begin(), one.end(), '\n', ' '),
                 Surface::textWidth(*d.text, one.c_str()) <= width - d.textX) {
        row.lines = {one};
      } else {
        std::vector<TextLine> lines;
        wrapText(*d.text, words, width - d.textX, lines);
        for (const TextLine& w : lines)
          row.lines.push_back(words.substr(static_cast<size_t>(w.start), static_cast<size_t>(w.end - w.start)));
      }
      d.height = row.top + static_cast<int>(row.lines.size()) * d.line;
      d.rows.push_back(std::move(row));
    }
    if (d.height <= most) return d;
  }
  FileDetails::Row& name = d.rows[0];
  const int over = std::min(static_cast<int>(name.lines.size()) - 1, (d.height - most + d.line - 1) / d.line);
  if (over <= 0) return d;
  name.lines.resize(name.lines.size() - static_cast<size_t>(over));
  name.lines.back() += "…";
  for (size_t k = 1; k < d.rows.size(); ++k) d.rows[k].top -= over * d.line;
  d.height -= over * d.line;
  d.whole = false;
  return d;
}

}  // namespace ui
