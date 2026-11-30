#include "memos.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ui {

namespace {

constexpr uint8_t kMemoMagic[4] = {'X', '4', 'M', 'O'};
constexpr uint8_t kBookMagic[4] = {'X', '4', 'M', 'B'};
constexpr uint8_t kBookFormatVersion = 1;
constexpr const char* kBookRecord = "memos";
constexpr const char* kMemoPrefix = "memo-";
constexpr size_t kMemoHeader = 4 + 1 + 4 + 4;
constexpr size_t kBookBytes = 4 + 1 + 4 + 4;

// Placeholder content only, from the design's page "Keyboard and Memos".
constexpr const char* kSeeds[] = {
    "Grocery list\nMilk, eggs, bread\nApples, coffee beans\nRice\nOlive oil\nTea\nOat milk\nBananas, lemons: 6",
    "Book ideas\nA lighthouse keeper who collects letters\nA map of a city that does not exist",
    "Packing for the trip\nPassport, tickets\nCharger and cable\nTwo shirts\nRain jacket\nWalking shoes\n"
    "Toothbrush\nBook for the train\nSnacks\nWater bottle\nNotebook\nPens\nSunglasses\nHat\nSpare socks\n"
    "Umbrella\nSmall towel\nMap of the old town\nPhone numbers\nGift for the host\nKeys to leave with a "
    "neighbour\nTravel adapter\nReading glasses\nSun cream",
    "Sample memo\nTap the text to type. Done closes the keyboard and saves.",
    "Gift ideas\nScarf\nBoard game\nA good pen",
    "Meeting notes\nAgenda first, then actions\nNext meeting on Thursday",
    "Garden plan\nTomatoes by the fence\nHerbs in the window box",
    "Recipes to try\nLentil soup\nLemon cake",
    "Car service dates\nOil change in March\nTyres in October",
};
constexpr int kSeedCount = sizeof(kSeeds) / sizeof(kSeeds[0]);

bool parseRecordId(const std::string& name, uint32_t& id) {
  const size_t n = std::strlen(kMemoPrefix);
  if (name.size() != n + 8 || name.compare(0, n, kMemoPrefix) != 0) return false;
  uint32_t v = 0;
  for (size_t i = n; i < name.size(); ++i) {
    const char c = name[i];
    int d;
    if (c >= '0' && c <= '9') {
      d = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      d = c - 'a' + 10;
    } else {
      return false;
    }
    v = v << 4 | static_cast<uint32_t>(d);
  }
  if (v == 0) return false;
  id = v;
  return true;
}

}  // namespace

std::string memoRecordName(uint32_t id) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%s%08lx", kMemoPrefix, static_cast<unsigned long>(id));
  return buf;
}

void encodeMemo(const Memo& m, std::vector<uint8_t>& out) {
  out.clear();
  out.insert(out.end(), kMemoMagic, kMemoMagic + 4);
  out.push_back(kMemoFormatVersion);
  putU32(out, m.id);
  putU32(out, static_cast<uint32_t>(m.text.size()));
  out.insert(out.end(), m.text.begin(), m.text.end());
  putU32(out, crc32(out.data(), out.size()));
}

bool decodeMemo(const uint8_t* in, size_t len, Memo& out) {
  if (len < kMemoHeader + 4 || std::memcmp(in, kMemoMagic, 4) != 0 || in[4] != kMemoFormatVersion) return false;
  const uint32_t textLen = getU32(in + 9);
  if (textLen != len - kMemoHeader - 4) return false;
  if (getU32(in + len - 4) != crc32(in, len - 4)) return false;
  Memo m;
  m.id = getU32(in + 5);
  if (m.id == 0) return false;
  m.text.assign(reinterpret_cast<const char*>(in + kMemoHeader), textLen);
  out = m;
  return true;
}

int seedMemoCount() { return kSeedCount; }
const char* seedMemoText(int i) { return kSeeds[i]; }

MemoBook::LoadReport MemoBook::load() {
  LoadReport r;
  memos_.clear();
  nextId_ = 1;
  std::vector<std::string> names;
  r.storeOk = store_ && store_->list(names);
  bool haveBook = false;
  if (r.storeOk) {
    std::vector<uint8_t> bytes;
    for (const std::string& name : names) {
      if (name == kBookRecord) {
        haveBook = true;
        if (store_->read(name, bytes) && bytes.size() == kBookBytes && std::memcmp(bytes.data(), kBookMagic, 4) == 0 &&
            bytes[4] == kBookFormatVersion && getU32(bytes.data() + 9) == crc32(bytes.data(), 9)) {
          nextId_ = std::max(nextId_, getU32(bytes.data() + 5));
        }
        continue;
      }
      uint32_t id;
      if (!parseRecordId(name, id)) continue;  // another app's record, or a leftover
      Memo m;
      if (!store_->read(name, bytes) || !decodeMemo(bytes.data(), bytes.size(), m) || m.id != id) {
        ++r.damaged;
        continue;
      }
      memos_.push_back(std::move(m));
    }
  }
  std::sort(memos_.begin(), memos_.end(), [](const Memo& a, const Memo& b) { return a.id < b.id; });
  for (const Memo& m : memos_) nextId_ = std::max(nextId_, m.id + 1);
  r.loaded = count();

  // A first run, or no store at all: the placeholders, as ordinary memos.
  if (!haveBook && memos_.empty() && r.damaged == 0) {
    for (int i = 0; i < kSeedCount; ++i) {
      Memo m;
      m.id = nextId_++;
      m.text = kSeeds[i];
      if (r.storeOk) writeMemo(m);
      memos_.push_back(std::move(m));
    }
    r.seeded = true;
  }
  if (r.storeOk && !haveBook) writeBook();
  return r;
}

int MemoBook::indexOf(uint32_t id) const {
  for (int i = 0; i < count(); ++i)
    if (memos_[static_cast<size_t>(i)].id == id) return i;
  return -1;
}

int MemoBook::save(uint32_t id, const std::string& text, bool& stored) {
  int i = id ? indexOf(id) : -1;
  if (i < 0) {
    Memo m;
    m.id = nextId_++;
    memos_.push_back(std::move(m));
    i = count() - 1;
    // The next id is written before the memo, so a restart never gives the
    // same id to two memos.
    writeBook();
  }
  Memo& m = memos_[static_cast<size_t>(i)];
  m.text = text;
  stored = writeMemo(m);
  return i;
}

bool MemoBook::remove(uint32_t id) {
  const int i = indexOf(id);
  if (i < 0) return true;
  memos_.erase(memos_.begin() + i);
  return !store_ || store_->remove(memoRecordName(id));
}

bool MemoBook::writeBook() {
  if (!store_) return true;
  std::vector<uint8_t> out(kBookMagic, kBookMagic + 4);
  out.push_back(kBookFormatVersion);
  putU32(out, nextId_);
  putU32(out, crc32(out.data(), out.size()));
  return store_->write(kBookRecord, out.data(), out.size());
}

bool MemoBook::writeMemo(const Memo& m) {
  if (!store_) return true;
  std::vector<uint8_t> out;
  encodeMemo(m, out);
  return store_->write(memoRecordName(m.id), out.data(), out.size());
}

}  // namespace ui
