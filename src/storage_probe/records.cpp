#include "records.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace sprobe {

namespace {

constexpr size_t kBodyMin = 260;
constexpr size_t kBodySpan = 1701;  // 260..1960

uint32_t seedFor(const char* id, uint32_t rev) {
  const uint32_t s = fnv1a(reinterpret_cast<const uint8_t*>(id), std::strlen(id)) ^ (rev * 0x9E3779B9u);
  return s ? s : 0x2545F491u;
}

uint32_t next(uint32_t& x) {
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return x;
}

// Reads "<key>: <value>\n" at p. Returns the offset after the newline, or 0.
size_t field(const uint8_t* p, size_t n, const char* key, char* value, size_t valueCap) {
  const size_t k = std::strlen(key);
  if (n < k + 2 || std::memcmp(p, key, k) != 0 || p[k] != ':' || p[k + 1] != ' ') return 0;
  size_t i = k + 2, v = 0;
  for (; i < n && p[i] != '\n'; ++i) {
    if (v + 1 >= valueCap) return 0;
    value[v++] = static_cast<char>(p[i]);
  }
  if (i >= n || v == 0) return 0;  // no newline within the bytes given
  value[v] = '\0';
  return i + 1;
}

bool toU32(const char* s, int base, uint32_t& out) {
  if (!*s) return false;
  uint64_t v = 0;
  for (; *s; ++s) {
    int d;
    if (*s >= '0' && *s <= '9') {
      d = *s - '0';
    } else if (base == 16 && *s >= 'a' && *s <= 'f') {
      d = *s - 'a' + 10;
    } else {
      return false;
    }
    if (d >= base) return false;
    v = v * static_cast<uint64_t>(base) + static_cast<uint64_t>(d);
    if (v > 0xFFFFFFFFull) return false;
  }
  out = static_cast<uint32_t>(v);
  return true;
}

}  // namespace

uint32_t fnv1a(const uint8_t* p, size_t n, uint32_t h) {
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

size_t bodyLength(const char* id, uint32_t rev) {
  uint32_t x = seedFor(id, rev);
  return kBodyMin + next(x) % kBodySpan;
}

size_t makeRecord(const char* id, uint32_t rev, uint8_t* out, size_t cap) {
  if (std::strlen(id) >= sizeof(Header::id)) return 0;
  const size_t bodyLen = bodyLength(id, rev);
  // The body first, at the end of the header's maximum size, so its hash
  // can be written into the header.
  char header[96];
  // Placeholder hash; the header's length does not depend on it.
  int h = std::snprintf(header, sizeof(header), "v: 1\nid: %s\nrev: %lu\nhash: %08lx\n\n", id,
                        static_cast<unsigned long>(rev), 0ul);
  if (h <= 0 || static_cast<size_t>(h) + bodyLen > cap) return 0;
  uint8_t* body = out + h;
  uint32_t x = seedFor(id, rev);
  next(x);  // the draw bodyLength() used
  size_t col = 0;
  for (size_t i = 0; i < bodyLen; ++i) {
    const uint32_t r = next(x);
    char c;
    if (i + 1 == bodyLen || col >= 60) {
      c = '\n';
    } else if (r % 7 == 0 && col > 0 && body[i - 1] != ' ') {
      c = ' ';
    } else {
      c = static_cast<char>('a' + (r >> 8) % 26);
    }
    body[i] = static_cast<uint8_t>(c);
    col = c == '\n' ? 0 : col + 1;
  }
  const uint32_t hash = fnv1a(body, bodyLen);
  h = std::snprintf(header, sizeof(header), "v: 1\nid: %s\nrev: %lu\nhash: %08lx\n\n", id,
                    static_cast<unsigned long>(rev), static_cast<unsigned long>(hash));
  std::memcpy(out, header, static_cast<size_t>(h));
  return static_cast<size_t>(h) + bodyLen;
}

bool parseHeader(const uint8_t* p, size_t n, Header& h) {
  h = Header{};
  char value[24];
  size_t at = 0, used;
  if (!(used = field(p + at, n - at, "v", value, sizeof(value))) || !toU32(value, 10, h.version)) return false;
  at += used;
  if (!(used = field(p + at, n - at, "id", h.id, sizeof(h.id)))) return false;
  at += used;
  if (!(used = field(p + at, n - at, "rev", value, sizeof(value))) || !toU32(value, 10, h.rev)) return false;
  at += used;
  if (!(used = field(p + at, n - at, "hash", value, sizeof(value))) || std::strlen(value) != 8 ||
      !toU32(value, 16, h.hash))
    return false;
  at += used;
  if (at >= n || p[at] != '\n') return false;
  h.bodyStart = at + 1;
  return true;
}

const char* checkName(Check c) {
  switch (c) {
    case Check::Valid:
      return "valid";
    case Check::Empty:
      return "empty";
    case Check::BadHeader:
      return "bad_header";
    case Check::BadHash:
      return "bad_hash";
  }
  return "?";
}

Check checkRecord(const uint8_t* p, size_t n, Header& h) {
  if (n == 0) return Check::Empty;
  if (!parseHeader(p, n, h)) return Check::BadHeader;
  if (fnv1a(p + h.bodyStart, n - h.bodyStart) != h.hash) return Check::BadHash;
  return Check::Valid;
}

bool relativePathOk(const char* rel) {
  return rel && rel[0] != '/' && std::strstr(rel, "..") == nullptr && std::strlen(rel) < 48;
}

void logf(Env& env, const char* fmt, ...) {
  char line[320];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  env.log(line);
}

}  // namespace sprobe
