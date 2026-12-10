#include "sync.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

#include "record.h"

namespace store {

namespace {

constexpr const char* kMarksFirstLine = "pxos sync";

bool parseDec(std::string_view s, uint32_t& out) {
  if (s.empty() || s.size() > 10) return false;
  uint64_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<uint64_t>(c - '0');
  }
  if (v > 0xFFFFFFFFull) return false;
  out = static_cast<uint32_t>(v);
  return true;
}

// 16 hex digits, lowercase.
bool parseHex64(std::string_view s, uint64_t& out) {
  if (s.size() != 16) return false;
  uint64_t v = 0;
  for (char c : s) {
    int d;
    if (c >= '0' && c <= '9') {
      d = c - '0';
    } else if (c >= 'a' && c <= 'f') {
      d = c - 'a' + 10;
    } else {
      return false;
    }
    v = v << 4 | static_cast<uint64_t>(d);
  }
  out = v;
  return true;
}

// The words of a line: "changes since=3 top=9" is the verb "changes" and
// the pairs since=3, top=9.
struct Line {
  std::vector<std::string_view> words;
  bool is(std::string_view verb) const { return !words.empty() && words[0] == verb; }
  // The value of `key=` among the words, or false.
  bool value(std::string_view key, std::string_view& out) const {
    for (size_t i = 1; i < words.size(); ++i) {
      const std::string_view w = words[i];
      if (w.size() > key.size() && w.substr(0, key.size()) == key && w[key.size()] == '=') {
        out = w.substr(key.size() + 1);
        return true;
      }
    }
    return false;
  }
  bool number(std::string_view key, uint32_t& out) const {
    std::string_view v;
    return value(key, v) && parseDec(v, out);
  }
  bool id(std::string_view key, uint32_t& out) const {
    std::string_view v;
    return value(key, v) && parseId(v.data(), v.size(), out);
  }
};

Line splitLine(std::string_view s) {
  Line l;
  size_t pos = 0;
  while (pos < s.size()) {
    const size_t sp = s.find(' ', pos);
    const size_t end = sp == std::string_view::npos ? s.size() : sp;
    if (end > pos) l.words.push_back(s.substr(pos, end - pos));
    pos = end + 1;
  }
  return l;
}

// Reads lines and counted bytes from a link, through a small buffer.
class Reader {
 public:
  explicit Reader(SyncLink& link) : link_(link) {}
  // A line without its LF. False when the link closed, failed, or the line
  // passed kSyncMaxLine.
  bool line(std::string& out) {
    out.clear();
    for (;;) {
      if (pos_ == len_ && !fill()) return false;
      const char c = static_cast<char>(buf_[pos_++]);
      if (c == '\n') return true;
      if (out.size() >= kSyncMaxLine) return false;
      out.push_back(c);
    }
  }
  // Exactly `n` bytes, then the LF that ends a record. Into a Text for
  // what may be large (a restore's files, in PSRAM on the device).
  template <class S>
  bool bytes(size_t n, S& out) {
    out.clear();
    out.reserve(n);
    while (out.size() < n) {
      if (pos_ == len_ && !fill()) return false;
      const size_t take = std::min(n - out.size(), len_ - pos_);
      out.append(reinterpret_cast<const char*>(buf_ + pos_), take);
      pos_ += take;
    }
    if (pos_ == len_ && !fill()) return false;
    return buf_[pos_++] == '\n';
  }
  bool closed() const { return closed_; }

