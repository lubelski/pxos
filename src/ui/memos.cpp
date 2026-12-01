#include "memos.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace ui {

namespace {

constexpr uint8_t kMemoMagic[4] = {'X', '4', 'M', 'O'};
constexpr const char* kBookRecord = "memos";
constexpr const char* kMemoPrefix = "memo-";
constexpr size_t kMemoHeader = 4 + 1 + 4 + 4;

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

std::string memoTitle(std::string_view text) { return std::string(text.substr(0, text.find('\n'))); }

store::AppRules memoRules() {
  store::AppRules r;
  r.label = "Memos";
  r.one = "memo";
  r.many = "memos";
  r.v = kMemoRecordVersion;
  r.maxBody = kMemoMaxBytes;
  r.title = memoTitle;
  return r;
}

MemoBook::MemoBook(store::Collection* memos, RecordStore* legacy, store::LogFn log)
    : own_("memos", nullptr), memos_(memos ? memos : &own_), legacy_(legacy), log_(log) {}

const char* const kFontStyleNames[kMemoFontCount] = {"Standard", "Bold", "Large", "Large Bold"};
const AppPrefAlias kOldFontWords[2] = {{"Small", 0}, {"Medium", 0}};

bool upgradeFontPref(uint8_t fromVersion, uint32_t* values, int count) {
  if (fromVersion != 1 || count < 1) return false;
  values[0] = values[0] == 2 ? static_cast<uint32_t>(MemoFont::Large) : static_cast<uint32_t>(MemoFont::Standard);
  return true;
}

namespace {

constexpr const char* kMemoSortNames[kMemoSortCount] = {"Created", "Title", "Last edited"};
constexpr AppPref kMemosPrefList[] = {
    {"font", "Font:", kFontStyleNames, kMemoFontCount, static_cast<uint8_t>(MemoFont::Standard), kOldFontWords, 2},
    {"sort-by", "Sort by:", kMemoSortNames, kMemoSortCount, static_cast<uint8_t>(MemoSort::Created)},
};

// A before b by title, A to Z, ignoring case (ASCII); equal titles keep
// the order they were made in (the sort is stable).
bool titleBefore(std::string_view a, std::string_view b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const int ca = std::tolower(static_cast<unsigned char>(a[i]));
    const int cb = std::tolower(static_cast<unsigned char>(b[i]));
    if (ca != cb) return ca < cb;
  }
  return a.size() < b.size();
}

}  // namespace

const AppPrefsSpec kMemosPrefs = {"memos", "Memos Preferences", 2, kMemosPrefList, 2, AppPrefsKind::Saved,
                                  upgradeFontPref};

void MemoBook::setOrder(MemoSort s) {
  if (s == sort_) return;
  sort_ = s;
  placesValid_ = false;
}

void MemoBook::setFilter(uint32_t category) {
  if (category == filter_) return;
  filter_ = category;
  shownValid_ = false;
}

const std::vector<int>& MemoBook::places() const {
  if (placesValid_ && placesChanges_ == memos_->changes() && placesCount_ == memos_->count()) return places_;
  const int n = memos_->count();
  places_.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) places_[static_cast<size_t>(i)] = i;
  const store::Collection& c = *memos_;
  if (sort_ == MemoSort::Title) {
    std::stable_sort(places_.begin(), places_.end(),
                     [&c](int a, int b) { return titleBefore(std::string_view(c.at(a).title), std::string_view(c.at(b).title)); });
  } else if (sort_ == MemoSort::LastEdited) {
    std::stable_sort(places_.begin(), places_.end(), [&c](int a, int b) { return c.at(a).seq > c.at(b).seq; });
  }
  placesValid_ = true;
  placesChanges_ = memos_->changes();
  placesCount_ = n;
  shownValid_ = false;
  return places_;
}

