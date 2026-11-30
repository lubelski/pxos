#include "record.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

#include "../ui/clock.h"

namespace store {

namespace {

constexpr const char* kReserved[] = {"id", "v", "rev", "hash", "created", "modified"};

constexpr uint64_t kFnvOffset = 0xcbf29ce484222325ull;
constexpr uint64_t kFnvPrime = 0x100000001b3ull;

uint64_t fnv(uint64_t h, const char* p, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    h ^= static_cast<uint8_t>(p[i]);
    h *= kFnvPrime;
  }
  return h;
}

bool hexValue(char c, uint32_t& d) {
  if (c >= '0' && c <= '9') {
    d = static_cast<uint32_t>(c - '0');
  } else if (c >= 'a' && c <= 'f') {
    d = static_cast<uint32_t>(c - 'a' + 10);
  } else {
    return false;
  }
  return true;
}

bool parseHex64(const char* s, size_t n, uint64_t& out) {
  if (n == 0 || n > 16) return false;
  uint64_t v = 0;
  for (size_t i = 0; i < n; ++i) {
    uint32_t d;
    if (!hexValue(s[i], d)) return false;
    v = v << 4 | d;
  }
  out = v;
  return true;
}

bool parseDec32(const char* s, size_t n, uint32_t& out) {
  if (n == 0 || n > 10) return false;
  uint64_t v = 0;
  for (size_t i = 0; i < n; ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + static_cast<uint64_t>(s[i] - '0');
  }
  if (v > UINT32_MAX) return false;
  out = static_cast<uint32_t>(v);
  return true;
}

// Keeps only what the first line said.
CardHeader notOurs(const CardHeader& h) {
  CardHeader out;
  out.idLine = h.idLine;
  out.id = h.idLine ? h.id : 0;
  return out;
}

}  // namespace

bool reservedKey(const std::string& key) {
  for (const char* r : kReserved)
    if (key == r) return true;
  return false;
}

bool validFieldKey(const std::string& key) {
  if (key.empty() || key.size() > 32 || reservedKey(key)) return false;
  for (char c : key)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  return true;
}

bool validFieldValue(const std::string& value) {
  return value.size() <= 1000 && value.find_first_of("\r\n") == std::string::npos;
}

uint64_t contentHash(const std::vector<Field>& fields, const std::string& body) {
  uint64_t h = kFnvOffset;
  for (const Field& f : fields) {
    h = fnv(h, f.key.data(), f.key.size());
    h = fnv(h, ": ", 2);
    h = fnv(h, f.value.data(), f.value.size());
    h = fnv(h, "\n", 1);
  }
  h = fnv(h, "\n", 1);
  return fnv(h, body.data(), body.size());
}

void formatId(uint32_t id, char out[9]) { std::snprintf(out, 9, "%08" PRIx32, id); }

bool parseId(const char* s, size_t n, uint32_t& id) {
  if (n != 8) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < n; ++i) {
    uint32_t d;
    if (!hexValue(s[i], d)) return false;
    v = v << 4 | d;
  }
  if (v == 0) return false;
  id = v;
  return true;
}

void formatTime(int64_t seconds, char* out, size_t len) {
  const ui::DateTime t = ui::fromSeconds(seconds);
  std::snprintf(out, len, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

std::string cardText(const Record& r) {
  char line[64], id[9];
  formatId(r.id, id);
  std::string out;
  out.reserve(160 + r.body.size());
  std::snprintf(line, sizeof(line), "id: %s\n", id);
  out += line;
  std::snprintf(line, sizeof(line), "v: %u\n", static_cast<unsigned>(r.v));
  out += line;
  std::snprintf(line, sizeof(line), "rev: %" PRIu32 "\n", r.rev);
  out += line;
  std::snprintf(line, sizeof(line), "hash: %016" PRIx64 "\n", r.hash);
  out += line;
  if (r.created != kNoTime) {
    char t[24];
    formatTime(r.created, t, sizeof(t));
    out += "created: ";
    out += t;
    out += "\n";
  }
  if (r.modified != kNoTime) {
    char t[24];
    formatTime(r.modified, t, sizeof(t));
    out += "modified: ";
    out += t;
    out += "\n";
  }
  for (const Field& f : r.fields) {
    out += f.key;
    out += ": ";
    out += f.value;
    out += "\n";
  }
  out += "\n";
  out += r.body;
  return out;
}

std::string cardName(uint32_t id, bool temp) {
  char name[16];
  formatId(id, name);
  std::strcat(name, temp ? ".tmp" : ".txt");
  return name;
}

CardHeader parseCardFile(const uint8_t* p, size_t n) {
  CardHeader h;
  const char* s = reinterpret_cast<const char*>(p);
  size_t pos = 0;
  bool first = true, haveRev = false, haveHash = false, blank = false;
  uint64_t content = kFnvOffset;
  while (pos < n) {
    const void* nl = std::memchr(s + pos, '\n', n - pos);
    if (!nl) break;  // no blank line: not one of ours
    const size_t end = static_cast<size_t>(static_cast<const char*>(nl) - s);
    const char* line = s + pos;
    const size_t len = end - pos;
    pos = end + 1;
    if (len == 0) {
      blank = true;
      break;
    }
    const void* colon = std::memchr(line, ':', len);
    if (!colon) return notOurs(h);
    const size_t klen = static_cast<size_t>(static_cast<const char*>(colon) - line);
    if (klen + 1 >= len || line[klen + 1] != ' ') return notOurs(h);
    const std::string key(line, klen);
    const char* value = line + klen + 2;
    const size_t vlen = len - klen - 2;
    if (first) {
      if (key != "id" || !parseId(value, vlen, h.id)) return CardHeader{};
      h.idLine = true;
      first = false;
    } else if (key == "rev") {
      haveRev = parseDec32(value, vlen, h.rev);
    } else if (key == "hash") {
      haveHash = parseHex64(value, vlen, h.hash);
    } else if (!reservedKey(key)) {
      content = fnv(content, line, len);
      content = fnv(content, "\n", 1);
    }
  }
  if (first) return CardHeader{};  // not even a whole first line
  if (!blank || !haveRev || !haveHash) return notOurs(h);
  content = fnv(content, "\n", 1);
  h.contentHash = fnv(content, s + pos, n - pos);
  h.ours = true;
  return h;
}

}  // namespace store
