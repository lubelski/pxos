#include "json.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace json {

namespace {

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Four hex digits at `p` (which has at least four bytes), or -1.
int32_t hex4(const char* p) {
  int32_t v = 0;
  for (int i = 0; i < 4; ++i) {
    const int h = hexValue(p[i]);
    if (h < 0) return -1;
    v = v * 16 + h;
  }
  return v;
}

size_t utf8(uint32_t cp, char* out) {
  if (cp < 0x80) {
    out[0] = static_cast<char>(cp);
    return 1;
  }
  if (cp < 0x800) {
    out[0] = static_cast<char>(0xC0 | (cp >> 6));
    out[1] = static_cast<char>(0x80 | (cp & 0x3F));
    return 2;
  }
  if (cp < 0x10000) {
    out[0] = static_cast<char>(0xE0 | (cp >> 12));
    out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[2] = static_cast<char>(0x80 | (cp & 0x3F));
    return 3;
  }
  out[0] = static_cast<char>(0xF0 | (cp >> 18));
  out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
  out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
  out[3] = static_cast<char>(0x80 | (cp & 0x3F));
  return 4;
}

bool dropAll(void*, const char*, size_t) { return true; }

// Into a std::string, cut at `max` bytes.
struct StringOut {
  std::string* s;
  size_t max;
  bool cut = false;
};
bool toString(void* ctx, const char* bytes, size_t len) {
  StringOut& o = *static_cast<StringOut*>(ctx);
  if (o.cut) return true;
  const size_t room = o.max - o.s->size();
  if (len <= room) {
    o.s->append(bytes, len);
    return true;
  }
  o.s->append(bytes, room);
  o.cut = true;
  return true;
}

// A character cut in two at the string's end taken off.
void dropPartialCharacter(std::string& s) {
  size_t i = s.size();
  int back = 0;
  while (i > 0 && back < 4 && (static_cast<unsigned char>(s[i - 1]) & 0xC0) == 0x80) {
    --i;
    ++back;
  }
  if (i == 0) return;
  const unsigned char lead = static_cast<unsigned char>(s[i - 1]);
  const int need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
  if (back < need) s.resize(i - 1);
}

// Over the source itself: the write point never passes the read point.
struct InPlace {
  char* at;
};
bool toPlace(void* ctx, const char* bytes, size_t len) {
  InPlace& o = *static_cast<InPlace*>(ctx);
  if (o.at != bytes) std::memmove(o.at, bytes, len);
  o.at += len;
  return true;
}

}  // namespace

void Reader::space() {
  while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
}

Type Reader::peek() {
  if (!ok_) return Type::Bad;
  space();
  if (p_ >= end_) return Type::End;
  switch (*p_) {
    case '{':
      return Type::Object;
    case '[':
      return Type::Array;
    case '"':
      return Type::String;
    case 't':
    case 'f':
      return Type::Bool;
    case 'n':
      return Type::Null;
    case '}':
    case ']':
      return Type::End;
    default:
      if (*p_ == '-' || (*p_ >= '0' && *p_ <= '9')) return Type::Number;
      ok_ = false;  // not the start of any value: not JSON
      return Type::Bad;
  }
}

bool Reader::push(bool object) {
  if (depth_ >= kMaxDepth) return fail();
  const uint64_t bit = uint64_t{1} << depth_;
  objects_ = object ? (objects_ | bit) : (objects_ & ~bit);
  firsts_ |= bit;
  ++depth_;
  ++p_;
  return true;
}

bool Reader::enterObject() { return peek() == Type::Object && push(true); }
bool Reader::enterArray() { return peek() == Type::Array && push(false); }

bool Reader::next(char close) {
  if (!ok_) return false;
  if (depth_ == 0) return fail();
  const uint64_t bit = uint64_t{1} << (depth_ - 1);
  if (((objects_ & bit) != 0) != (close == '}')) return fail();  // member() in an array, or element() in an object
  space();
  if (p_ >= end_) return fail();
  if (*p_ == close) {
    ++p_;
    --depth_;
    return false;
  }
  if (!(firsts_ & bit)) {
    if (*p_ != ',') return fail();
    ++p_;
    space();
  }
  firsts_ &= ~bit;
  return true;
}

