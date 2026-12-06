#include "snapshot.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../ui/clock.h"

namespace store {

namespace {

bool digits(std::string_view s) {
  if (s.empty()) return false;
  for (char c : s)
    if (c < '0' || c > '9') return false;
  return true;
}

uint64_t dec(std::string_view s) {
  uint64_t v = 0;
  for (char c : s) v = v * 10 + static_cast<uint64_t>(c - '0');
  return v;
}

bool hex(std::string_view s, uint64_t& out) {
  if (s.empty() || s.size() > 16) return false;
  uint64_t v = 0;
  for (char c : s) {
    uint64_t d;
    if (c >= '0' && c <= '9') {
      d = static_cast<uint64_t>(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      d = static_cast<uint64_t>(c - 'a' + 10);
    } else {
      return false;
    }
    v = v << 4 | d;
  }
  out = v;
  return true;
}

// "2026-11-30T10:00:00" back to seconds since 2000-01-01.
bool parseTime(std::string_view s, int64_t& out) {
  if (s.size() != 19 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s[16] != ':') return false;
  const std::string_view parts[6] = {s.substr(0, 4), s.substr(5, 2), s.substr(8, 2),
                                     s.substr(11, 2), s.substr(14, 2), s.substr(17, 2)};
  for (const auto& p : parts)
    if (!digits(p)) return false;
  ui::DateTime t;
  t.year = static_cast<int>(dec(parts[0]));
  t.month = static_cast<int>(dec(parts[1]));
  t.day = static_cast<int>(dec(parts[2]));
  t.hour = static_cast<int>(dec(parts[3]));
  t.minute = static_cast<int>(dec(parts[4]));
  t.second = static_cast<int>(dec(parts[5]));
  if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31 || t.hour > 23 || t.minute > 59 || t.second > 59)
    return false;
  out = ui::toSeconds(t);
  return true;
}

// Calls `f(key, value)` for each "key: value" line of the text, after its
// first line. Stops at a blank line.
template <class F>
void eachLine(const uint8_t* p, size_t n, F f) {
  const std::string_view s(reinterpret_cast<const char*>(p), n);
  size_t pos = s.find('\n');
  while (pos != std::string_view::npos && pos + 1 < s.size()) {
    const size_t start = pos + 1;
    size_t end = s.find('\n', start);
    if (end == std::string_view::npos) end = s.size();
    const std::string_view line = s.substr(start, end - start);
    if (line.empty()) return;
    const size_t colon = line.find(": ");
    if (colon != std::string_view::npos) f(line.substr(0, colon), line.substr(colon + 2));
    pos = end < s.size() ? end : std::string_view::npos;
  }
}

std::string_view firstLine(const uint8_t* p, size_t n) {
  const std::string_view s(reinterpret_cast<const char*>(p), n);
  return s.substr(0, s.find('\n'));
}

}  // namespace

std::string snapshotFolderName(uint32_t number, int64_t taken) {
  char buf[32];
  if (taken == kNoTime) {
    std::snprintf(buf, sizeof(buf), "%04" PRIu32, number);
  } else {
    const ui::DateTime t = ui::fromSeconds(taken);
    std::snprintf(buf, sizeof(buf), "%04" PRIu32 "-%04d-%02d-%02d", number, t.year, t.month, t.day);
  }
  return buf;
}

bool parseSnapshotFolderName(std::string_view name, uint32_t& number) {
  const size_t dash = name.find('-');
  const std::string_view num = name.substr(0, dash);
  if (num.size() < 4 || num.size() > 9 || !digits(num)) return false;
  if (dash != std::string_view::npos) {
    const std::string_view date = name.substr(dash + 1);
    if (date.size() != 10 || date[4] != '-' || date[7] != '-' || !digits(date.substr(0, 4)) ||
        !digits(date.substr(5, 2)) || !digits(date.substr(8, 2)))
      return false;
  }
  const uint64_t v = dec(num);
  if (v == 0) return false;
  number = static_cast<uint32_t>(v);
  return true;
}

size_t ourLinePrefixLength(const uint8_t* p, size_t n) {
  for (const char* prefix : {kOurLinePrefix, kOldLinePrefix}) {
    const size_t k = std::strlen(prefix);
    if (n >= k && std::memcmp(p, prefix, k) == 0) return k;
  }
  return 0;
}

bool ourFileLine(const uint8_t* p, size_t n) { return ourLinePrefixLength(p, n) > 0; }

std::string storeIdText(uint32_t id) {
  char idText[9];
  formatId(id, idText);
  return std::string(kOurLinePrefix) + "store\nid: " + idText + "\n";
}

bool parseStoreIdText(const uint8_t* p, size_t n, uint32_t& id) {
  const size_t prefix = ourLinePrefixLength(p, n);
  if (prefix == 0 || firstLine(p, n).substr(prefix) != "store") return false;
  bool found = false;
  eachLine(p, n, [&](std::string_view k, std::string_view v) {
    if (k == "id" && parseId(v.data(), v.size(), id)) found = true;
  });
  return found;
}

void snapshotAppText(const std::string& app, const List<Text>& cards, int64_t taken, Text& out) {
  char line[96];
  out.clear();
  size_t total = 64;
  for (const Text& c : cards) total += c.size() + 40;
  out.reserve(total);
  std::snprintf(line, sizeof(line), "%ssnapshot: %s, %u record%s\n", kOurLinePrefix, app.c_str(),
                static_cast<unsigned>(cards.size()), cards.size() == 1 ? "" : "s");
  out += line;
  if (taken != kNoTime) {
    char t[24];
    formatTime(taken, t, sizeof(t));
    out += "taken: ";
    out += t;
    out += "\n";
  }
  out += "\n";
  for (const Text& c : cards) {
    const CardHeader h = parseCardFile(reinterpret_cast<const uint8_t*>(c.data()), c.size());
    char id[9];
    formatId(h.id, id);
    std::snprintf(line, sizeof(line), "--- %s, %u bytes ---\n", id, static_cast<unsigned>(c.size()));
    out += line;
    out += c;
    out += "\n";
  }
  out += "--- end ---\n";
}

bool parseSnapshotApp(const uint8_t* p, size_t n, List<CardRecord>& out, int& damaged) {
  out.clear();
  damaged = 0;
  if (!ourFileLine(p, n) || firstLine(p, n).find(" snapshot: ") == std::string_view::npos) return false;
  const std::string_view s(reinterpret_cast<const char*>(p), n);
  // A separator line: "--- <8 hex>, <n> bytes ---" or "--- end ---".
  const auto separator = [&](size_t at, size_t& lineEnd, uint32_t& id, size_t& len, bool& end) {
    lineEnd = s.find('\n', at);
    if (lineEnd == std::string_view::npos) lineEnd = s.size();
    const std::string_view l = s.substr(at, lineEnd - at);
    end = l == "--- end ---";
    if (end) return true;
    if (l.size() < 4 + 8 + 2 + 1 + 6 + 4 || l.substr(0, 4) != "--- " || l.substr(12, 2) != ", ") return false;
    if (l.substr(l.size() - 10) != " bytes ---") return false;
    const std::string_view num = l.substr(14, l.size() - 24);
    if (!digits(num) || num.size() > 9) return false;
    len = static_cast<size_t>(dec(num));
    return parseId(l.data() + 4, 8, id);
  };
  // The first separator: after the header's blank line.
  size_t pos = s.find("\n\n");
  if (pos == std::string_view::npos) return false;
  pos += 2;
  while (pos < s.size()) {
    size_t lineEnd, len = 0;
    uint32_t id = 0;
    bool end = false;
    if (!separator(pos, lineEnd, id, len, end)) {
      // Not where a separator should be: look for the next one.
      ++damaged;
      const size_t next = s.find("\n--- ", pos);
      if (next == std::string_view::npos) break;
      pos = next + 1;
      continue;
    }
    if (end) return true;
    const size_t start = lineEnd + 1;
    CardRecord r;
    if (start + len < s.size() && s[start + len] == '\n' &&
        parseCardRecord(p + start, len, r) && r.id == id) {
      out.push_back(std::move(r));
      pos = start + len + 1;
      continue;
    }
    // The length does not fit: read the record up to the next separator.
    size_t next = s.find("\n--- ", start);
    const size_t stop = next == std::string_view::npos ? s.size() : next;
    if (parseCardRecord(p + start, stop - start, r) && r.id == id) {
      out.push_back(std::move(r));
    } else {
      ++damaged;
    }
    if (next == std::string_view::npos) break;
    pos = next + 1;
  }
  // No "--- end ---": the file was cut short.
  ++damaged;
  return true;
}

std::string manifestText(const Manifest& m) {
  char line[96];
  std::string out;
  std::snprintf(line, sizeof(line), "%ssnapshot %" PRIu32 "\n", kOurLinePrefix, m.number);
  out += line;
  if (m.taken != kNoTime) {
    char t[24];
    formatTime(m.taken, t, sizeof(t));
    out += "taken: ";
    out += t;
    out += "\n";
  }
  char id[9];
  formatId(m.store, id);
  out += "store: ";
  out += id;
  out += "\n";
  std::snprintf(line, sizeof(line), "state: %016" PRIx64 "\n", m.state);
  out += line;
  for (const Manifest::App& a : m.apps) {
    std::snprintf(line, sizeof(line), "%s: %d record%s\n", a.name.c_str(), a.records, a.records == 1 ? "" : "s");
    out += line;
  }
  out += m.settings ? "settings: yes\n" : "settings: no\n";
  if (m.categories) out += "categories: yes\n";
  std::snprintf(line, sizeof(line), "format: %d\n", m.format);
  out += line;
  return out;
}

bool parseManifest(const uint8_t* p, size_t n, Manifest& out) {
  const size_t k = ourLinePrefixLength(p, n);
  if (k == 0) return false;
  const std::string_view first = firstLine(p, n).substr(k);
  const std::string_view prefix = "snapshot ";
  if (first.substr(0, prefix.size()) != prefix) return false;
  const std::string_view num = first.substr(prefix.size());
  if (!digits(num) || num.size() > 9) return false;
  Manifest m;
  m.number = static_cast<uint32_t>(dec(num));
  bool haveStore = false, haveState = false;
  eachLine(p, n, [&](std::string_view k, std::string_view v) {
    if (k == "taken") {
      int64_t t;
      if (parseTime(v, t)) m.taken = t;
    } else if (k == "store") {
      haveStore = parseId(v.data(), v.size(), m.store);
    } else if (k == "state") {
      haveState = hex(v, m.state);
    } else if (k == "settings") {
      m.settings = v == "yes";
    } else if (k == "categories") {
      m.categories = v == "yes";
    } else if (k == "format") {
      if (digits(v) && !v.empty() && v.size() < 6) m.format = static_cast<int>(dec(v));
    } else {
      const size_t sp = v.find(' ');
      const std::string_view count = v.substr(0, sp);
      if (digits(count) && count.size() < 9 && v.substr(sp == std::string_view::npos ? v.size() : sp + 1)
                                                       .substr(0, 6) == "record")
        m.apps.push_back({std::string(k), static_cast<int>(dec(count))});
    }
  });
  if (!haveStore || !haveState) return false;
  out = std::move(m);
  return true;
}

int64_t weekOf(int64_t seconds) {
  // Seconds since 2000-01-01, a Saturday: day 2 is the first Monday.
  int64_t day = seconds / 86400;
  if (seconds < 0 && seconds % 86400) --day;
  const int64_t d = day + 5;
  return d >= 0 ? d / 7 : (d - 6) / 7;
}

std::vector<bool> keepSnapshots(const std::vector<SnapshotEntry>& all) {
  std::vector<size_t> order(all.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return all[a].number > all[b].number; });
  std::vector<bool> keep(all.size(), false);
  // Past the newest: the oldest of each week, newest week first.
  std::vector<std::pair<int64_t, size_t>> weeks;  // week, the index kept for it
  for (size_t k = 0; k < order.size(); ++k) {
    const SnapshotEntry& e = all[order[k]];
    if (static_cast<int>(k) < kKeepNewest) {
      keep[order[k]] = true;
      continue;
    }
    if (e.taken == kNoTime) continue;
    const int64_t w = weekOf(e.taken);
    auto it = std::find_if(weeks.begin(), weeks.end(), [&](const auto& x) { return x.first == w; });
    if (it == weeks.end()) {
      weeks.push_back({w, order[k]});
    } else {
      it->second = order[k];  // older (a lower number) in the same week
    }
  }
  std::sort(weeks.begin(), weeks.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (size_t i = 0; i < weeks.size() && static_cast<int>(i) < kKeepWeekly; ++i) keep[weeks[i].second] = true;
  return keep;
}

void StateHash::bytes(const void* p, size_t n) {
  const auto* b = static_cast<const uint8_t*>(p);
  for (size_t i = 0; i < n; ++i) {
    h_ ^= b[i];
    h_ *= 0x100000001b3ull;
  }
}

void StateHash::app(std::string_view name) {
  bytes("\x01", 1);
  bytes(name.data(), name.size());
}

void StateHash::record(uint32_t id, uint64_t hash) {
  uint8_t b[12];
  for (int i = 0; i < 4; ++i) b[i] = static_cast<uint8_t>(id >> (8 * i));
  for (int i = 0; i < 8; ++i) b[4 + i] = static_cast<uint8_t>(hash >> (8 * i));
  bytes(b, sizeof(b));
}

void StateHash::text(std::string_view s) {
  bytes("\x02", 1);
  bytes(s.data(), s.size());
}

}  // namespace store
