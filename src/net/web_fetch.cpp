#include "web_fetch.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "../book/inflate.h"
#include "../book/zip.h"
#include "../store/memory.h"

namespace net {

namespace {

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool sameText(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return true;
}

bool startsWithText(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && sameText(s.substr(0, prefix.size()), prefix);
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// The directory part of a target's path ("/a/b?q" is "/a/"), for a relative
// Location.
std::string directoryOf(const std::string& target) {
  const std::string path = target.substr(0, target.find('?'));
  const size_t slash = path.rfind('/');
  return slash == std::string::npos ? std::string("/") : path.substr(0, slash + 1);
}

// "." and ".." segments of an absolute path resolved, the query kept.
std::string removeDots(const std::string& target) {
  const size_t q = target.find('?');
  const std::string path = target.substr(0, q);
  const std::string query = q == std::string::npos ? std::string() : target.substr(q);
  std::vector<std::string> kept;
  bool trailing = false;  // the path ends in a folder: "/", "/." or "/.."
  size_t at = 1;
  while (at <= path.size()) {
    size_t e = path.find('/', at);
    if (e == std::string::npos) e = path.size();
    const std::string seg = path.substr(at, e - at);
    const bool last = e == path.size();
    if (seg == "..") {
      if (!kept.empty()) kept.pop_back();
      trailing = last;
    } else if (seg == ".") {
      trailing = last;
    } else if (seg.empty() && last) {
      trailing = true;
    } else {
      kept.push_back(seg);
      trailing = false;
    }
    at = e + 1;
  }
  std::string out;
  for (const std::string& k : kept) out += "/" + k;
  if (out.empty() || trailing) out += "/";
  return out + query;
}

uint32_t elapsed(uint32_t from, uint32_t to) { return to - from; }

void logLine(const WebFetchOptions& o, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void logLine(const WebFetchOptions& o, const char* fmt, ...) {
  if (!o.log) return;
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  o.log(buf);
}

// A read buffer of its own, in bulk memory: off the worker's stack.
class ReadBuffer {
 public:
  static constexpr size_t kBytes = 4096;
  ReadBuffer() : p_(static_cast<uint8_t*>(store::bulkAlloc(kBytes))) {}
  ~ReadBuffer() { store::bulkFree(p_); }
  ReadBuffer(const ReadBuffer&) = delete;
  ReadBuffer& operator=(const ReadBuffer&) = delete;
  uint8_t* get() { return p_; }

 private:
  uint8_t* p_;
};

}  // namespace

std::string Url::authority() const {
  const bool defaultPort = (tls && port == 443) || (!tls && port == 80);
  return defaultPort ? host : host + ":" + std::to_string(port);
}

std::string Url::text() const { return std::string(tls ? "https://" : "http://") + authority() + target; }

bool parseUrl(std::string_view text, Url& out) {
  if (text.size() > kWebMaxUrlBytes) return false;
  for (char c : text)
    if (static_cast<unsigned char>(c) <= ' ' || c == 0x7F) return false;
  Url u;
  if (startsWithText(text, "https://")) {
    u.tls = true;
    u.port = 443;
    text.remove_prefix(8);
  } else if (startsWithText(text, "http://")) {
    u.tls = false;
    u.port = 80;
    text.remove_prefix(7);
  } else {
    return false;
  }
  const size_t hash = text.find('#');
  if (hash != std::string_view::npos) text = text.substr(0, hash);
  const size_t end = text.find_first_of("/?");
  std::string_view authority = text.substr(0, end);
  std::string_view rest = end == std::string_view::npos ? std::string_view() : text.substr(end);
  if (authority.find('@') != std::string_view::npos || authority.find('[') != std::string_view::npos) return false;
  const size_t colon = authority.find(':');
  std::string_view host = authority.substr(0, colon);
  if (colon != std::string_view::npos) {
    const std::string_view port = authority.substr(colon + 1);
    if (port.empty() || port.size() > 5) return false;
    uint32_t p = 0;
    for (char c : port) {
      if (c < '0' || c > '9') return false;
      p = p * 10 + static_cast<uint32_t>(c - '0');
    }
    if (p == 0 || p > 65535) return false;
    u.port = static_cast<uint16_t>(p);
  }
  if (host.empty() || host.size() > 253) return false;
  for (char c : host) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
    if (!ok) return false;
  }
  u.host.clear();
  for (char c : host) u.host.push_back(lower(c));
  if (rest.empty()) {
    u.target = "/";
  } else if (rest[0] == '?') {
    u.target = "/" + std::string(rest);
  } else {
    u.target = removeDots(std::string(rest));
  }
  out = std::move(u);
  return true;
}

bool resolveUrl(const Url& base, std::string_view location, Url& out) {
  location = trim(location);
  if (location.empty()) return false;
  if (startsWithText(location, "https://") || startsWithText(location, "http://")) return parseUrl(location, out);
  if (location.size() >= 2 && location[0] == '/' && location[1] == '/')
    return parseUrl(std::string(base.tls ? "https:" : "http:") + std::string(location), out);
  // Anything else with a scheme ("ftp:", "mailto:") is not followed.
  const size_t colon = location.find(':');
  const size_t slashOrQuery = location.find_first_of("/?#");
  if (colon != std::string_view::npos && (slashOrQuery == std::string_view::npos || colon < slashOrQuery)) return false;
  std::string target;
  if (location[0] == '/') {
    target = std::string(location);
  } else if (location[0] == '?') {
    target = base.target.substr(0, base.target.find('?')) + std::string(location);
  } else if (location[0] == '#') {
    target = base.target;
  } else {
    target = directoryOf(base.target) + std::string(location);
  }
  return parseUrl(std::string(base.tls ? "https://" : "http://") + base.authority() + target, out);
}

bool parseResponseHead(std::string_view head, ResponseHead& out) {
  ResponseHead h;
  size_t at = 0;
  bool first = true;
  while (at <= head.size()) {
    size_t e = head.find('\n', at);
    if (e == std::string_view::npos) e = head.size();
    const std::string_view line = trim(head.substr(at, e - at));
    at = e + 1;
    if (first) {
      first = false;
      // "HTTP/1.1 200 OK"
      if (!startsWithText(line, "HTTP/1.") || line.size() < 12 || line[8] != ' ') return false;
      int status = 0;
      for (size_t i = 9; i < 12; ++i) {
        if (line[i] < '0' || line[i] > '9') return false;
        status = status * 10 + (line[i] - '0');
      }
      if (line.size() > 12 && line[12] != ' ') return false;
      h.status = status;
      continue;
    }
    if (line.empty()) continue;
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos || colon == 0) return false;
    const std::string_view name = trim(line.substr(0, colon));
    const std::string_view value = trim(line.substr(colon + 1));
    if (sameText(name, "location")) {
      h.location = std::string(value);
    } else if (sameText(name, "content-type")) {
      h.contentType = std::string(value);
    } else if (sameText(name, "content-encoding")) {
      h.contentEncoding = std::string(value);
    } else if (sameText(name, "transfer-encoding")) {
      h.transferEncoding = std::string(value);
    } else if (sameText(name, "content-length")) {
      if (value.empty() || value.size() > 15) return false;
      uint64_t n = 0;
      for (char c : value) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + static_cast<uint64_t>(c - '0');
      }
      // Two lengths that differ: which to believe is not knowable.
      if (h.hasLength && h.length != n) return false;
      h.hasLength = true;
      h.length = n;
    }
  }
  if (first) return false;
  out = std::move(h);
  return true;
}

