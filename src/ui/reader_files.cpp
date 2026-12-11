#include "reader_files.h"

#include <algorithm>
#include <cstring>

#include "records.h"

namespace ui {

namespace {

// Both files: four letters, the version, how many, what they are, and a
// CRC-32 of all before it.
constexpr char kPlacesMagic[4] = {'X', '4', 'R', 'P'}, kTitlesMagic[4] = {'X', '4', 'R', 'T'};
constexpr uint8_t kVersion = 1;
constexpr size_t kHeader = 4 + 1 + 2, kCrc = 4, kPlaceBytes = 4 + 4 + 2;

void putU16(std::vector<uint8_t>& out, size_t v) {
  out.push_back(static_cast<uint8_t>(v));
  out.push_back(static_cast<uint8_t>(v >> 8));
}
uint16_t getU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

std::vector<uint8_t> header(const char* magic, size_t count) {
  std::vector<uint8_t> out(magic, magic + 4);
  out.push_back(kVersion);
  putU16(out, count);
  return out;
}
void putCrc(std::vector<uint8_t>& out) { putU32(out, crc32(out.data(), out.size())); }

// How many it says it holds, or -1 for bytes that are not such a file.
int countOf(const std::vector<uint8_t>& b, const char* magic) {
  if (b.size() < kHeader + kCrc || std::memcmp(b.data(), magic, 4) != 0 || b[4] != kVersion) return -1;
  if (getU32(b.data() + b.size() - kCrc) != crc32(b.data(), b.size() - kCrc)) return -1;
  return getU16(b.data() + 5);
}

// `s`, cut at the start of a character to what the file holds of it.
std::string cut(const std::string& s) {
  size_t n = std::min(s.size(), kMaxTitleBytes);
  while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
  return s.substr(0, n);
}

}  // namespace

const ReaderKept* ReaderPlaces::find(uint32_t key) const {
  for (const ReaderKept& b : books_)
    if (b.key == key) return &b;
  return nullptr;
}

int ReaderPlaces::since(uint32_t key) const {
  const ReaderKept* b = find(key);
  return b ? static_cast<int>(b - books_.data()) : count();
}

bool ReaderPlaces::put(const ReaderKept& book) {
  if (book.key == 0 || (!books_.empty() && books_.front() == book)) return false;
  for (size_t i = 0; i < books_.size(); ++i)
    if (books_[i].key == book.key) {
      books_.erase(books_.begin() + static_cast<std::ptrdiff_t>(i));
      break;
    }
  books_.insert(books_.begin(), book);
  if (count() > kMost) books_.resize(kMost);
  return true;
}

std::vector<uint8_t> ReaderPlaces::encode() const {
  std::vector<uint8_t> out = header(kPlacesMagic, books_.size());
  for (const ReaderKept& b : books_) {
    putU32(out, b.key);
    putU32(out, b.place);
    putU16(out, b.far);
  }
  putCrc(out);
  return out;
}

bool ReaderPlaces::decode(const std::vector<uint8_t>& bytes) {
  books_.clear();
  const int n = countOf(bytes, kPlacesMagic);
  if (n < 0 || n > kMost || bytes.size() != kHeader + static_cast<size_t>(n) * kPlaceBytes + kCrc) return false;
  const uint8_t* p = bytes.data() + kHeader;
  for (int i = 0; i < n; ++i, p += kPlaceBytes) {
    const ReaderKept b = {getU32(p), getU32(p + 4), getU16(p + 8)};
    if (b.key != 0 && !find(b.key)) books_.push_back(b);
  }
  return true;
}

std::vector<uint8_t> encodeReaderTitles(const ReaderTitles& titles, const std::vector<uint32_t>& listed) {
  std::vector<uint32_t> keys;
  const auto add = [&](uint32_t key) {
    const auto t = titles.find(key);
    if (t != titles.end() && t->second.read && keys.size() < kMostTitles &&
        std::find(keys.begin(), keys.end(), key) == keys.end())
      keys.push_back(key);
  };
  for (const uint32_t key : listed) add(key);
  for (const auto& t : titles) add(t.first);
  std::vector<uint8_t> out = header(kTitlesMagic, keys.size());
  for (const uint32_t key : keys) {
    putU32(out, key);
    const ReaderTitle& t = titles.at(key);
    for (const std::string& s : {cut(t.title), cut(t.author), t.file.size() > kMaxTitleBytes ? "" : t.file}) {
      out.push_back(static_cast<uint8_t>(s.size()));
      out.insert(out.end(), s.begin(), s.end());
    }
  }
  putCrc(out);
  return out;
}

bool decodeReaderTitles(const std::vector<uint8_t>& bytes, ReaderTitles& titles) {
  const int n = countOf(bytes, kTitlesMagic);
  if (n < 0 || static_cast<size_t>(n) > kMostTitles) return false;
  ReaderTitles got;
  size_t at = kHeader;
  const size_t end = bytes.size() - kCrc;
  for (int i = 0; i < n; ++i) {
    if (end - at < 4) return false;
    const uint32_t key = getU32(bytes.data() + at);
    at += 4;
    ReaderTitle t;
    t.read = true;
    for (std::string* s : {&t.title, &t.author, &t.file}) {
      if (at >= end || end - at - 1 < bytes[at]) return false;
      s->assign(reinterpret_cast<const char*>(bytes.data()) + at + 1, bytes[at]);
      at += 1 + static_cast<size_t>(bytes[at]);
    }
    got.emplace(key, std::move(t));
  }
  if (at != end) return false;
  titles.insert(got.begin(), got.end());
  return true;
}

}  // namespace ui