 private:
  bool fill() {
    const int n = link_.receive(buf_, sizeof(buf_));
    if (n <= 0) {
      closed_ = n == 0;
      return false;
    }
    pos_ = 0;
    len_ = static_cast<size_t>(n);
    return true;
  }
  SyncLink& link_;
  uint8_t buf_[512];
  size_t pos_ = 0, len_ = 0;
  bool closed_ = false;
};

bool sendText(SyncLink& link, std::string_view s) {
  return link.send(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

std::string idText(uint32_t id) {
  char s[9];
  formatId(id, s);
  return s;
}

// The rest of a line after " name=": a category's name, which may hold
// spaces, is always a line's last word.
bool nameValue(const std::string& line, std::string& out) {
  const size_t at = line.find(" name=");
  if (at == std::string::npos) return false;
  out = line.substr(at + 6);
  return true;
}

// One write the desktop sent, as read in step 3: a memo's, or a change to
// the category names.
struct Write {
  enum class Category : uint8_t { None, Add, Rename, Delete } category = Category::None;
  std::string name;
  uint32_t number = 0;
  bool remove = false;
  uint32_t id = 0;
  uint32_t expect = 0;
  bool good = true;  // the card text parsed and its hash matched
  CardRecord record;
};

}  // namespace

// --- SyncMarks ----------------------------------------------------------------

bool SyncMarks::load() {
  marks_.clear();
  if (!files_ || !files_->exists(kSyncMarksFile)) return true;
  std::vector<uint8_t> bytes;
  if (!files_->read(kSyncMarksFile, bytes)) return false;
  const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  size_t pos = 0;
  bool first = true;
  while (pos < text.size()) {
    size_t nl = text.find('\n', pos);
    if (nl == std::string_view::npos) nl = text.size();
    const std::string_view line = text.substr(pos, nl - pos);
    pos = nl + 1;
    if (first) {
      if (line != kMarksFirstLine) {
        marks_.clear();
        return false;
      }
      first = false;
      continue;
    }
    // "desktop: 0a1b2c3d memos 17"
    const Line l = splitLine(line);
    uint32_t desktop = 0, seq = 0;
    if (l.words.size() != 4 || l.words[0] != "desktop:" || !parseId(l.words[1].data(), l.words[1].size(), desktop) ||
        !parseDec(l.words[3], seq))
      continue;
    marks_.push_back({desktop, std::string(l.words[2]), seq});
  }
  return !first;
}

uint32_t SyncMarks::mark(uint32_t desktop, std::string_view app) const {
  for (const Mark& m : marks_)
    if (m.desktop == desktop && m.app == app) return m.seq;
  return 0;
}

std::string SyncMarks::text() const {
  std::string out = kMarksFirstLine;
  out += "\n";
  for (const Mark& m : marks_) {
    char line[80];
    std::snprintf(line, sizeof(line), "desktop: %s %s %" PRIu32 "\n", idText(m.desktop).c_str(), m.app.c_str(),
                  m.seq);
    out += line;
  }
  return out;
}

bool SyncMarks::set(uint32_t desktop, std::string_view app, uint32_t seq) {
  bool found = false;
  for (Mark& m : marks_) {
    if (m.desktop == desktop && m.app == app) {
      m.seq = seq;
      found = true;
    }
  }
  if (!found) marks_.push_back({desktop, std::string(app), seq});
  if (!files_) return true;
  const std::string t = text();
  return files_->replace(kSyncMarksFile, reinterpret_cast<const uint8_t*>(t.data()), t.size());
}

uint32_t SyncMarks::holdFor(std::string_view app) const {
  uint32_t low = Collection::kHoldNothing;
  for (const Mark& m : marks_)
    if (m.app == app && m.seq < low) low = m.seq;
  return low;
}

// --- The session ----------------------------------------------------------------

std::string syncHelloLine(uint32_t storeId, const char* app, const char* firmware, const char* pair) {
  // The firmware's build, one word: its spaces as '_'.
  std::string fw = firmware ? firmware : "";
  for (char& ch : fw)
    if (ch == ' ' || ch < 0x21) ch = '_';
  if (fw.empty()) fw = "-";
  char buf[kSyncMaxLine];
  std::snprintf(buf, sizeof(buf), "pxos-sync %d hello store=%s app=%s firmware=%.40s%s%s\n", kSyncProtocolVersion,
                idText(storeId).c_str(), app, fw.c_str(), pair ? " pair=" : "", pair ? pair : "");
  return buf;
}

namespace {

// Step 6. False when the link can carry nothing more (it failed, or was
// cut or stopped): the session ends there.
bool sendBackup(SyncLink& link, Reader& in, const DeviceSyncOptions& o, DeviceSyncReport& rep) {
  char buf[kSyncMaxLine];
  if (o.onStep && !o.onStep(o.stepContext, 6, rep)) {
    rep.backup = "stopped";
    return false;
  }
  if (!o.backupState || !o.backupFiles) {
    if (!sendText(link, "backup none\n")) {
      rep.backup = "link";
      return false;
    }
    return true;
  }
  rep.backupState = o.backupState(o.backupContext);
  if (rep.backupState == rep.desktopBackup) {
    std::snprintf(buf, sizeof(buf), "backup unchanged state=%016" PRIx64 "\n", rep.backupState);
    rep.backup = sendText(link, buf) ? "unchanged" : "link";
    return rep.backup[0] == 'u';
  }
  {
    SnapshotFiles f = o.backupFiles(o.backupContext);
    rep.backupState = f.state;
    std::snprintf(buf, sizeof(buf), "backup state=%016" PRIx64 " files=%u\n", f.state,
                  static_cast<unsigned>(f.files.size()));
    if (!sendText(link, buf)) {
      rep.backup = "link";
      return false;
    }
    for (auto& [name, text] : f.files) {
      std::snprintf(buf, sizeof(buf), "file name=%s bytes=%u\n", name.c_str(), static_cast<unsigned>(text.size()));
      if (!sendText(link, buf) || !sendText(link, std::string_view(text.data(), text.size())) ||
          !sendText(link, "\n")) {
        rep.backup = "link";
        return false;
      }
      ++rep.backupFiles;
      rep.backupBytes += static_cast<uint32_t>(text.size());
      Text().swap(text);  // each file's memory back as soon as it is sent
      if (o.cutAfter == 6) {
        rep.backup = "cut";
        return false;
      }
    }
    if (!sendText(link, "end\n")) {
      rep.backup = "link";
      return false;
    }
  }
  std::string line;
  if (!in.line(line)) {
    rep.backup = in.closed() ? "closed" : "link";
    return false;
  }
  const Line l = splitLine(line);
  uint64_t saved = 0;
  std::string_view v;
  if (l.is("error")) {
    // The Mac kept nothing; the session goes on.
    rep.backup = "refused";
  } else if (l.is("backup") && l.words.size() >= 2 && l.words[1] == "saved" && l.value("state", v) &&
             parseHex64(v, saved) && saved == rep.backupState) {
    rep.backup = "saved";
  } else {
    rep.backup = "bad_reply";
    return false;
  }
  return true;
}

// Step 7.
void runRestore(SyncLink& link, Reader& in, const DeviceSyncOptions& o, uint64_t offered, DeviceSyncReport& rep) {
  char buf[kSyncMaxLine];
  if (o.onStep && !o.onStep(o.stepContext, 7, rep)) {
    rep.restore = "stopped";
    return;
  }
  // The Mac holds the device as it is only when step 6 left it so: the
  // backup that makes the restore undoable.
  const bool macHoldsUs = std::strcmp(rep.backup, "saved") == 0 || std::strcmp(rep.backup, "unchanged") == 0;
  const bool wanted = o.restoreWant == offered || o.restoreWant == kSyncRestoreAny;
  const bool want = wanted && macHoldsUs && o.restoreApply;
  if (want) {
    std::snprintf(buf, sizeof(buf), "restore want state=%016" PRIx64 "\n", offered);
  } else {
    std::snprintf(buf, sizeof(buf), "restore describe\n");
  }
  if (!sendText(link, buf)) {
    rep.restore = "link";
    return;
  }
  std::string line;
  if (!in.line(line)) {
    rep.restore = in.closed() ? "closed" : "link";
    return;
  }
  Line l = splitLine(line);
  if (l.is("error")) {
    std::string_view why;
    rep.restore = l.value("reason", why) && why == "restore_gone" ? "gone" : "bad_reply";
    return;
  }
  if (!want) {
    // What the Mac offers, for the person to see and confirm.
    SyncRestoreOffer& f = rep.offer;
    std::string_view v;
    uint32_t n = 0;
    if (!l.is("restore") || l.words.size() < 2 || l.words[1] != "offer" || !l.value("state", v) ||
        !parseHex64(v, f.state) || f.state != offered || !l.id("store", f.store) || !l.number("received", f.received)) {
      rep.restore = "bad_reply";
      return;
    }
    f.settings = l.value("settings", v) && v == "yes";
    if (l.number("memos", n)) f.memos = static_cast<int>(n);
    if (l.number("tasks", n)) f.tasks = static_cast<int>(n);
    if (l.number("events", n)) f.events = static_cast<int>(n);
    if (l.number("card-records", n)) f.cardRecords = static_cast<int>(n);
    if (l.value("taken", v) && v != "-") f.taken = std::string(v);
    rep.restore = wanted && o.restoreApply && !macHoldsUs ? "no_backup" : "offered";
    return;
  }
  // The files, read whole before anything is checked or applied.
  uint64_t state = 0;
  uint32_t count = 0;
  std::string_view v;
  if (!l.is("restore") || !l.value("state", v) || !parseHex64(v, state) || state != offered ||
      !l.number("files", count) || count == 0 || count > kSyncMaxRestoreFiles) {
    rep.restore = "bad_reply";
    return;
  }
  std::vector<std::pair<std::string, Text>> files;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t bytes = 0;
    std::string_view name;
    if (!in.line(line)) {
      rep.restore = in.closed() ? "closed" : "link";
      return;
    }
    l = splitLine(line);
    if (!l.is("file") || !l.value("name", name) || !l.number("bytes", bytes) || bytes > kSyncMaxRestoreFile) {
      rep.restore = "bad_reply";
      return;
    }
    Text text;
    if (!in.bytes(bytes, text)) {
      rep.restore = in.closed() ? "closed" : "link";
      return;
    }
    rep.restoreBytes += bytes;
    files.push_back({std::string(name), std::move(text)});
  }
  if (!in.line(line) || !splitLine(line).is("end")) {
    rep.restore = in.closed() ? "closed" : "bad_reply";
    return;
  }
  if (o.cutAfter == 7) {
    rep.restore = "cut";
    return;
  }
  const bool ok = o.restoreApply(o.restoreContext, files, state, rep.restored);
  if (ok) {
    std::snprintf(buf, sizeof(buf), "restore applied changed=%d added=%d removed=%d unchanged=%d settings=%s\n",
                  rep.restored.changed, rep.restored.added, rep.restored.removed, rep.restored.unchanged,
                  rep.restored.settings ? "yes" : "no");
  } else {
    std::snprintf(buf, sizeof(buf), "restore refused reason=%s\n", rep.restored.failed);
  }
  rep.restore = ok ? "applied" : "refused";
  sendText(link, buf);
}

// Step 8.
void runOutside(SyncLink& link, Reader& in, const DeviceSyncOptions& o, DeviceSyncReport& rep) {
  char buf[kSyncMaxLine];
  if (o.onStep && !o.onStep(o.stepContext, 8, rep)) {
    rep.outside = "stopped";
    return;
  }
  static const std::vector<OutsideCalendar> kNone;
  const std::vector<OutsideCalendar>& held = o.outside ? o.outside->calendars() : kNone;
  const uint64_t mine = o.outside ? o.outside->state() : 0;
  rep.outsideCalendars = static_cast<int>(held.size());
  rep.outsideEvents = o.outside ? o.outside->eventCount() : 0;
  if (mine == rep.desktopOutside) {
    std::snprintf(buf, sizeof(buf), "outside unchanged state=%016" PRIx64 "\n", mine);
    rep.outside = sendText(link, buf) ? "unchanged" : "link";
    return;
  }
  {
    std::snprintf(buf, sizeof(buf), "outside have state=%016" PRIx64 " count=%u\n", mine,
                  static_cast<unsigned>(held.size()));
    std::string out = buf;
    for (const OutsideCalendar& c : held) {
      std::snprintf(buf, sizeof(buf), "calendar id=%s state=%016" PRIx64 "\n", idText(c.id).c_str(), c.state);
      out += buf;
    }
    out += "end\n";
    if (!sendText(link, out)) {
      rep.outside = "link";
      return;
    }
  }
  // The Mac's calendars, read whole before anything is kept.
  std::string line;
  auto lost = [&]() { rep.outside = in.closed() ? "closed" : "link"; };
  if (!in.line(line)) return lost();
  Line l = splitLine(line);
  uint64_t total = 0;
  uint32_t count = 0;
  std::string_view v;
  if (!l.is("outside") || !l.value("state", v) || !parseHex64(v, total) || !l.number("count", count)) {
    rep.outside = "bad_reply";
    return;
  }
  const char* why = nullptr;
  if (count > static_cast<uint32_t>(kOutsideMaxCalendars)) why = "full";
  std::vector<OutsideCalendar> next;
  int events = 0;
  for (uint32_t i = 0; i < count; ++i) {
    if (!in.line(line)) return lost();
    l = splitLine(line);
    OutsideCalendar c;
    if (!l.is("calendar") || !l.id("id", c.id)) {
      rep.outside = "bad_reply";
      return;
    }
    if (l.words.size() >= 2 && l.words[1] == "same") {
      // Held as it is: kept.
      const OutsideCalendar* have = nullptr;
      for (const OutsideCalendar& h : held)
        if (h.id == c.id) have = &h;
      if (!have) {
        why = why ? why : "state";
      } else {
        c = *have;
        events += static_cast<int>(c.events.size());
      }
      if (!why) next.push_back(std::move(c));
      continue;
    }
    uint32_t n = 0;
    if (!l.value("state", v) || !parseHex64(v, c.state) || !l.number("events", n) || !nameValue(line, c.name)) {
      rep.outside = "bad_reply";
      return;
    }
    events += static_cast<int>(n);
    if (events > kOutsideMaxEvents) why = "full";
    for (uint32_t k = 0; k < n; ++k) {
      uint32_t bytes = 0;
      if (!in.line(line)) return lost();
      l = splitLine(line);
      if (!l.is("event") || !l.number("bytes", bytes) || bytes > kSyncMaxRecordBytes) {
        rep.outside = "bad_reply";
        return;
      }
      if (rep.outsideBytes + bytes > kOutsideMaxBytes) {
        // More than the device takes: read no further; the session ends.
        rep.outside = "refused";
        rep.outsideWhy = "full";
        sendText(link, "outside refused reason=full\n");
        return;
      }
      Text text;
      if (!in.bytes(bytes, text)) return lost();
      rep.outsideBytes += bytes;
      CardRecord r;
      if (!why && !readOutsideEvent(text.data(), text.size(), r)) why = "damaged";
      if (!why) c.events.push_back(std::move(text));
    }
    ++rep.outsideSent;
    if (!why && outsideCalendarState(c) != c.state) why = "damaged";
    if (!why) next.push_back(std::move(c));
  }
  if (!in.line(line) || !splitLine(line).is("end")) {
    rep.outside = in.closed() ? "closed" : "bad_reply";
    return;
  }
  if (!why && outsideState(next) != total) why = "state";
  if (o.cutAfter == 8) {
    rep.outside = "cut";
    return;
  }
  if (!why && !o.outside) why = "unavailable";
  if (why) {
    rep.outside = "refused";
    rep.outsideWhy = why;
    std::snprintf(buf, sizeof(buf), "outside refused reason=%s\n", why);
    sendText(link, buf);
    return;
  }
  rep.outsideCalendars = static_cast<int>(next.size());
  rep.outsideEvents = events;
  rep.outsideStored = o.outside->replace(std::move(next));
  rep.outside = "applied";
  std::snprintf(buf, sizeof(buf), "outside applied calendars=%d events=%d\n", rep.outsideCalendars, events);
  sendText(link, buf);
}

}  // namespace

DeviceSyncReport runDeviceSync(Collection& c, uint32_t storeId, SyncMarks& marks, SyncLink& link,
                               const DeviceSyncOptions& o) {
  DeviceSyncReport rep;
  Reader in(link);
  std::string line;
  char buf[kSyncMaxLine];
  auto fail = [&](const char* reason) {
    rep.reason = reason;
    return rep;
  };
  auto readLine = [&](Line& l) {
    if (!in.line(line)) return false;
    l = splitLine(line);
    return true;
  };
  auto lost = [&]() { return fail(in.closed() ? "closed" : "link"); };

  // 1. Which store this is; the desktop says who it is and how far it has.
  rep.step = 1;
  if (!sendText(link, syncHelloLine(storeId, o.app, o.firmware))) return fail("link");
  if (o.cutAfter == 1) return fail("cut");
  Line l;
  if (!readLine(l)) return lost();
  uint32_t version = 0;
  if (l.is("error")) {
    // A desktop of another sync version says its own: nothing changed.
    if (l.number("sync", version)) {
      rep.desktopVersion = static_cast<int>(version);
      return fail("version");
    }
    // The desktop syncs with another device: nothing changed.
    std::string_view why;
    if (l.value("reason", why) && why == "other_device") return fail("other_device");
    return fail("error");
  }
  uint32_t desktopSince = 0;
  if (l.words.size() < 2 || l.words[0] != "pxos-sync" || !parseDec(l.words[1], version)) return fail("bad_reply");
  rep.desktopVersion = static_cast<int>(version);
  if (version != static_cast<uint32_t>(kSyncProtocolVersion)) return fail("version");
  if (!l.id("desktop", rep.desktop) || !l.number("since", desktopSince)) return fail("bad_reply");
  uint64_t restoreOffered = 0;
  {
    std::string_view b;
    if (!l.value("backup", b) || !parseHex64(b, rep.desktopBackup)) return fail("bad_reply");
    if (!l.value("restore", b) || !parseHex64(b, restoreOffered)) return fail("bad_reply");
    if (!l.value("outside", b) || !parseHex64(b, rep.desktopOutside)) return fail("bad_reply");
  }

  // 2. Every change after the lower of the two marks: the device's own for
  // this desktop, and the desktop's (lower when it lost its state).
  rep.step = 2;
  if (o.onStep && !o.onStep(o.stepContext, 2, rep)) return fail("stopped");
  const uint32_t deviceMark = marks.mark(rep.desktop, o.app);
  rep.since = deviceMark < desktopSince ? deviceMark : desktopSince;
  rep.top = c.seq();
  {
    const std::vector<const Record*> changed = c.changedAfter(rep.since);
    std::string out;
    std::snprintf(buf, sizeof(buf), "changes since=%" PRIu32 " top=%" PRIu32 " count=%u\n", rep.since, rep.top,
                  static_cast<unsigned>(changed.size()));
    out += buf;
    for (const Record* r : changed) {
      if (r->deleted) {
        std::snprintf(buf, sizeof(buf), "deleted id=%s rev=%" PRIu32 "\n", idText(r->id).c_str(), r->rev);
        out += buf;
        ++rep.deletions;
      } else {
        // The card's form: a category by its name.
        const Text card = c.cardTextOf(*r);
        std::snprintf(buf, sizeof(buf), "record bytes=%u\n", static_cast<unsigned>(card.size()));
        out += buf;
        out.append(card.data(), card.size());
        out += "\n";
        ++rep.records;
      }
    }
    // The category names, every one, each with its number, which never
    // changes: how the desktop tells a rename from a new name.
    if (o.categories) {
      const CategoryList& list = o.categories->list(o.categoryApp);
      std::snprintf(buf, sizeof(buf), "categories count=%d\n", list.count());
      out += buf;
      for (int i = 0; i < list.count(); ++i) {
        std::snprintf(buf, sizeof(buf), "category number=%" PRIu32 " name=%s\n", list.at(i).number,
                      list.at(i).name.c_str());
        out += buf;
      }
    } else {
      out += "categories count=0\n";
    }
    out += "end\n";
    if (!sendText(link, out)) return fail("link");
  }
  if (o.cutAfter == 2) return fail("cut");

  // 3. The desktop's writes: read whole, then applied.
  rep.step = 3;
  if (o.onStep && !o.onStep(o.stepContext, 3, rep)) return fail("stopped");
  if (!readLine(l)) return lost();
  if (l.is("error")) return fail("error");
  uint32_t count = 0;
  if (!l.is("writes") || !l.number("count", count) || count > static_cast<uint32_t>(kSyncMaxWrites))
    return fail("bad_reply");
  std::vector<Write> writes;
  writes.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    if (!readLine(l)) return lost();
    Write w;
    uint32_t bytes = 0;
    if (l.is("delete") && l.id("id", w.id) && l.number("rev", w.expect)) {
      w.remove = true;
    } else if (l.is("category") && l.words.size() >= 2 && l.words[1] == "add" && nameValue(line, w.name)) {
      w.category = Write::Category::Add;
    } else if (l.is("category") && l.words.size() >= 2 && l.words[1] == "rename" && l.number("number", w.number) &&
               nameValue(line, w.name)) {
      w.category = Write::Category::Rename;
    } else if (l.is("category") && l.words.size() >= 2 && l.words[1] == "delete" && l.number("number", w.number)) {
      w.category = Write::Category::Delete;
    } else if (l.is("write") && l.number("bytes", bytes) && bytes <= kSyncMaxRecordBytes) {
      std::string text;
      if (!in.bytes(bytes, text)) return lost();
      w.good = parseCardRecord(reinterpret_cast<const uint8_t*>(text.data()), text.size(), w.record) &&
               w.record.hash == w.record.contentHash;
      w.id = w.record.id;
      w.expect = w.record.rev;
      if (!w.good) {
        const CardHeader h = parseCardFile(reinterpret_cast<const uint8_t*>(text.data()), text.size());
        if (!h.idLine) return fail("bad_reply");
        w.id = h.id;
      }
    } else {
      return fail("bad_reply");
    }
    writes.push_back(std::move(w));
  }
  if (!readLine(l) || !l.is("end")) return fail("bad_reply");
  rep.writes = static_cast<int>(writes.size());