bool Reader::member(std::string_view& key) {
  if (!next('}')) return false;
  if (p_ >= end_ || *p_ != '"') return fail();
  // The key into key_, cut at kKeyMax, without a heap string.
  struct KeyOut {
    char* buf;
    size_t n;
  } ko{key_, 0};
  auto toKey = [](void* ctx, const char* bytes, size_t len) {
    KeyOut& d = *static_cast<KeyOut*>(ctx);
    const size_t take = len < kKeyMax - d.n ? len : kKeyMax - d.n;
    std::memcpy(d.buf + d.n, bytes, take);
    d.n += take;
    return true;
  };
  if (!decode(toKey, &ko)) return false;
  key_[ko.n] = '\0';
  space();
  if (p_ >= end_ || *p_ != ':') return fail();
  ++p_;
  key = std::string_view(key_, ko.n);
  return true;
}

bool Reader::element() { return next(']'); }

bool Reader::decode(Sink sink, void* ctx) {
  ++p_;  // the opening quote
  const char* run = p_;
  auto flush = [&]() { return p_ == run || sink(ctx, run, static_cast<size_t>(p_ - run)); };
  for (;;) {
    if (p_ >= end_) return fail();
    const unsigned char c = static_cast<unsigned char>(*p_);
    if (c == '"') {
      if (!flush()) return fail();
      ++p_;
      return true;
    }
    if (c < 0x20) return fail();  // a raw control character: not JSON
    if (c != '\\') {
      ++p_;
      continue;
    }
    if (!flush()) return fail();
    if (end_ - p_ < 2) return fail();
    const char e = p_[1];
    p_ += 2;
    char out[4];
    size_t n = 1;
    switch (e) {
      case '"':
      case '\\':
      case '/':
        out[0] = e;
        break;
      case 'b':
        out[0] = '\b';
        break;
      case 'f':
        out[0] = '\f';
        break;
      case 'n':
        out[0] = '\n';
        break;
      case 'r':
        out[0] = '\r';
        break;
      case 't':
        out[0] = '\t';
        break;
      case 'u': {
        if (end_ - p_ < 4) return fail();
        int32_t cp = hex4(p_);
        if (cp < 0) return fail();
        p_ += 4;
        if (cp >= 0xD800 && cp <= 0xDBFF) {
          // A high surrogate: joined with the low one that should follow.
          int32_t low = -1;
          if (end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') low = hex4(p_ + 2);
          if (low >= 0xDC00 && low <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
            p_ += 6;
          } else {
            cp = 0xFFFD;
          }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
          cp = 0xFFFD;  // a low surrogate alone
        } else if (cp == 0) {
          cp = 0xFFFD;  // would end a C string
        }
        n = utf8(static_cast<uint32_t>(cp), out);
        break;
      }
      default:
        return fail();
    }
    if (!sink(ctx, out, n)) return fail();
    run = p_;
  }
}

bool Reader::readString(std::string& out, size_t max) {
  if (peek() != Type::String) return false;
  out.clear();
  StringOut o{&out, max};
  if (!decode(toString, &o)) return false;
  if (o.cut) dropPartialCharacter(out);
  return true;
}

bool Reader::readStringTo(Sink sink, void* ctx) { return peek() == Type::String && decode(sink, ctx); }

bool Reader::readStringInPlace(char*& out, size_t& len) {
  if (!writable_ || peek() != Type::String) return false;
  char* start = writable_ + (p_ - text_) + 1;  // after the quote
  InPlace o{start};
  if (!decode(toPlace, &o)) return false;
  out = start;
  len = static_cast<size_t>(o.at - start);
  return true;
}

bool Reader::scanNumber(const char*& start, size_t& len, bool& whole) {
  start = p_;
  whole = true;
  const char* q = p_;
  if (q < end_ && *q == '-') ++q;
  if (q >= end_) return fail();
  if (*q == '0') {
    ++q;
  } else if (*q >= '1' && *q <= '9') {
    while (q < end_ && *q >= '0' && *q <= '9') ++q;
  } else {
    return fail();
  }
  if (q < end_ && *q == '.') {
    whole = false;
    ++q;
    if (q >= end_ || *q < '0' || *q > '9') return fail();
    while (q < end_ && *q >= '0' && *q <= '9') ++q;
  }
  if (q < end_ && (*q == 'e' || *q == 'E')) {
    whole = false;
    ++q;
    if (q < end_ && (*q == '+' || *q == '-')) ++q;
    if (q >= end_ || *q < '0' || *q > '9') return fail();
    while (q < end_ && *q >= '0' && *q <= '9') ++q;
  }
  len = static_cast<size_t>(q - start);
  p_ = q;
  return true;
}

namespace {
// The number at `start`, `len` bytes, as a double (strtod wants an end).
bool toDouble(const char* start, size_t len, double& out) {
  char buf[64];
  if (len >= sizeof(buf)) return false;
  std::memcpy(buf, start, len);
  buf[len] = '\0';
  char* end = nullptr;
  out = std::strtod(buf, &end);
  return end == buf + len;
}
}  // namespace

bool Reader::readInt(int64_t& out) {
  if (peek() != Type::Number) return false;
  const char* start = nullptr;
  size_t len = 0;
  bool whole = true;
  if (!scanNumber(start, len, whole)) return false;
  // Out of range, or not whole: left unread, for skip().
  auto leave = [&]() {
    p_ = start;
    return false;
  };
  if (!whole) {
    double d = 0;
    if (!toDouble(start, len, d) || std::floor(d) != d || d < -9.2e18 || d > 9.2e18) return leave();
    out = static_cast<int64_t>(d);
    return true;
  }
  const bool negative = *start == '-';
  uint64_t v = 0;
  for (size_t i = negative ? 1 : 0; i < len; ++i) {
    const uint64_t digit = static_cast<uint64_t>(start[i] - '0');
    if (v > (UINT64_MAX - digit) / 10) return leave();
    v = v * 10 + digit;
  }
  if (negative ? v > uint64_t{1} << 63 : v > static_cast<uint64_t>(INT64_MAX)) return leave();
  out = negative ? static_cast<int64_t>(0 - v) : static_cast<int64_t>(v);
  return true;
}

bool Reader::readNumber(double& out) {
  if (peek() != Type::Number) return false;
  const char* start = nullptr;
  size_t len = 0;
  bool whole = true;
  if (!scanNumber(start, len, whole)) return false;
  if (toDouble(start, len, out)) return true;
  p_ = start;  // too long to read: left, for skip()
  return false;
}

bool Reader::readBool(bool& out) {
  if (peek() != Type::Bool) return false;
  const size_t left = static_cast<size_t>(end_ - p_);
  if (left >= 4 && std::memcmp(p_, "true", 4) == 0) {
    p_ += 4;
    out = true;
    return true;
  }
  if (left >= 5 && std::memcmp(p_, "false", 5) == 0) {
    p_ += 5;
    out = false;
    return true;
  }
  return fail();
}

bool Reader::readNull() {
  if (peek() != Type::Null) return false;
  if (end_ - p_ >= 4 && std::memcmp(p_, "null", 4) == 0) {
    p_ += 4;
    return true;
  }
  return fail();
}

bool Reader::skip() {
  switch (peek()) {
    case Type::String:
      return decode(dropAll, nullptr);
    case Type::Number: {
      const char* start = nullptr;
      size_t len = 0;
      bool whole = true;
      return scanNumber(start, len, whole);
    }
    case Type::Bool: {
      bool b;
      return readBool(b);
    }
    case Type::Null:
      return readNull();
    case Type::Object:
    case Type::Array:
      break;
    case Type::End:
    case Type::Bad:
      return fail();
  }
  // A container: walked to its matching close, strings passed over whole
  // so their brackets do not count. Kinds of bracket must match, nothing
  // deeper than kMaxDepth past the reader's own.
  uint64_t kinds = 0;  // bit d: an object at depth d of this walk
  int depth = 0;
  for (;;) {
    space();
    if (p_ >= end_) return fail();
    const char c = *p_;
    if (c == '"') {
      if (!decode(dropAll, nullptr)) return false;
      continue;
    }
    if (c == '{' || c == '[') {
      if (depth >= kMaxDepth) return fail();
      const uint64_t bit = uint64_t{1} << depth;
      kinds = c == '{' ? (kinds | bit) : (kinds & ~bit);
      ++depth;
      ++p_;
      continue;
    }
    if (c == '}' || c == ']') {
      if (depth == 0) return fail();
      --depth;
      if (((kinds >> depth) & 1) != (c == '}' ? 1u : 0u)) return fail();
      ++p_;
      if (depth == 0) return true;
      continue;
    }
    ++p_;  // ',', ':', and the letters and digits of scalars
  }
}

}  // namespace json
