#include "web_pages.h"

#include <algorithm>
#include <cstdlib>

namespace web {

namespace {

constexpr const char* kMetaHeader = "pxos-web-page 1";
// The most bytes of a sidecar, and of one page read at a time.
constexpr size_t kMaxMetaBytes = 8 * 1024;
constexpr size_t kReadPiece = 32 * 1024;
// The most bytes of one of the Browser's lists.
constexpr size_t kMaxListBytes = 512 * 1024;

bool endsWith(const std::string& s, const char* tail) {
  const size_t n = std::char_traits<char>::length(tail);
  return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

// A value on one line: line ends as spaces.
std::string oneLine(std::string v) {
  for (char& c : v)
    if (c == '\n' || c == '\r') c = ' ';
  return v;
}

std::string path(const std::string& name) { return std::string(kPagesFolder) + "/" + name; }

}  // namespace

std::string metaText(const PageMeta& m) {
  std::string out = kMetaHeader;
  out += "\nurl: " + oneLine(m.url);
  out += "\nfinal-url: " + oneLine(m.finalUrl);
  out += "\ncontent-type: " + oneLine(m.contentType);
  out += "\ntitle: " + oneLine(m.title);
  out += "\nbytes: " + std::to_string(m.bytes);
  out += "\n";
  return out;
}

bool parseMeta(std::string_view text, PageMeta& out) {
  out = PageMeta();
  size_t at = 0;
  bool first = true;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (first) {
      if (line != kMetaHeader) return false;
      first = false;
      continue;
    }
    const size_t colon = line.find(": ");
    if (colon == std::string_view::npos) continue;
    const std::string_view key = line.substr(0, colon), value = line.substr(colon + 2);
    if (key == "url") out.url = value;
    if (key == "final-url") out.finalUrl = value;
    if (key == "content-type") out.contentType = value;
    if (key == "title") out.title = value;
    if (key == "bytes") out.bytes = std::strtoull(std::string(value).c_str(), nullptr, 10);
  }
  return !first;
}

bool isPageName(const std::string& name) {
  if (name.empty() || name[0] == '.' || name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
    return false;
  return !endsWith(name, kMetaSuffix) && !endsWith(name, ".tmp") && !endsWith(name, ".list");
}

bool isListName(const std::string& name) {
  return !name.empty() && name[0] != '.' && name.find('/') == std::string::npos &&
         name.find('\\') == std::string::npos && endsWith(name, ".list");
}

bool CardPages::list(std::vector<PageFile>& out) {
  out.clear();
  if (!ready()) return false;
  std::vector<std::string> names;
  {
    std::lock_guard<std::mutex> g(lock_);
    // A folder that is not there reads as empty and false: no pages yet.
    if (!d_.listFolder(kPagesFolder, names) && !names.empty()) return false;
  }
  std::sort(names.begin(), names.end());
  for (const std::string& n : names) {
    if (!isPageName(n)) continue;
    uint64_t bytes = 0;
    if (size(n, bytes)) out.push_back({n, bytes});
  }
  return true;
}

bool CardPages::size(const std::string& name, uint64_t& bytes) {
  if (!ready() || !isPageName(name)) return false;
  std::lock_guard<std::mutex> g(lock_);
  size_t n = 0;
  if (!d_.fileSize(path(name).c_str(), n)) return false;
  bytes = n;
  return true;
}

const char* CardPages::read(const std::string& name, store::Text& out, size_t max) {
  out.clear();
  if (!ready()) return "no_card";
  uint64_t bytes = 0;
  if (!size(name, bytes)) return "missing";
  if (bytes > max) return "too_large";
  // Asked for first where a failure can be said: the containers built on
  // bulk memory cannot take a refusal back (store/memory.h).
  void* room = store::bulkAlloc(static_cast<size_t>(bytes) + 1);
  if (!room) return "no_memory";
  store::bulkFree(room);
  out.resize(static_cast<size_t>(bytes));
  const std::string p = path(name);
  for (uint64_t at = 0; at < bytes; at += kReadPiece) {
    const size_t n = static_cast<size_t>(std::min<uint64_t>(kReadPiece, bytes - at));
    std::lock_guard<std::mutex> g(lock_);
    if (!ready() || !d_.readAt(p.c_str(), at, reinterpret_cast<uint8_t*>(out.data()) + at, n)) {
      out.clear();
      return "read";
    }
  }
  return "none";
}

bool CardPages::readMeta(const std::string& name, PageMeta& out) {
  out = PageMeta();
  if (!ready() || !isPageName(name)) return false;
  std::vector<uint8_t> bytes;
  {
    std::lock_guard<std::mutex> g(lock_);
    if (!d_.readWhole(path(metaName(name)).c_str(), bytes, kMaxMetaBytes)) return false;
  }
  return parseMeta(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), out);
}

bool CardPages::readList(const char* file, std::string& out, bool& there) {
  out.clear();
  there = false;
  if (!ready() || !isListName(file)) return false;
  std::vector<uint8_t> bytes;
  std::lock_guard<std::mutex> g(lock_);
  const std::string p = path(file);
  size_t n = 0;
  if (!d_.fileSize(p.c_str(), n)) return true;  // none yet
  there = true;
  if (!d_.readWhole(p.c_str(), bytes, kMaxListBytes)) return false;
  out.assign(bytes.begin(), bytes.end());
  return true;
}

bool CardPages::writeList(const char* file, const std::string& text) {
  if (!ready() || !isListName(file)) return false;
  std::lock_guard<std::mutex> g(lock_);
  if (!d_.makeFolder(storage::kCardFolder) || !d_.makeFolder(kPagesFolder)) return false;
  const std::string p = path(file), temp = p + ".tmp";
  d_.removeFile(temp.c_str());
  if (!d_.writeFile(temp.c_str(), reinterpret_cast<const uint8_t*>(text.data()), text.size())) {
    d_.removeFile(temp.c_str());
    return false;
  }
  d_.removeFile(p.c_str());
  return d_.renameFile(temp.c_str(), p.c_str());
}

bool CardPages::remove(const std::string& name) {
  if (!ready() || !isPageName(name)) return false;
  std::lock_guard<std::mutex> g(lock_);
  const std::string p = path(name);
  d_.removeFile(path(metaName(name)).c_str());
  d_.removeFile(p.c_str());
  size_t n = 0;
  return !d_.fileSize(p.c_str(), n);
}

}  // namespace web