  const uint32_t seqBefore = c.seq();
  std::string results;
  CardForm* form = c.cardForm();
  for (const Write& w : writes) {
    if (w.category != Write::Category::None) {
      // A change to the names: applied to the list, saved at once.
      ++rep.categoryWrites;
      const char* refused = nullptr;
      uint32_t number = w.number;
      bool stored = true;
      Categories* cats = o.categories;
      const int app = o.categoryApp;
      if (!cats) {
        refused = "no_categories";
      } else if (w.category == Write::Category::Add) {
        // A name held already is that category: both sides added it.
        const Category* have = cats->list(app).findName(trimName(w.name));
        number = have ? have->number : cats->add(app, w.name, stored);
        if (!number) refused = cats->list(app).full() ? "full" : "name";
      } else if (w.category == Write::Category::Rename) {
        const Category* cur = cats->list(app).find(number);
        if (!cur) {
          refused = "unknown";
        } else if (cur->name != trimName(w.name) && !cats->rename(app, number, w.name, stored)) {
          refused = "name";
        } else {
          // The card files name it: written again in the background.
          std::vector<uint32_t> ids;
          for (int i = 0; i < c.count(); ++i)
            if (categoryOf(c.at(i).fields) == number) ids.push_back(c.at(i).id);
          c.recopy(ids);
        }
      } else {
        bool used = false;
        for (int i = 0; i < c.count() && !used; ++i) used = categoryOf(c.at(i).fields) == number;
        if (used) {
          refused = "in_use";
        } else if (cats->list(app).holds(number) && !cats->remove(app, number, stored)) {
          refused = "unknown";
        }
      }
      if (!refused && !stored) refused = "not_stored";
      if (refused) {
        std::snprintf(buf, sizeof(buf), "category refused number=%" PRIu32 " reason=%s\n", number, refused);
      } else {
        ++rep.categoryApplied;
        std::snprintf(buf, sizeof(buf), "category applied number=%" PRIu32 "\n", number);
      }
      results += buf;
      continue;
    }
    Collection::SyncWrite r;
    if (w.remove) {
      r = c.applySyncDelete(w.id, w.expect);
    } else if (!w.good || w.record.body.size() > o.maxBody) {
      r.reason = w.good ? "too_large" : "damaged";
      const int i = c.indexOf(w.id);
      r.rev = i >= 0 ? c.at(i).rev : 0;
    } else {
      const std::string title = o.title ? o.title(w.record.body) : std::string();
      // From the card's form: a category's name to its number, a name the
      // device does not hold made now (as Import does), or Unfiled when the
      // list is full.
      Fields fields = w.record.fields;
      if (form) {
        CardResolve made;
        form->fromCard(fields);
        form->resolve(fields, made);
      }
      r = c.applySyncWrite(w.id, w.expect, w.record.v, title, fields, w.record.body);
    }
    if (r.applied) {
      ++rep.applied;
      std::snprintf(buf, sizeof(buf), "applied id=%s rev=%" PRIu32 "\n", idText(w.id).c_str(), r.rev);
    } else {
      ++rep.refused;
      std::snprintf(buf, sizeof(buf), "refused id=%s rev=%" PRIu32 " reason=%s\n", idText(w.id).c_str(), r.rev,
                    r.reason);
    }
    results += buf;
  }
  // The session's writes go to flash in one write. If they did not, they
  // stay in memory, the next save writes them, and the next session sends
  // them back as the device's changes.
  if (rep.applied > 0 && !c.flush()) return fail("not_stored");
  // What the desktop will have once it reads the results: everything up to
  // `top`, and the writes it sent, when nothing else changed in between
  // (the session runs on the main loop, so nothing should have).
  rep.through = seqBefore == rep.top ? c.seq() : rep.top;
  if (o.cutAfter == 3) return fail("cut");