const std::vector<int>& MemoBook::shown() const {
  const std::vector<int>& all = places();
  if (filter_ == kAllCategories) return all;
  if (shownValid_) return shown_;
  shown_.clear();
  for (int ci : all)
    if (store::categoryOf(memos_->at(ci).fields) == filter_) shown_.push_back(ci);
  shownValid_ = true;
  return shown_;
}

int MemoBook::count() const { return static_cast<int>(shown().size()); }

int MemoBook::indexOf(uint32_t id) const {
  const int ci = memos_->indexOf(id);
  if (ci < 0) return -1;
  if (sort_ == MemoSort::Created && filter_ == kAllCategories) return ci;
  const std::vector<int>& p = shown();
  for (size_t i = 0; i < p.size(); ++i)
    if (p[i] == ci) return static_cast<int>(i);
  return -1;
}

int MemoBook::countIn(uint32_t category) const {
  if (category == kAllCategories) return memos_->count();
  int n = 0;
  for (int i = 0; i < memos_->count(); ++i) n += store::categoryOf(memos_->at(i).fields) == category ? 1 : 0;
  return n;
}

int MemoBook::placeIn(uint32_t id, uint32_t category) const {
  int place = 0;
  for (int ci : places()) {
    const store::Record& r = memos_->at(ci);
    if (category != kAllCategories && store::categoryOf(r.fields) != category) continue;
    if (r.id == id) return place;
    ++place;
  }
  return -1;
}

Memo MemoBook::at(int i) const {
  const store::Record& r = memos_->at(shown()[static_cast<size_t>(i)]);
  Memo m;
  m.id = r.id;
  m.text = r.body;
  m.category = store::categoryOf(r.fields);
  return m;
}

bool MemoBook::find(uint32_t id, Memo& out) const {
  const int ci = id ? memos_->indexOf(id) : -1;
  if (ci < 0) return false;
  const store::Record& r = memos_->at(ci);
  out.id = r.id;
  out.text = r.body;
  out.category = store::categoryOf(r.fields);
  return true;
}

MemoBook::LoadReport MemoBook::load() {
  LoadReport r;
  const store::LoadReport lr = memos_->load();
  r.storeOk = lr.usable;
  r.damaged = lr.damaged;
  r.loaded = memos_->count();
  migrate(r);
  // A first run, or no storage at all: the placeholders, as ordinary memos.
  if (!memos_->existed() && memos_->count() == 0 && r.legacyFound == 0 && r.legacyDamaged == 0 && r.damaged == 0) {
    std::vector<store::Record> seeds;
    for (int i = 0; i < kSeedCount; ++i) {
      store::Record m;
      m.v = kMemoRecordVersion;
      m.body = kSeeds[i];
      m.title = memoTitle(m.body);
      seeds.push_back(std::move(m));
    }
    memos_->insert(std::move(seeds), true);
    r.seeded = true;
  }
  return r;
}