WebBody::~WebBody() { clear(); }

void WebBody::clear() {
  store::bulkFree(data_);
  data_ = nullptr;
  size_ = capacity_ = 0;
}

void WebBody::swap(WebBody& other) {
  std::swap(data_, other.data_);
  std::swap(size_, other.size_);
  std::swap(capacity_, other.capacity_);
}

WebBody::Append WebBody::append(const uint8_t* data, size_t len, size_t max) {
  if (len == 0) return Append::Ok;
  if (len > max || size_ > max - len) return Append::TooLarge;
  if (size_ + len > capacity_) {
    size_t cap = capacity_ ? capacity_ : 16 * 1024;
    while (cap < size_ + len) cap *= 2;
    if (cap > max) cap = max;
    uint8_t* p = static_cast<uint8_t*>(store::bulkAlloc(cap));
    if (!p) return Append::NoMemory;
    if (size_) std::memcpy(p, data_, size_);
    store::bulkFree(data_);
    data_ = p;
    capacity_ = cap;
  }
  std::memcpy(data_ + size_, data, len);
  size_ += len;
  return Append::Ok;
}

bool WebBody::resizeExact(size_t len) {
  clear();
  uint8_t* p = static_cast<uint8_t*>(store::bulkAlloc(len ? len : 1));
  if (!p) return false;
  data_ = p;
  size_ = len;
  capacity_ = len ? len : 1;
  return true;
}

