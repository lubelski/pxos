#include "collection.h"

#include <algorithm>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../ui/records.h"  // crc32

namespace store {

namespace {

constexpr uint8_t kFileMagic[4] = {'X', '4', 'S', 'T'};
constexpr uint8_t kEntryMagic[4] = {'X', '4', 'R', 'E'};
constexpr uint8_t kFlagPending = 0x01;
constexpr size_t kMaxTitle = 255;
constexpr size_t kMaxFields = 64 * 1024;
constexpr size_t kMaxBody = 256 * 1024;
// The id a seq mark is written under (rewrite()). Its revision, 0, is what
// makes it match no record, whatever the id.
constexpr uint32_t kSeqMarkId = 0xFFFFFFFFu;

void put16(std::vector<uint8_t>& o, uint32_t v) {
  o.push_back(static_cast<uint8_t>(v));
  o.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(std::vector<uint8_t>& o, uint32_t v) {
  for (int b = 0; b < 4; ++b) o.push_back(static_cast<uint8_t>(v >> (8 * b)));
}
void put64(std::vector<uint8_t>& o, uint64_t v) {
  for (int b = 0; b < 8; ++b) o.push_back(static_cast<uint8_t>(v >> (8 * b)));
}
uint32_t get16(const uint8_t* p) { return static_cast<uint32_t>(p[0] | p[1] << 8); }
uint32_t get32(const uint8_t* p) {
  uint32_t v = 0;
  for (int b = 0; b < 4; ++b) v |= static_cast<uint32_t>(p[b]) << (8 * b);
  return v;
}
uint64_t get64(const uint8_t* p) {
  uint64_t v = 0;
  for (int b = 0; b < 8; ++b) v |= static_cast<uint64_t>(p[b]) << (8 * b);
  return v;
}

// The fields as "key: value\n" lines: their length, and their bytes.
size_t fieldsBytes(const Fields& fields) {
  size_t n = 0;
  for (const Field& f : fields) n += f.key.size() + 2 + f.value.size() + 1;
  return n;
}
void appendFields(std::vector<uint8_t>& out, const Fields& fields) {
  for (const Field& f : fields) {
    out.insert(out.end(), f.key.begin(), f.key.end());
    out.push_back(':');
    out.push_back(' ');
    out.insert(out.end(), f.value.begin(), f.value.end());
    out.push_back('\n');
  }
}

bool parseFields(const char* p, size_t n, Fields& out) {
  out.clear();
  size_t pos = 0;
  while (pos < n) {
    const void* nl = std::memchr(p + pos, '\n', n - pos);
    if (!nl) return false;
    const size_t end = static_cast<size_t>(static_cast<const char*>(nl) - p);
    const std::string_view line(p + pos, end - pos);
    const size_t colon = line.find(": ");
    if (colon == std::string_view::npos || colon == 0) return false;
    out.push_back({Text(line.substr(0, colon)), Text(line.substr(colon + 2))});
    pos = end + 1;
  }
  return true;
}

bool fieldsValid(const Fields& fields) {
  for (const Field& f : fields)
    if (!validFieldKey(f.key) || !validFieldValue(f.value)) return false;
  return true;
}

// One parsed entry.
struct Entry {
  EntryKind kind;
  bool pending;
  uint32_t seq;
  size_t bytes;
  Record r;
};

enum class Parse { Ok, Damaged, Torn };

Parse parseEntry(const uint8_t* p, size_t avail, Entry& e) {
  if (avail < kEntryOverheadBytes) return Parse::Torn;
  if (std::memcmp(p, kEntryMagic, 4) != 0) return Parse::Damaged;
  const uint8_t kind = p[4];
  if (kind < 1 || kind > 3) return Parse::Damaged;
  const size_t titleLen = get16(p + 48), fieldsLen = get32(p + 52), bodyLen = get32(p + 56);
  if (titleLen > kMaxTitle || fieldsLen > kMaxFields || bodyLen > kMaxBody) return Parse::Damaged;
  const size_t total = kEntryOverheadBytes + titleLen + fieldsLen + bodyLen;
  if (total > avail) return Parse::Torn;
  if (get32(p + total - 4) != ui::crc32(p, total - 4)) return Parse::Damaged;
  e.kind = static_cast<EntryKind>(kind);
  e.pending = (p[5] & kFlagPending) != 0;
  e.seq = get32(p + 8);
  e.bytes = total;
  Record& r = e.r;
  r = Record{};
  r.v = static_cast<uint16_t>(get16(p + 6));
  r.id = get32(p + 12);
  r.rev = get32(p + 16);
  r.born = get32(p + 20);
  r.created = static_cast<int64_t>(get64(p + 24));
  r.modified = static_cast<int64_t>(get64(p + 32));
  r.hash = get64(p + 40);
  r.seq = e.seq;
  if (r.id == 0) return Parse::Damaged;
  const char* text = reinterpret_cast<const char*>(p + kEntryHeaderBytes);
  r.title.assign(text, titleLen);
  if (!parseFields(text + titleLen, fieldsLen, r.fields)) return Parse::Damaged;
  r.body.assign(text + titleLen + fieldsLen, bodyLen);
  r.deleted = e.kind == EntryKind::Tombstone;
  r.cardPending = e.pending;
  return Parse::Ok;
}

// True when the bytes are the start of a file, cut off within its header.
bool cutHeader(const std::vector<uint8_t>& f) {
  return f.size() < kFileHeaderBytes && std::memcmp(f.data(), kFileMagic, std::min<size_t>(4, f.size())) == 0;
}

void fileHeader(std::vector<uint8_t>& out) {
  out.insert(out.end(), kFileMagic, kFileMagic + 4);
  out.push_back(kStoreFormatVersion);
  out.push_back(0);
  out.push_back(0);
  out.push_back(0);
}

// The parsed state of a whole file. In bulk memory, as the collection is:
// at a load it holds every record.
struct Parsed {
  bool headerOk = false;
  bool newer = false;
  Map<uint32_t, Entry> latest;                     // by id
  List<std::pair<uint32_t, uint32_t>> doneMarks;  // card copies made: id, rev
  uint32_t seq = 0;
  int damaged = 0;
  bool torn = false;
};

void parseFile(const std::vector<uint8_t>& f, Parsed& out) {
  if (f.size() < kFileHeaderBytes || std::memcmp(f.data(), kFileMagic, 4) != 0) return;
  if (f[4] != kStoreFormatVersion) {
    out.newer = f[4] > kStoreFormatVersion;
    return;
  }
  out.headerOk = true;
  size_t pos = kFileHeaderBytes;
  while (pos < f.size()) {
    Entry e;
    const Parse r = parseEntry(f.data() + pos, f.size() - pos, e);
    if (r == Parse::Torn) {
      out.torn = true;
      break;
    }
    if (r == Parse::Damaged) {
      ++out.damaged;
      // Read on from the next entry's magic.
      size_t next = pos + 1;
      while (next + 4 <= f.size() && std::memcmp(f.data() + next, kEntryMagic, 4) != 0) ++next;
      if (next + 4 > f.size()) break;
      pos = next;
      continue;
    }
    out.seq = std::max(out.seq, e.seq);
    pos += e.bytes;
    if (e.kind == EntryKind::CardDone) {
      out.doneMarks.push_back({e.r.id, e.r.rev});
    } else {
      auto it = out.latest.find(e.r.id);
      if (it == out.latest.end() || e.seq >= it->second.seq) out.latest[e.r.id] = std::move(e);
    }
  }
}

}  // namespace

size_t entryBytes(const Record& r) {
  if (r.deleted) return kEntryOverheadBytes;
  return kEntryOverheadBytes + std::min(r.title.size(), kMaxTitle) + fieldsBytes(r.fields) + r.body.size();
}

void encodeEntry(EntryKind kind, const Record& r, uint32_t seq, std::vector<uint8_t>& out) {
  const size_t start = out.size();
  const bool payload = kind == EntryKind::Record;
  const std::string_view title = payload ? std::string_view(r.title).substr(0, kMaxTitle) : std::string_view();
  const size_t fieldsLen = payload ? fieldsBytes(r.fields) : 0;
  const std::string_view body = payload ? std::string_view(r.body) : std::string_view();
  out.insert(out.end(), kEntryMagic, kEntryMagic + 4);
  out.push_back(static_cast<uint8_t>(kind));
  out.push_back(kind != EntryKind::CardDone && r.cardPending ? kFlagPending : 0);
  put16(out, r.v);
  put32(out, seq);
  put32(out, r.id);
  put32(out, r.rev);
  put32(out, r.born);
  put64(out, static_cast<uint64_t>(r.created));
  put64(out, static_cast<uint64_t>(r.modified));
  put64(out, r.hash);
  put16(out, static_cast<uint32_t>(title.size()));
  put16(out, 0);
  put32(out, static_cast<uint32_t>(fieldsLen));
  put32(out, static_cast<uint32_t>(body.size()));
  out.insert(out.end(), title.begin(), title.end());
  if (payload) appendFields(out, r.fields);
  out.insert(out.end(), body.begin(), body.end());
  put32(out, ui::crc32(out.data() + start, out.size() - start));
}

Collection::Collection(const char* name, Files* files, const Env& env)
    : name_(name), fileName_(std::string(name) + ".db"), files_(files), env_(env) {}

void Collection::log(const char* fmt, ...) const {
  if (!env_.log) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  env_.log(buf);
}

LoadReport Collection::load() {
  LoadReport rep;
  const uint32_t t0 = nowMs();
  live_.clear();
  gone_.clear();
  dirty_.clear();
  marks_.clear();
  entrySize_.clear();
  seq_ = 0;
  fileBytes_ = liveBytes_ = 0;
  needsRewrite_ = false;
  onFlash_ = false;
  existed_ = false;
  usable_ = true;
  if (!files_) {
    rep.reason = "memory";
    return rep;
  }
  if (!files_->available()) {
    usable_ = false;
    rep.usable = false;
    rep.reason = "unavailable";
    log("ui: store load app=%s records=0 deleted=0 damaged=0 torn=0 pending=0 bytes=0 ms=0 reason=unavailable",
        name_.c_str());
    return rep;
  }

  std::vector<uint8_t> bytes;
  const std::string tmp = fileName_ + ".tmp";
  Parsed parsed;
  bool cut = false;  // no file, and the first one's temp cut off
  if (files_->exists(fileName_)) {
    existed_ = true;
    if (!files_->read(fileName_, bytes)) {
      rep.reason = "read_failed";
    } else {
      parseFile(bytes, parsed);
      if (!parsed.headerOk) rep.reason = parsed.newer ? "newer_version" : "bad_header";
    }
    // A temp file beside a good file is a rewrite that did not finish.
    if (parsed.headerOk && files_->exists(tmp)) {
      files_->remove(tmp);
      log("ui: store tmp_removed app=%s", name_.c_str());
    }
  } else if (files_->exists(tmp)) {
    // A rewrite cut off after its temp file was whole: use it if it is.
    existed_ = true;
    const bool read = files_->read(tmp, bytes);
    if (read) parseFile(bytes, parsed);
    if (parsed.headerOk && parsed.damaged == 0 && !parsed.torn && files_->rename(tmp, fileName_)) {
      rep.reason = "adopted_tmp";
    } else if (read && parsed.damaged == 0 && (parsed.headerOk ? parsed.torn : cutHeader(bytes))) {
      // The file's first write, cut off: a rewrite of one that was there
      // leaves a whole temp, or the file. Without this a power cut in the
      // first save, which leaves a temp of no bytes, would refuse every
      // save after it.
      rep.reason = "cut_tmp";
      cut = true;
      existed_ = parsed.headerOk;
    } else {
      parsed = Parsed{};
      rep.reason = "tmp_damaged";
    }
  } else {
    rep.reason = "new";
  }
  rep.existed = existed_;

  if (existed_ && !parsed.headerOk) {
    usable_ = false;
  } else if (existed_) {
    onFlash_ = !cut;
    seq_ = parsed.seq;
    for (auto& [id, e] : parsed.latest) {
      Record& r = e.r;
      for (const auto& m : parsed.doneMarks)
        if (m.first == id && m.second == r.rev) r.cardPending = false;
      liveBytes_ += e.bytes;
      entrySize_[id] = e.bytes;
      if (r.deleted) {
        gone_.push_back(std::move(r));
      } else {
        live_.push_back(std::move(r));
      }
    }
    std::sort(live_.begin(), live_.end(), [](const Record& a, const Record& b) { return a.born < b.born; });
    fileBytes_ = bytes.size();
    rep.damaged = parsed.damaged;
    rep.torn = parsed.torn;
    // A torn tail is a failed append's: the next save rewrites the file.
    needsRewrite_ = parsed.torn;
  }
  rep.usable = usable_;
  rep.records = count();
  rep.deleted = static_cast<int>(gone_.size());
  rep.pending = pendingCount();
  rep.bytes = static_cast<uint32_t>(fileBytes_);
  rep.ms = nowMs() - t0;
  log("ui: store load app=%s records=%d deleted=%d damaged=%d torn=%d pending=%d bytes=%u ms=%u reason=%s",
      name_.c_str(), rep.records, rep.deleted, rep.damaged, rep.torn ? 1 : 0, rep.pending,
      static_cast<unsigned>(rep.bytes), static_cast<unsigned>(rep.ms), rep.reason);
  return rep;
}

bool Collection::create() {
  if (!files_) return true;
  if (!usable_) return false;
  if (onFlash_) return true;
  return rewrite("create");
}

int Collection::indexOf(uint32_t id) const {
  for (size_t i = 0; i < live_.size(); ++i)
    if (live_[i].id == id) return static_cast<int>(i);
  return -1;
}

bool Collection::knows(uint32_t id) const {
  if (indexOf(id) >= 0) return true;
  for (const Record& t : gone_)
    if (t.id == id) return true;
  return false;
}

Record* Collection::findAny(uint32_t id) {
  const int i = indexOf(id);
  if (i >= 0) return &live_[static_cast<size_t>(i)];
  for (Record& t : gone_)
    if (t.id == id) return &t;
  return nullptr;
}

uint32_t Collection::newId() {
  for (;;) {
    uint32_t r;
    if (env_.random) {
      r = env_.random();
    } else {
      rng_ ^= rng_ << 13;
      rng_ ^= rng_ >> 17;
      rng_ ^= rng_ << 5;
      r = rng_;
    }
    if (r != 0 && !knows(r)) return r;
    log("ui: store id_collision app=%s", name_.c_str());
  }
}

void Collection::markDirty(uint32_t id) {
  if (std::find(dirty_.begin(), dirty_.end(), id) == dirty_.end()) dirty_.push_back(id);
}

bool Collection::unsaved(uint32_t id) const {
  return std::find(dirty_.begin(), dirty_.end(), id) != dirty_.end();
}

int Collection::put(uint32_t id, uint16_t v, std::string_view title, const Fields& fields, std::string_view body,
                    bool& stored) {
  stored = false;
  if (!fieldsValid(fields) || body.size() > kMaxBody) return -1;
  const uint64_t hash = contentHash(fields, body);
  const std::string_view shortTitle = title.substr(0, kMaxTitle);
  int i = id ? indexOf(id) : -1;
  if (i >= 0) {
    const Record& old = live_[static_cast<size_t>(i)];
    if (old.hash == hash && old.v == v && std::string_view(old.title) == shortTitle && old.fields == fields &&
        std::string_view(old.body) == body) {
      stored = flush();  // nothing new, but it may not have reached flash yet
      return i;
    }
  }
  int64_t now = kNoTime;
  if (!env_.clock || !env_.clock(now)) now = kNoTime;
  if (i < 0) {
    Record r;
    r.id = newId();
    r.rev = 1;
    r.born = ++seq_;
    r.seq = r.born;
    r.created = now;
    live_.push_back(std::move(r));
    i = count() - 1;
  } else {
    Record& r = live_[static_cast<size_t>(i)];
    ++r.rev;
    r.seq = ++seq_;
  }
  Record& r = live_[static_cast<size_t>(i)];
  r.v = v;
  r.modified = now;
  r.title = shortTitle;
  r.fields = fields;
  r.body = body;
  r.hash = hash;
  r.cardPending = true;
  markDirty(r.id);
  ++changes_;
  stored = flush();
  return i;
}

bool Collection::insert(std::vector<Record> recs, bool stamp) {
  int64_t now = kNoTime;
  if (!stamp || !env_.clock || !env_.clock(now)) now = kNoTime;
  for (Record& in : recs) {
    if (in.created == kNoTime) in.created = now;
    if (in.modified == kNoTime) in.modified = now;
    if (!fieldsValid(in.fields)) return false;
    if (in.id == 0 || knows(in.id)) in.id = newId();
    in.rev = in.rev ? in.rev : 1;
    in.born = ++seq_;
    in.seq = in.born;
    in.hash = contentHash(in.fields, in.body);
    in.title = in.title.substr(0, kMaxTitle);
    in.deleted = false;
    in.cardPending = true;
    markDirty(in.id);
    live_.push_back(std::move(in));
  }
  ++changes_;
  return flush();
}

bool Collection::remove(uint32_t id) {
  const int i = indexOf(id);
  if (i < 0) return true;
  Record t;
  const Record& r = live_[static_cast<size_t>(i)];
  t.id = r.id;
  t.v = r.v;
  t.rev = r.rev + 1;
  t.born = r.born;
  t.created = r.created;
  t.seq = ++seq_;
  int64_t now = kNoTime;
  if (env_.clock && env_.clock(now)) t.modified = now;
  t.deleted = true;
  t.cardPending = true;
  live_.erase(live_.begin() + i);
  gone_.push_back(t);
  markDirty(id);
  ++changes_;
  return flush();
}

Collection::PutBack Collection::putBack(const std::vector<Incoming>& in, const std::vector<uint32_t>& drop,
                                        std::vector<uint32_t>* ids) {
  PutBack res;
  int64_t now = kNoTime;
  if (!env_.clock || !env_.clock(now)) now = kNoTime;
  bool any = false;
  for (const Incoming& rec : in) {
    if (!fieldsValid(rec.fields) || rec.body.size() > kMaxBody) {
      ++res.refused;
      if (ids) ids->push_back(0);
      continue;
    }
    const uint64_t hash = contentHash(rec.fields, rec.body);
    const std::string_view title = std::string_view(rec.title).substr(0, kMaxTitle);
    int i = rec.id ? indexOf(rec.id) : -1;
    if (i >= 0) {
      Record& r = live_[static_cast<size_t>(i)];
      if (r.hash == hash && r.v == rec.v && std::string_view(r.title) == title && r.fields == rec.fields &&
          std::string_view(r.body) == std::string_view(rec.body)) {
        ++res.unchanged;
        if (ids) ids->push_back(r.id);
        continue;
      }
      ++r.rev;
      r.seq = ++seq_;
      ++res.changed;
    } else {
      Record r;
      auto t = std::find_if(gone_.begin(), gone_.end(), [&](const Record& g) { return g.id == rec.id; });
      if (rec.id != 0 && t != gone_.end()) {
        // Deleted since: back with its id and its place in the list.
        r.id = t->id;
        r.rev = t->rev + 1;
        r.born = t->born;
        r.created = t->created;
        gone_.erase(t);
      } else {
        r.id = rec.id != 0 && !knows(rec.id) ? rec.id : newId();
        r.rev = 1;
        r.born = ++seq_;
        r.created = now;
      }
      r.seq = ++seq_;
      const auto at = std::upper_bound(live_.begin(), live_.end(), r.born,
                                       [](uint32_t born, const Record& x) { return born < x.born; });
      i = static_cast<int>(live_.insert(at, std::move(r)) - live_.begin());
      ++res.added;
    }
    Record& r = live_[static_cast<size_t>(i)];
    r.v = rec.v;
    r.modified = now;
    r.title = title;
    r.fields = rec.fields;
    r.body = rec.body;
    r.hash = hash;
    r.deleted = false;
    r.cardPending = true;
    markDirty(r.id);
    if (ids) ids->push_back(r.id);
    any = true;
  }
  for (uint32_t id : drop) {
    const int i = indexOf(id);
    if (i < 0) continue;
    const Record& r = live_[static_cast<size_t>(i)];
    Record t;
    t.id = r.id;
    t.v = r.v;
    t.rev = r.rev + 1;
    t.born = r.born;
    t.created = r.created;
    t.modified = now;
    t.seq = ++seq_;
    t.deleted = true;
    t.cardPending = true;
    live_.erase(live_.begin() + i);
    gone_.push_back(t);
    markDirty(id);
    ++res.removed;
    any = true;
  }
  if (!any) return res;
  ++changes_;
  res.stored = flush();
  return res;
}

bool Collection::keepDeletion(const Record& t) const { return t.cardPending || t.seq > hold_; }

std::vector<const Record*> Collection::changedAfter(uint32_t seq) const {
  std::vector<const Record*> out;
  for (const Record& r : live_)
    if (r.seq > seq) out.push_back(&r);
  for (const Record& t : gone_)
    if (t.seq > seq) out.push_back(&t);
  std::sort(out.begin(), out.end(), [](const Record* a, const Record* b) { return a->seq < b->seq; });
  return out;
}

Collection::SyncWrite Collection::applySyncWrite(uint32_t id, uint32_t expectRev, uint16_t v, std::string_view title,
                                                 const Fields& fields, std::string_view body) {
  SyncWrite res;
  Record* cur = id ? findAny(id) : nullptr;
  res.rev = cur ? cur->rev : 0;
  if (id == 0 || res.rev != expectRev) {
    res.reason = "changed";
    return res;
  }
  if (!fieldsValid(fields)) {
    res.reason = "fields";
    return res;
  }
  if (body.size() > kMaxBody) {
    res.reason = "too_large";
    return res;
  }
  int64_t now = kNoTime;
  if (!env_.clock || !env_.clock(now)) now = kNoTime;
  int i = indexOf(id);
  if (i < 0) {
    Record r;
    r.id = id;
    if (cur) {
      // A deletion at the revision expected: back with its id and place.
      r.rev = cur->rev + 1;
      r.born = cur->born;
      r.created = cur->created;
      r.seq = ++seq_;
      gone_.erase(std::find_if(gone_.begin(), gone_.end(), [&](const Record& g) { return g.id == id; }));
    } else {
      r.rev = 1;
      r.born = ++seq_;
      r.seq = r.born;
      r.created = now;
    }
    const auto at = std::upper_bound(live_.begin(), live_.end(), r.born,
                                     [](uint32_t born, const Record& x) { return born < x.born; });
    i = static_cast<int>(live_.insert(at, std::move(r)) - live_.begin());
  } else {
    Record& r = live_[static_cast<size_t>(i)];
    ++r.rev;
    r.seq = ++seq_;
  }
  Record& r = live_[static_cast<size_t>(i)];
  r.v = v;
  r.modified = now;
  r.title = title.substr(0, kMaxTitle);
  r.fields = fields;
  r.body = body;
  r.hash = contentHash(fields, body);
  r.deleted = false;
  r.cardPending = true;
  markDirty(id);
  ++changes_;
  res.applied = true;
  res.rev = r.rev;
  return res;
}

Collection::SyncWrite Collection::applySyncDelete(uint32_t id, uint32_t expectRev) {
  SyncWrite res;
  const int i = indexOf(id);
  if (i < 0) {
    // Deleted already, or never known: what the desktop asked for holds.
    const Record* t = findAny(id);
    res.applied = true;
    res.rev = t ? t->rev : 0;
    return res;
  }
  const Record& r = live_[static_cast<size_t>(i)];
  if (r.rev != expectRev) {
    res.rev = r.rev;
    res.reason = "changed";
    return res;
  }
  Record t;
  t.id = r.id;
  t.v = r.v;
  t.rev = r.rev + 1;
  t.born = r.born;
  t.created = r.created;
  t.seq = ++seq_;
  int64_t now = kNoTime;
  if (env_.clock && env_.clock(now)) t.modified = now;
  t.deleted = true;
  t.cardPending = true;
  live_.erase(live_.begin() + i);
  gone_.push_back(t);
  markDirty(id);
  ++changes_;
  res.applied = true;
  res.rev = t.rev;
  return res;
}

Fields Collection::cardFields(const Record& r) const {
  if (!form_) return r.fields;
  Fields out;
  form_->toCard(r.fields, out);
  return out;
}

uint64_t Collection::cardHash(const Record& r) const {
  if (!form_) return r.hash;
  return contentHash(cardFields(r), r.body);
}

Text Collection::cardTextOf(const Record& r) const {
  if (!form_) return cardText(r);
  Record c;
  c.id = r.id;
  c.v = r.v;
  c.rev = r.rev;
  c.created = r.created;
  c.modified = r.modified;
  c.fields = cardFields(r);
  c.hash = contentHash(c.fields, r.body);
  c.body = r.body;
  return cardText(c);
}

void Collection::recopy(const std::vector<uint32_t>& ids) {
  bool any = false;
  for (uint32_t id : ids) {
    const int i = indexOf(id);
    if (i < 0) continue;
    live_[static_cast<size_t>(i)].cardPending = true;
    any = true;
  }
  if (any) ++changes_;
}

int Collection::pendingCount() const {
  int n = 0;
  for (const Record& r : live_) n += r.cardPending ? 1 : 0;
  for (const Record& r : gone_) n += r.cardPending ? 1 : 0;
  return n;
}

void Collection::cardCopied(uint32_t id, uint32_t rev) {
  const int i = indexOf(id);
  if (i < 0) return;
  Record& r = live_[static_cast<size_t>(i)];
  if (r.rev != rev || !r.cardPending) return;
  r.cardPending = false;
  marks_.push_back({id, rev});
}

void Collection::cardMissing(uint32_t id, uint32_t rev) {
  const int i = indexOf(id);
  if (i >= 0 && live_[static_cast<size_t>(i)].rev == rev) live_[static_cast<size_t>(i)].cardPending = true;
}

void Collection::cardRemoved(uint32_t id, uint32_t rev) {
  for (Record& t : gone_) {
    if (t.id != id || t.rev != rev || !t.cardPending) continue;
    t.cardPending = false;
    marks_.push_back({id, rev});
  }
}

bool Collection::flush() {
  if (!files_) {
    dirty_.clear();
    marks_.clear();
    return true;
  }
  if (!usable_) return false;
  if (dirty_.empty() && marks_.empty()) return true;
  if (!onFlash_) return rewrite("new");
  if (needsRewrite_) return rewrite("torn");

  std::vector<uint8_t> buf;
  size_t newLive = liveBytes_;
  std::vector<std::pair<uint32_t, size_t>> sizes;
  for (uint32_t id : dirty_) {
    const Record* r = findAny(id);
    if (!r) continue;
    encodeEntry(r->deleted ? EntryKind::Tombstone : EntryKind::Record, *r, r->seq, buf);
    // The entry it replaces is no longer current.
    const auto old = entrySize_.find(id);
    if (old != entrySize_.end()) newLive -= old->second;
    newLive += entryBytes(*r);
    sizes.push_back({id, entryBytes(*r)});
  }
  for (const auto& m : marks_) {
    Record r;
    r.id = m.first;
    r.rev = m.second;
    encodeEntry(EntryKind::CardDone, r, seq_, buf);
  }
  // The file after this append, and how much of it would not be current.
  const size_t after = fileBytes_ + buf.size();
  const size_t dead = after - kFileHeaderBytes - newLive;
  // Compaction waits for a quiet moment (compactIfDue), unless the file
  // has grown past the ceiling.
  if (dead > compactCeiling(newLive)) return rewrite("ceiling");

  const uint32_t t0 = nowMs();
  const bool ok = files_->append(fileName_, buf.data(), buf.size());
  lastMode_ = "append";
  lastBytes_ = static_cast<uint32_t>(buf.size());
  lastMs_ = nowMs() - t0;
  log("ui: store save app=%s mode=append entries=%u bytes=%u file_bytes=%u ms=%u ok=%d", name_.c_str(),
      static_cast<unsigned>(dirty_.size() + marks_.size()), static_cast<unsigned>(buf.size()),
      static_cast<unsigned>(after), static_cast<unsigned>(lastMs_), ok ? 1 : 0);
  if (!ok) {
    // Part of it may be there: the next save rewrites the file.
    needsRewrite_ = true;
    return false;
  }
  fileBytes_ = after;
  liveBytes_ = newLive;
  for (const auto& s : sizes) entrySize_[s.first] = s.second;
  dirty_.clear();
  marks_.clear();
  return true;
}

bool Collection::compact() {
  if (!files_) return true;
  if (!usable_) return false;
  return rewrite("asked");
}

size_t Collection::deadBytes() const {
  if (!onFlash_ || fileBytes_ < kFileHeaderBytes + liveBytes_) return 0;
  return fileBytes_ - kFileHeaderBytes - liveBytes_;
}

bool Collection::compactDue() const {
  if (!files_ || !usable_ || !onFlash_) return false;
  const size_t dead = deadBytes();
  return dead > kCompactMinDeadBytes && dead > liveBytes_;
}

bool Collection::compactIfDue(const char* why) {
  if (!compactDue()) return false;
  return rewrite(why);
}

bool Collection::rewrite(const char* why) {
  std::vector<uint8_t> buf;
  // Large: on the device a block this size comes from PSRAM by itself.
  buf.reserve(kFileHeaderBytes + liveBytes_ + 1024);
  fileHeader(buf);
  Map<uint32_t, size_t> sizes;
  uint32_t top = 0;  // the highest sequence number written
  for (const Record& r : live_) {
    encodeEntry(EntryKind::Record, r, r.seq, buf);
    sizes[r.id] = entryBytes(r);
    top = std::max(top, r.seq);
  }
  // A deletion whose card file is gone is forgotten here, unless a desktop
  // has not had it yet (holdDeletionsAfter).
  for (const Record& t : gone_) {
    if (!keepDeletion(t)) continue;
    encodeEntry(EntryKind::Tombstone, t, t.seq, buf);
    sizes[t.id] = entryBytes(t);
    top = std::max(top, t.seq);
  }
  // The seq mark: when the entry that held the store's highest sequence
  // number is forgotten, a card-copy mark of revision 0 (which no record
  // has) keeps the number, so the next save does not take one a desktop
  // has already seen. Builds before sync read it as a mark that matches
  // nothing.
  if (seq_ > top) {
    Record m;
    m.id = kSeqMarkId;
    m.rev = 0;
    encodeEntry(EntryKind::CardDone, m, seq_, buf);
  }
  const uint32_t t0 = nowMs();
  const bool ok = files_->replace(fileName_, buf.data(), buf.size());
  lastMode_ = "rewrite";
  lastBytes_ = static_cast<uint32_t>(buf.size());
  lastMs_ = nowMs() - t0;
  log("ui: store save app=%s mode=rewrite why=%s records=%d bytes=%u ms=%u ok=%d", name_.c_str(), why, count(),
      static_cast<unsigned>(buf.size()), static_cast<unsigned>(lastMs_), ok ? 1 : 0);
  if (!ok) return false;
  gone_.erase(std::remove_if(gone_.begin(), gone_.end(), [this](const Record& t) { return !keepDeletion(t); }),
              gone_.end());
  fileBytes_ = buf.size();
  liveBytes_ = buf.size() - kFileHeaderBytes;
  entrySize_ = std::move(sizes);
  onFlash_ = true;
  existed_ = true;
  needsRewrite_ = false;
  dirty_.clear();
  marks_.clear();
  return true;
}

}  // namespace store