void MemoBook::migrate(LoadReport& r) {
  std::vector<std::string> names;
  if (!legacy_ || !legacy_->list(names) || names.empty()) return;
  std::vector<Memo> old;
  std::vector<std::string> oldNames;
  bool haveBook = false;
  std::vector<uint8_t> bytes;
  for (const std::string& name : names) {
    if (name == kBookRecord) {
      haveBook = true;
      continue;
    }
    uint32_t id;
    if (!parseRecordId(name, id)) continue;  // not a memo's file: left alone
    Memo m;
    if (!legacy_->read(name, bytes) || !decodeMemo(bytes.data(), bytes.size(), m) || m.id != id) {
      ++r.legacyDamaged;
      continue;
    }
    old.push_back(std::move(m));
    oldNames.push_back(name);
  }
  if (old.empty() && !haveBook) return;
  r.legacyFound = static_cast<int>(old.size());
  // In the order they were made, keeping their ids.
  std::vector<size_t> order(old.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return old[a].id < old[b].id; });
  std::vector<store::Record> add;
  for (size_t k : order) {
    if (memos_->knows(old[k].id)) continue;  // moved by an earlier run cut off before the removals
    store::Record rec;
    rec.id = old[k].id;
    rec.v = kMemoRecordVersion;
    rec.body = old[k].text;
    rec.title = memoTitle(rec.body);
    add.push_back(std::move(rec));
  }
  r.legacyMoved = static_cast<int>(add.size());
  bool wrote = true;
  if (!add.empty()) {
    wrote = memos_->insert(std::move(add));
  } else {
    wrote = memos_->create();
  }
  // Read back from flash; remove only what reads back the same.
  bool readBack = false;
  if (wrote) {
    store::Collection check(memos_->name().c_str(), memos_->files(), store::Env());
    const store::LoadReport cr = check.load();
    readBack = cr.usable && cr.existed;
    for (size_t i = 0; readBack && i < old.size(); ++i) {
      const int at = check.indexOf(old[i].id);
      if (at < 0 || std::string_view(check.at(at).body) != old[i].text) continue;
      ++r.legacyVerified;
      if (legacy_->remove(oldNames[i])) ++r.legacyRemoved;
    }
    if (readBack && r.legacyVerified == r.legacyFound && haveBook && legacy_->remove(kBookRecord)) ++r.legacyRemoved;
  }
  r.loaded = memos_->count();
  if (log_) {
    char line[200];
    std::snprintf(line, sizeof(line),
                  "ui: memos migrate found=%d damaged=%d moved=%d verified=%d removed=%d wrote=%d read_back=%d",
                  r.legacyFound, r.legacyDamaged, r.legacyMoved, r.legacyVerified, r.legacyRemoved, wrote ? 1 : 0,
                  readBack ? 1 : 0);
    log_(line);
  }
}

uint32_t MemoBook::put(uint32_t id, const std::string& text, uint32_t category, bool& stored) {
  // Its fields as stored, so a field brought in by Import is kept; the
  // category set.
  const int was = id ? memos_->indexOf(id) : -1;
  store::Fields fields;
  if (was >= 0) fields = memos_->at(was).fields;
  store::setCategory(fields, category);
  const int ci = memos_->put(id, kMemoRecordVersion, memoTitle(text), fields, text, stored);
  return ci < 0 ? 0 : memos_->at(ci).id;
}

int MemoBook::save(uint32_t id, const std::string& text, bool& stored) {
  const int was = id ? memos_->indexOf(id) : -1;
  const uint32_t category = was >= 0 ? store::categoryOf(memos_->at(was).fields) : store::kUnfiled;
  const uint32_t got = put(id, text, category, stored);
  return got ? indexOf(got) : -1;
}

bool MemoBook::setCategory(uint32_t id, uint32_t category, bool& stored) {
  Memo m;
  stored = true;
  if (!find(id, m)) return false;
  if (m.category == category) return true;
  return put(id, m.text, category, stored) != 0;
}

int MemoBook::moveCategory(uint32_t from, uint32_t to, bool& stored) {
  std::vector<store::Incoming> in;
  for (int i = 0; i < memos_->count(); ++i) {
    const store::Record& r = memos_->at(i);
    if (store::categoryOf(r.fields) != from) continue;
    store::Incoming x;
    x.id = r.id;
    x.v = r.v;
    x.title = r.title;
    x.fields = r.fields;
    store::setCategory(x.fields, to);
    x.body = r.body;
    in.push_back(std::move(x));
  }
  stored = true;
  if (in.empty()) return 0;
  const store::Collection::PutBack r = memos_->putBack(in, {});
  stored = r.stored;
  return r.changed;
}

void MemoBook::recopyCategory(uint32_t n) {
  std::vector<uint32_t> ids;
  for (int i = 0; i < memos_->count(); ++i)
    if (store::categoryOf(memos_->at(i).fields) == n) ids.push_back(memos_->at(i).id);
  memos_->recopy(ids);
}

bool MemoBook::remove(uint32_t id) { return memos_->remove(id); }

}  // namespace ui