const char* gunzip(const uint8_t* in, size_t len, size_t max, WebBody& out) {
  out.clear();
  // The header (10 bytes) and the trailer (8) at least.
  if (len < 18 || in[0] != 0x1F || in[1] != 0x8B || in[2] != 8) return "gzip";
  const uint8_t flags = in[3];
  if (flags & 0xE0) return "gzip";  // reserved bits
  size_t at = 10;
  if (flags & 0x04) {  // FEXTRA
    if (at + 2 > len) return "gzip";
    at += 2 + (in[at] | (in[at + 1] << 8));
  }
  for (uint8_t bit : {uint8_t(0x08), uint8_t(0x10)}) {  // FNAME, FCOMMENT: zero-terminated
    if (!(flags & bit)) continue;
    while (at < len && in[at] != 0) ++at;
    ++at;
  }
  if (flags & 0x02) at += 2;  // FHCRC
  if (at + 8 > len) return "gzip";
  const uint8_t* t = in + len - 8;
  const uint32_t crc = t[0] | (t[1] << 8) | (t[2] << 16) | (static_cast<uint32_t>(t[3]) << 24);
  const uint32_t size = t[4] | (t[5] << 8) | (t[6] << 16) | (static_cast<uint32_t>(t[7]) << 24);
  if (size > max) return "too_large";
  if (!out.resizeExact(size)) return "no_memory";
  size_t produced = 0;
  const book::InflateResult r = book::inflate(in + at, len - 8 - at, out.data(), size, produced);
  if (r == book::InflateResult::NoMemory) {
    out.clear();
    return "no_memory";
  }
  if (r != book::InflateResult::Ok || produced != size || book::crc32(out.data(), size) != crc) {
    out.clear();
    return "gzip";
  }
  return "none";
}

std::string webRequest(const Url& url, bool gzip, std::string_view bearer, const char* accept) {
  std::string r = "GET " + url.target + " HTTP/1.1\r\n";
  r += "Host: " + url.authority() + "\r\n";
  r += std::string("User-Agent: ") + kWebUserAgent + "\r\n";
  r += std::string("Accept: ") +
       (accept ? accept : "text/html,application/xhtml+xml,text/plain;q=0.9,*/*;q=0.5") + "\r\n";
  r += std::string("Accept-Encoding: ") + (gzip ? "gzip" : "identity") + "\r\n";
  if (!bearer.empty()) {
    r += "Authorization: Bearer ";
    r.append(bearer.data(), bearer.size());
    r += "\r\n";
  }
  r += "Connection: close\r\n\r\n";
  return r;
}

bool bearerFits(std::string_view token) {
  if (token.empty() || token.size() > 512) return false;
  for (char c : token)
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F) return false;
  return true;
}