  // 4. Which applied.
  rep.step = 4;
  if (o.onStep && !o.onStep(o.stepContext, 4, rep)) return fail("stopped");
  std::snprintf(buf, sizeof(buf), "results count=%u through=%" PRIu32 "\n", static_cast<unsigned>(writes.size()),
                rep.through);
  std::string out = buf;
  out += results;
  out += "end\n";
  if (!sendText(link, out)) return fail("link");
  if (o.cutAfter == 4) return fail("cut");

  // 5. The desktop has it all: its mark moves, and deletions it holds may
  // be forgotten at the next compaction.
  rep.step = 5;
  if (o.onStep && !o.onStep(o.stepContext, 5, rep)) return fail("stopped");
  if (!readLine(l)) return lost();
  uint32_t through = 0;
  if (!l.is("ack") || !l.number("through", through) || through != rep.through) return fail("bad_reply");
  const bool markStored = marks.set(rep.desktop, o.app, through);
  c.holdDeletionsAfter(marks.holdFor(o.app));
  if (!markStored) return fail("mark_not_stored");
  rep.ok = true;

  // 6. The whole device's backup, when the desktop's newest holds
  // something else. The memos are settled by now: what happens to the
  // backup is reported apart (rep.backup).
  rep.step = 6;
  if (!sendBackup(link, in, o, rep)) return rep;

  // 7. A restore, only when the Mac offers one.
  if (restoreOffered == 0) {
    if (o.restoreWant) rep.restore = "withdrawn";
  } else {
    rep.step = 7;
    runRestore(link, in, o, restoreOffered, rep);
    // Ended where the link can carry nothing more.
    for (const char* stop : {"stopped", "link", "closed", "bad_reply", "cut"})
      if (std::strcmp(rep.restore, stop) == 0) return rep;
  }

  // 8. The Mac's own calendars, when its differ from the device's.
  rep.step = 8;
  runOutside(link, in, o, rep);
  return rep;
}

}  // namespace store
