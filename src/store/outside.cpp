#include "outside.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace store {

namespace {

constexpr const char* kFirstLine = "pxos outside 1";

uint64_t fnv(uint64_t h, const char* p, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    h ^= static_cast<uint8_t>(p[i]);
    h *= 0x100000001b3ull;
  }
  return h;
}

// The value of " key=" in a line, up to the next space ("name" runs to the
// line's end).
bool word(std::string_view line, std::string_view key, std::string_view& out) {
  const std::string k = " " + std::string(key) + "=";
  const size_t at = line.find(k);
  if (at == std::string_view::npos) return false;
  const size_t from = at + k.size();
  const size_t end = key == "name" ? line.size() : line.find(' ', from);
  out = line.substr(from, end == std::string_view::npos ? line.size() - from : end - from);
  return true;
}

bool hex64(std::string_view s, uint64_t& out) {
  if (s.size() != 16) return false;
  out = 0;
  for (char c : s) {
    const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (d < 0) return false;
    out = out << 4 | static_cast<uint64_t>(d);
  }
  return true;
}

bool dec(std::string_view s, uint32_t& out) {
  if (s.empty() || s.size() > 9) return false;
  out = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    out = out * 10 + static_cast<uint32_t>(c - '0');
  }
  return true;
}

}  // namespace

uint64_t outsideCalendarState(const OutsideCalendar& c) {
  uint64_t h = fnv(0xcbf29ce484222325ull, c.name.data(), c.name.size());
  h = fnv(h, "\n", 1);
  for (const Text& e : c.events) {
    h = fnv(h, e.data(), e.size());
    h = fnv(h, "\n", 1);
  }
  return h;
}

uint64_t outsideState(const std::vector<OutsideCalendar>& calendars) {
  if (calendars.empty()) return 0;
  uint64_t h = 0xcbf29ce484222325ull;
  for (const OutsideCalendar& c : calendars) {
    char line[40];
    char id[9];
    formatId(c.id, id);
    const int n = std::snprintf(line, sizeof(line), "%s %016" PRIx64 "\n", id, c.state);
    h = fnv(h, line, static_cast<size_t>(n));
  }
  return h;
}

bool readOutsideEvent(const char* p, size_t n, CardRecord& out) {
  if (!parseCardRecord(reinterpret_cast<const uint8_t*>(p), n, out) || out.hash != out.contentHash) return false;
  bool start = false, end = false;
  for (const Field& f : out.fields) {
    start = start || f.key == std::string_view("start");
    end = end || f.key == std::string_view("end");
  }
  return start && end;
}

int OutsideStore::eventCount() const {
  int n = 0;
  for (const OutsideCalendar& c : calendars_) n += static_cast<int>(c.events.size());
  return n;
}

std::string OutsideStore::fileText(const std::vector<OutsideCalendar>& calendars) {
  std::string out = kFirstLine;
  out += "\n";
  for (const OutsideCalendar& c : calendars) {
    char id[9];
    formatId(c.id, id);
    char line[96];
    std::snprintf(line, sizeof(line), "calendar id=%s state=%016" PRIx64 " events=%u name=", id, c.state,
                  static_cast<unsigned>(c.events.size()));
    out += line;
    out += c.name;
    out += "\n";
    for (const Text& e : c.events) {
      std::snprintf(line, sizeof(line), "event bytes=%u\n", static_cast<unsigned>(e.size()));
      out += line;
      out.append(e.data(), e.size());
      out += "\n";
    }
  }
  out += "end\n";
  return out;
}

bool OutsideStore::parseFile(const uint8_t* p, size_t n, std::vector<OutsideCalendar>& out) {
  out.clear();
  const char* s = reinterpret_cast<const char*>(p);
  size_t pos = 0;
  auto line = [&](std::string_view& l) {
    const void* nl = std::memchr(s + pos, '\n', n - pos);
    if (!nl) return false;
    const size_t end = static_cast<size_t>(static_cast<const char*>(nl) - s);
    l = std::string_view(s + pos, end - pos);
    pos = end + 1;
    return true;
  };
  std::string_view l;
  if (!line(l) || l != kFirstLine) return false;
  int events = 0;
  for (;;) {
    if (!line(l)) return false;
    if (l == "end") break;
    OutsideCalendar c;
    std::string_view v, name;
    uint32_t count = 0;
    if (l.substr(0, 9) != "calendar " || !word(l, "id", v) || !parseId(v.data(), v.size(), c.id) ||
        !word(l, "state", v) || !hex64(v, c.state) || !word(l, "events", v) || !dec(v, count) ||
        !word(l, "name", name))
      return false;
    c.name = std::string(name);
    events += static_cast<int>(count);
    if (events > kOutsideMaxEvents || static_cast<int>(out.size()) >= kOutsideMaxCalendars) return false;
    c.events.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t bytes = 0;
      if (!line(l) || l.substr(0, 6) != "event " || !word(l, "bytes", v) || !dec(v, bytes) || bytes > n - pos ||
          pos + bytes >= n || s[pos + bytes] != '\n')
        return false;
      CardRecord r;
      if (!readOutsideEvent(s + pos, bytes, r)) return false;
      c.events.emplace_back(s + pos, bytes);
      pos += bytes + 1;
    }
    if (outsideCalendarState(c) != c.state) return false;
    out.push_back(std::move(c));
  }
  return true;
}

OutsideStore::LoadReport OutsideStore::load() {
  LoadReport r;
  calendars_.clear();
  state_ = 0;
  ++generation_;
  if (!files_ || !files_->exists(kOutsideFile)) return r;
  std::vector<uint8_t> bytes;
  std::vector<OutsideCalendar> cals;
  if (!files_->read(kOutsideFile, bytes) || !parseFile(bytes.data(), bytes.size(), cals)) {
    // Left as it is, and not shown: the next sync sends them again (this
    // device says it holds none), and that replaces the file.
    r.ok = false;
    return r;
  }
  calendars_ = std::move(cals);
  state_ = outsideState(calendars_);
  r.calendars = static_cast<int>(calendars_.size());
  r.events = eventCount();
  return r;
}

bool OutsideStore::replace(std::vector<OutsideCalendar>&& calendars) {
  calendars_ = std::move(calendars);
  state_ = outsideState(calendars_);
  ++generation_;
  if (!files_) return true;
  if (calendars_.empty()) return !files_->exists(kOutsideFile) || files_->remove(kOutsideFile);
  const std::string text = fileText(calendars_);
  return files_->replace(kOutsideFile, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

}  // namespace store