namespace {

// One request and its response: the head, then the body as framed.
struct Hop {
  ResponseHead head;
  const char* reason = "none";
  uint32_t firstByteMs = 0, bodyMs = 0;
  uint64_t wireBytes = 0;
  bool chunked = false;
};

// The request held a token: its bytes overwritten before they are let go.
void wipeRequest(std::string& s) {
  volatile char* p = s.data();
  for (size_t i = 0; i < s.size(); ++i) p[i] = '\0';
  s.clear();
}

Hop runHop(WebConnection& c, WebTransport& t, const Url& url, const WebFetchOptions& o, std::string_view bearer,
           uint32_t deadline, WebBody& raw, uint8_t* buf) {
  Hop h;
  std::string request = webRequest(url, o.gzip, bearer, o.accept);
  const bool wrote = c.write(request.data(), request.size());
  if (!bearer.empty()) wipeRequest(request);
  if (!wrote) {
    h.reason = "send";
    return h;
  }
  const uint32_t sent = t.nowMs();
  auto pastDeadline = [&]() { return static_cast<int32_t>(t.nowMs() - deadline) >= 0; };

  // The head, up to its blank line; what follows it is the body's start.
  std::string head;
  size_t bodyStart = 0;
  bool gotFirst = false;
  for (;;) {
    if (o.stopped && o.stopped()) {
      h.reason = "cancelled";
      return h;
    }
    if (pastDeadline()) {
      h.reason = "timeout";
      return h;
    }
    const int n = c.read(buf, ReadBuffer::kBytes);
    if (n < 0) {
      h.reason = "timeout";
      return h;
    }
    if (n == 0) {
      h.reason = "closed";
      return h;
    }
    if (!gotFirst) {
      gotFirst = true;
      h.firstByteMs = elapsed(sent, t.nowMs());
    }
    h.wireBytes += static_cast<uint64_t>(n);
    const size_t before = head.size();
    head.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
    // Search from a little before the new bytes, as the blank line may span reads.
    const size_t from = before >= 3 ? before - 3 : 0;
    size_t crlf = head.find("\r\n\r\n", from);
    size_t lf = head.find("\n\n", from);
    if (crlf != std::string::npos && (lf == std::string::npos || crlf + 1 < lf)) {
      bodyStart = crlf + 4;
      head.resize(crlf + 4);
    } else if (lf != std::string::npos) {
      bodyStart = lf + 2;
      head.resize(lf + 2);
    }
    if (bodyStart) {
      const size_t extra = before + static_cast<size_t>(n) - bodyStart;
      std::memmove(buf, buf + (static_cast<size_t>(n) - extra), extra);
      bodyStart = extra;  // now: how many body bytes are already in buf
      break;
    }
    if (head.size() > kWebMaxHeadBytes) {
      h.reason = "head";
      return h;
    }
  }
  if (head.size() > kWebMaxHeadBytes || !parseResponseHead(head, h.head)) {
    h.reason = "head";
    return h;
  }
  const int s = h.head.status;
  // A redirect's body, and any 1xx, 204 or 304's, is not read.
  if (s == 301 || s == 302 || s == 303 || s == 307 || s == 308 || s < 200 || s == 204 || s == 304) return h;
  if (s < 200 || s > 299) return h;

  // The body, as framed.
  const uint32_t headIn = t.nowMs();
  h.chunked = !h.head.transferEncoding.empty();
  if (h.chunked && !sameText(trim(h.head.transferEncoding), "chunked")) {
    h.reason = "encoding";  // gzip as a transfer coding, or another: never asked for
    return h;
  }
  const bool sized = !h.chunked && h.head.hasLength;
  if (sized && h.head.length > o.maxBytes) {
    h.reason = "too_large";
    return h;
  }
  ChunkedDecoder chunks;
  bool tooLarge = false, noMemory = false;
  auto keep = [&](const uint8_t* p, size_t n) {
    const WebBody::Append a = raw.append(p, n, o.maxBytes);
    tooLarge = a == WebBody::Append::TooLarge;
    noMemory = a == WebBody::Append::NoMemory;
    return a == WebBody::Append::Ok;
  };
  size_t have = bodyStart;  // bytes in buf to take
  for (;;) {
    if (have > 0) {
      if (h.chunked) {
        size_t used = 0;
        const ChunkedDecoder::Result r = chunks.feed(buf, have, used, keep);
        if (r == ChunkedDecoder::Result::Bad) {
          h.reason = tooLarge ? "too_large" : noMemory ? "no_memory" : "chunked";
          return h;
        }
        if (r == ChunkedDecoder::Result::Done) break;
      } else {
        size_t take = have;
        if (sized && raw.size() + take > h.head.length) take = static_cast<size_t>(h.head.length - raw.size());
        if (!keep(buf, take)) {
          h.reason = tooLarge ? "too_large" : "no_memory";
          return h;
        }
      }
    }
    if (sized && raw.size() >= h.head.length) break;
    if (o.stopped && o.stopped()) {
      h.reason = "cancelled";
      return h;
    }
    if (pastDeadline()) {
      h.reason = "timeout";
      return h;
    }
    const int n = c.read(buf, ReadBuffer::kBytes);
    if (n < 0) {
      h.reason = "timeout";
      return h;
    }
    if (n == 0) {
      // The server's close ends a body that has no other framing.
      if (!sized && !h.chunked) break;
      h.reason = "closed";
      return h;
    }
    h.wireBytes += static_cast<uint64_t>(n);
    have = static_cast<size_t>(n);
  }
  h.bodyMs = elapsed(headIn, t.nowMs());
  return h;
}

}  // namespace

WebFetchReport webFetch(WebTransport& t, std::string_view urlText, const WebFetchOptions& o, WebBody& body) {
  WebFetchReport r;
  body.clear();
  const uint32_t start = t.nowMs();
  const uint32_t deadline = start + kWebTotalTimeoutMs;
  Url url;
  if (!parseUrl(urlText, url)) {
    r.reason = "url";
    return r;
  }
  // The token goes over TLS only, to the host asked for only.
  const bool authorized = !o.bearer.empty();
  if (authorized && (!url.tls || !bearerFits(o.bearer))) {
    r.reason = "auth";
    return r;
  }
  const Url origin = url;
  bool sendAuth = authorized;
  ReadBuffer buffer;
  if (!buffer.get()) {
    r.reason = "no_memory";
    return r;
  }
  WebBody raw;
  for (int hop = 0;; ++hop) {
    // Dropped for good once a hop leaves the origin or TLS.
    if (sendAuth && (!url.tls || url.host != origin.host || url.port != origin.port)) {
      sendAuth = false;
      r.authDropped = true;
    }
    // " auth=sent|dropped" on an authorized fetch's hop lines; nothing else.
    const char* authNote = !authorized ? "" : sendAuth ? " auth=sent" : " auth=dropped";
    r.finalUrl = url.text();
    if (o.stopped && o.stopped()) {
      r.reason = "cancelled";
      break;
    }
    WebOpen open;
    std::unique_ptr<WebConnection> c = t.open(url, o.clockSeconds, open);
    r.dnsMs += open.dnsMs;
    r.tcpMs += open.tcpMs;
    r.tlsMs += open.tlsMs;
    r.tlsError = open.tlsError;
    r.tlsFlags = open.tlsFlags;
    if (!c) {
      r.reason = open.reason;
      logLine(o,
              "ui: web hop n=%d host=%s tls=%d status=0 reason=%s dns_ms=%lu tcp_ms=%lu tls_ms=%lu tls_error=%d "
              "tls_flags=%lx%s",
              hop, url.authority().c_str(), url.tls ? 1 : 0, open.reason, static_cast<unsigned long>(open.dnsMs),
              static_cast<unsigned long>(open.tcpMs), static_cast<unsigned long>(open.tlsMs), open.tlsError,
              static_cast<unsigned long>(open.tlsFlags), authNote);
      break;
    }
    if (o.heap) o.heap("web_connected");
    raw.clear();
    if (sendAuth) ++r.authHops;
    const Hop h = runHop(*c, t, url, o, sendAuth ? o.bearer : std::string_view(), deadline, raw, buffer.get());
    c.reset();
    r.wireBytes += h.wireBytes;
    r.status = h.head.status;
    r.firstByteMs = h.firstByteMs;
    r.bodyMs = h.bodyMs;
    r.chunked = h.chunked;
    r.contentType = h.head.contentType;
    logLine(o,
            "ui: web hop n=%d host=%s tls=%d status=%d reason=%s dns_ms=%lu tcp_ms=%lu tls_ms=%lu first_byte_ms=%lu "
            "body_ms=%lu wire_bytes=%llu%s",
            hop, url.authority().c_str(), url.tls ? 1 : 0, h.head.status, h.reason,
            static_cast<unsigned long>(open.dnsMs), static_cast<unsigned long>(open.tcpMs),
            static_cast<unsigned long>(open.tlsMs), static_cast<unsigned long>(h.firstByteMs),
            static_cast<unsigned long>(h.bodyMs), static_cast<unsigned long long>(h.wireBytes), authNote);
    if (std::strcmp(h.reason, "none") != 0) {
      r.reason = h.reason;
      break;
    }
    const int s = h.head.status;
    if (s == 301 || s == 302 || s == 303 || s == 307 || s == 308) {
      Url next;
      if (!resolveUrl(url, h.head.location, next)) {
        r.reason = "location";
        break;
      }
      if (r.redirects >= o.maxRedirects) {
        r.reason = "redirects";
        break;
      }
      ++r.redirects;
      url = std::move(next);
      continue;
    }
    if (s < 200 || s > 299) {
      r.reason = "status";
      break;
    }
    if (o.heap) o.heap("web_body");
    r.sentBytes = raw.size();
    const std::string_view enc = trim(h.head.contentEncoding);
    if (enc.empty() || sameText(enc, "identity")) {
      body.swap(raw);
    } else if (sameText(enc, "gzip") || sameText(enc, "x-gzip")) {
      r.encoding = "gzip";
      const uint32_t t0 = t.nowMs();
      const char* why = gunzip(raw.data(), raw.size(), o.maxBytes, body);
      r.inflateMs = elapsed(t0, t.nowMs());
      raw.clear();
      if (std::strcmp(why, "none") != 0) {
        r.reason = why;
        break;
      }
    } else {
      r.reason = "encoding";
      break;
    }
    r.ok = true;
    break;
  }
  if (!r.ok) body.clear();
  r.totalMs = elapsed(start, t.nowMs());
  return r;
}

std::string webFileName(std::string_view url, std::string_view contentType) {
  std::string_view rest = url;
  if (startsWithText(rest, "https://")) {
    rest.remove_prefix(8);
  } else if (startsWithText(rest, "http://")) {
    rest.remove_prefix(7);
  }
  const size_t hash = rest.find('#');
  if (hash != std::string_view::npos) rest = rest.substr(0, hash);
  std::string stem;
  for (char c : rest) {
    const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.';
    if (keep) {
      stem.push_back(lower(c));
    } else if (!stem.empty() && stem.back() != '-') {
      stem.push_back('-');
    }
  }
  while (!stem.empty() && (stem.back() == '-' || stem.back() == '.')) stem.pop_back();
  if (stem.empty()) stem = "page";
  if (stem.size() > kWebFileStemMax) {
    // FNV-1a of the whole URL: two long URLs that share a start stay apart.
    uint32_t h = 2166136261u;
    for (char c : url) {
      h ^= static_cast<uint8_t>(c);
      h *= 16777619u;
    }
    char tail[10];
    std::snprintf(tail, sizeof(tail), "-%08lx", static_cast<unsigned long>(h));
    stem.resize(kWebFileStemMax - 9);
    stem += tail;
  }
  const std::string type(trim(contentType.substr(0, contentType.find(';'))));
  const char* ext = ".bin";
  if (sameText(type, "text/html") || sameText(type, "application/xhtml+xml")) {
    ext = ".html";
  } else if (startsWithText(type, "text/")) {
    ext = ".txt";
  }
  return stem + ext;
}

}  // namespace net
