// Host tests for the web fetch (src/net/web_fetch.h, web_service.h) and the
// root bundle (src/net/root_bundle.h): URLs and Location headers, response
// heads, chunked transfer and gzip, every way a fetch fails, the bytes read
// a byte at a time as well as in large pieces, and the service's radio and
// card: joined only when the radio is off, off again after, the password
// and the URL's path never in the log.
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/net/root_bundle.h"
#include "../../src/net/web_service.h"
#include "web_pages.h"

using namespace net;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

bool same(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

std::string article() { return std::string(web_pages::kArticle, web_pages::kArticleBytes); }
std::string articleGzip() {
  return std::string(reinterpret_cast<const char*>(web_pages::kArticleGzip), web_pages::kArticleGzipBytes);
}

// --- A transport of scripted responses ---

struct Site {
  std::string response;  // the bytes sent back, whole
  const char* openFails = nullptr;  // "dns", "connect", "tls"
  bool silent = false;  // connects, then every read times out
  bool closesEarly = false;  // sends half, then closes
};

class FakeConnection : public WebConnection {
 public:
  FakeConnection(const Site& s, size_t piece, uint32_t& clock, std::vector<std::string>& requests)
      : site_(s), piece_(piece), clock_(clock), requests_(requests) {}
  bool write(const char* data, size_t len) override {
    request_.append(data, len);
    if (request_.find("\r\n\r\n") != std::string::npos) requests_.push_back(request_);
    return true;
  }
  int read(uint8_t* out, size_t max) override {
    clock_ += 2;
    if (site_.silent) {
      clock_ += kWebReadTimeoutMs;
      return -1;
    }
    const size_t end = site_.closesEarly ? site_.response.size() / 2 : site_.response.size();
    if (sent_ >= end) return 0;
    size_t n = std::min(std::min(max, piece_), end - sent_);
    std::memcpy(out, site_.response.data() + sent_, n);
    sent_ += n;
    return static_cast<int>(n);
  }

 private:
  const Site& site_;
  size_t piece_;
  uint32_t& clock_;
  std::vector<std::string>& requests_;
  std::string request_;
  size_t sent_ = 0;
};

class FakeTransport : public WebTransport {
 public:
  std::map<std::string, Site> sites;  // by URL text
  size_t piece = 4096;                // bytes a read returns at most
  uint32_t clock = 1000;
  std::vector<std::string> requests;
  int opens = 0;

  std::unique_ptr<WebConnection> open(const Url& url, WebOpen& r) override {
    ++opens;
    r.dnsMs = 5;
    r.tcpMs = 7;
    r.tlsMs = url.tls ? 300 : 0;
    clock += 312;
    const auto it = sites.find(url.text());
    if (it == sites.end()) {
      r.reason = "dns";
      return nullptr;
    }
    if (it->second.openFails) {
      r.reason = it->second.openFails;
      if (same(r.reason, "tls")) {
        r.tlsError = -0x2700;
        r.tlsFlags = 0x04;  // a name that does not match
      }
      return nullptr;
    }
    return std::make_unique<FakeConnection>(it->second, piece, clock, requests);
  }
  uint32_t nowMs() override { return clock; }
};

std::string ok(const std::string& headers, const std::string& body) {
  return "HTTP/1.1 200 OK\r\n" + headers + "\r\n" + body;
}

std::vector<std::string> lines;
void collect(const char* l) { lines.push_back(l); }
bool logged(const char* needle) {
  for (const std::string& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

std::string bodyText(const WebBody& b) { return std::string(reinterpret_cast<const char*>(b.data()), b.size()); }

// --- URLs ---

void test_urls() {
  Url u;
  CHECK(parseUrl("https://News.Example.TEST/a/b?x=1#frag", u));
  CHECK(u.tls && u.host == "news.example.test" && u.port == 443 && u.target == "/a/b?x=1");
  CHECK(u.text() == "https://news.example.test/a/b?x=1");
  CHECK(parseUrl("http://pages.example.test:8080", u));
  CHECK(!u.tls && u.port == 8080 && u.target == "/" && u.authority() == "pages.example.test:8080");
  CHECK(parseUrl("https://pages.example.test?q=2", u) && u.target == "/?q=2");
  CHECK(parseUrl("https://pages.example.test/a/./b/../c/", u) && u.target == "/a/c/");
  CHECK(parseUrl("https://pages.example.test/a/..", u) && u.target == "/");
  CHECK(!parseUrl("ftp://pages.example.test/", u));
  CHECK(!parseUrl("pages.example.test/", u));
  CHECK(!parseUrl("https://user:secret@pages.example.test/", u));
  CHECK(!parseUrl("https://[::1]/", u));
  CHECK(!parseUrl("https://pages.example.test/a b", u));
  CHECK(!parseUrl("https:///path", u));
  CHECK(!parseUrl("https://pages.example.test:0/", u));
  CHECK(!parseUrl("https://pages.example.test:70000/", u));
  CHECK(!parseUrl("https://pages.example.test/" + std::string(600, 'a'), u));

  Url base;
  parseUrl("https://pages.example.test/news/today/item?id=4", base);
  Url r;
  CHECK(resolveUrl(base, "https://other.example.test/x", r) && r.text() == "https://other.example.test/x");
  CHECK(resolveUrl(base, "//cdn.example.test/y", r) && r.text() == "https://cdn.example.test/y");
  CHECK(resolveUrl(base, "/top", r) && r.text() == "https://pages.example.test/top");
  CHECK(resolveUrl(base, "next?id=5", r) && r.text() == "https://pages.example.test/news/today/next?id=5");
  CHECK(resolveUrl(base, "../yesterday/", r) && r.text() == "https://pages.example.test/news/yesterday/");
  CHECK(resolveUrl(base, "?id=6", r) && r.text() == "https://pages.example.test/news/today/item?id=6");
  CHECK(resolveUrl(base, "  /padded  ", r) && r.text() == "https://pages.example.test/padded");
  CHECK(!resolveUrl(base, "mailto:someone@example.test", r));
  CHECK(!resolveUrl(base, "", r));
}

// --- Heads ---

void test_heads() {
  ResponseHead h;
  CHECK(parseResponseHead("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\ncontent-length:  42 \r\n", h));
  CHECK(h.status == 200 && h.contentType == "text/html" && h.hasLength && h.length == 42);
  CHECK(parseResponseHead("HTTP/1.0 301\nLocation: /x\n", h) && h.status == 301 && h.location == "/x");
  CHECK(parseResponseHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Encoding: gzip\r\n", h));
  CHECK(h.transferEncoding == "chunked" && h.contentEncoding == "gzip" && !h.hasLength);
  CHECK(!parseResponseHead("ICY 200 OK\r\n", h));
  CHECK(!parseResponseHead("HTTP/1.1 2x0 OK\r\n", h));
  CHECK(!parseResponseHead("HTTP/1.1 200 OK\r\nno colon here\r\n", h));
  CHECK(!parseResponseHead("HTTP/1.1 200 OK\r\nContent-Length: 4\r\nContent-Length: 5\r\n", h));
  CHECK(!parseResponseHead("HTTP/1.1 200 OK\r\nContent-Length: -1\r\n", h));
}

// --- Chunked ---

std::string decodeChunked(const std::string& in, size_t piece, ChunkedDecoder::Result& last, size_t& tail) {
  ChunkedDecoder d;
  std::string out;
  last = ChunkedDecoder::Result::More;
  tail = 0;
  for (size_t at = 0; at < in.size() && last == ChunkedDecoder::Result::More;) {
    const size_t n = std::min(piece, in.size() - at);
    size_t used = 0;
    last = d.feed(reinterpret_cast<const uint8_t*>(in.data()) + at, n, used, [&](const uint8_t* p, size_t k) {
      out.append(reinterpret_cast<const char*>(p), k);
      return true;
    });
    if (last == ChunkedDecoder::Result::Done) tail = in.size() - at - used;
    at += n;
  }
  return out;
}

void test_chunked() {
  const std::string in = "5\r\nhello\r\n7;name=v\r\n, world\r\n0\r\nX-Trailer: 1\r\n\r\nleftover";
  for (size_t piece : {size_t(1), size_t(2), size_t(3), size_t(7), size_t(1000)}) {
    ChunkedDecoder::Result r;
    size_t tail = 0;
    CHECK(decodeChunked(in, piece, r, tail) == "hello, world");
    CHECK(r == ChunkedDecoder::Result::Done);
    CHECK(tail == std::strlen("leftover"));
  }
  ChunkedDecoder::Result r;
  size_t tail = 0;
  decodeChunked("A\r\n0123456789\r\n0\r\n\r\n", 1, r, tail);
  CHECK(r == ChunkedDecoder::Result::Done);
  decodeChunked("5\nhello\n0\n\n", 1, r, tail);  // bare line ends
  CHECK(r == ChunkedDecoder::Result::Done);
  decodeChunked("zz\r\n", 1, r, tail);
  CHECK(r == ChunkedDecoder::Result::Bad);
  decodeChunked("\r\n", 1, r, tail);  // no digits
  CHECK(r == ChunkedDecoder::Result::Bad);
  decodeChunked("3\r\nabcX\r\n", 1, r, tail);  // data not followed by its line end
  CHECK(r == ChunkedDecoder::Result::Bad);
  decodeChunked("1000000000000000\r\n", 1, r, tail);  // 16 digits
  CHECK(r == ChunkedDecoder::Result::Bad);
  decodeChunked("5\r\nhel", 1, r, tail);
  CHECK(r == ChunkedDecoder::Result::More);
}

// --- gzip ---

void test_gzip() {
  const std::string g = articleGzip();
  WebBody out;
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(g.data()), g.size(), kWebMaxBodyBytes, out), "none"));
  CHECK(bodyText(out) == article());
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(g.data()), g.size(), 100, out), "too_large"));
  CHECK(out.size() == 0);
  std::string bad = g;
  bad[bad.size() - 6] ^= 1;  // the CRC
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), kWebMaxBodyBytes, out), "gzip"));
  CHECK(out.size() == 0);
  bad = g;
  bad[0] = 0;
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), kWebMaxBodyBytes, out), "gzip"));
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(g.data()), 12, kWebMaxBodyBytes, out), "gzip"));
  // A name in the header (FNAME), as gzip(1) writes one.
  std::string named = g.substr(0, 10) + "page.html" + std::string(1, '\0') + g.substr(10);
  named[3] = static_cast<char>(named[3] | 0x08);
  CHECK(same(gunzip(reinterpret_cast<const uint8_t*>(named.data()), named.size(), kWebMaxBodyBytes, out), "none"));
  CHECK(bodyText(out) == article());
}

// --- Fetches ---

const std::string kArticleUrl = "https://pages.example.test/article";

void test_fetch_identity_and_gzip() {
  for (size_t piece : {size_t(1), size_t(13), size_t(4096)}) {
    FakeTransport t;
    t.piece = piece;
    t.sites[kArticleUrl].response =
        ok("Content-Type: text/html; charset=utf-8\r\nContent-Length: " + std::to_string(article().size()) + "\r\n",
           article());
    WebBody body;
    WebFetchOptions o;
    o.gzip = false;
    const WebFetchReport r = webFetch(t, kArticleUrl, o, body);
    CHECK(r.ok && same(r.reason, "none") && r.status == 200);
    CHECK(bodyText(body) == article());
    CHECK(same(r.encoding, "identity") && !r.chunked && r.redirects == 0);
    CHECK(r.contentType == "text/html; charset=utf-8");
    CHECK(r.wireBytes == t.sites[kArticleUrl].response.size());
    CHECK(r.sentBytes == article().size());
    CHECK(r.tlsMs == 300 && r.dnsMs == 5 && r.tcpMs == 7);
    CHECK(t.requests.size() == 1);
    CHECK(t.requests[0].find("GET /article HTTP/1.1\r\n") == 0);
    CHECK(t.requests[0].find("Host: pages.example.test\r\n") != std::string::npos);
    CHECK(t.requests[0].find("Accept-Encoding: identity\r\n") != std::string::npos);
    CHECK(t.requests[0].find(std::string("User-Agent: ") + kWebUserAgent) != std::string::npos);
    CHECK(t.requests[0].find("Connection: close\r\n") != std::string::npos);
  }
  for (size_t piece : {size_t(1), size_t(4096)}) {
    FakeTransport t;
    t.piece = piece;
    const std::string g = articleGzip();
    t.sites[kArticleUrl].response =
        ok("Content-Type: text/html\r\nContent-Encoding: gzip\r\nContent-Length: " + std::to_string(g.size()) + "\r\n",
           g);
    WebBody body;
    const WebFetchReport r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
    CHECK(r.ok && same(r.encoding, "gzip"));
    CHECK(bodyText(body) == article());
    CHECK(r.sentBytes == g.size());
    CHECK(t.requests[0].find("Accept-Encoding: gzip\r\n") != std::string::npos);
  }
}

void test_fetch_chunked_and_close() {
  FakeTransport t;
  t.piece = 5;
  t.sites[kArticleUrl].response = ok("Transfer-Encoding: chunked\r\n", "4\r\nwind\r\n6\r\n, sea.\r\n0\r\n\r\n");
  WebBody body;
  WebFetchReport r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(r.ok && r.chunked && bodyText(body) == "wind, sea.");

  // Neither a length nor chunks: the body runs to the server's close.
  t.sites[kArticleUrl].response = "HTTP/1.0 200 OK\nContent-Type: text/plain\n\nsky, empty";
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(r.ok && bodyText(body) == "sky, empty");

  // A length the server does not send in full.
  t.sites[kArticleUrl].response = ok("Content-Length: 100\r\n", std::string(100, 'a'));
  t.sites[kArticleUrl].closesEarly = true;
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "closed") && body.size() == 0);
  t.sites[kArticleUrl].closesEarly = false;

  // Bytes past the length are not the body's.
  t.sites[kArticleUrl].response = ok("Content-Length: 4\r\n", "windEXTRA");
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(r.ok && bodyText(body) == "wind");

  t.sites[kArticleUrl].response = ok("Transfer-Encoding: chunked\r\n", "4\r\nwindX0\r\n\r\n");
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "chunked"));

  t.sites[kArticleUrl].response = ok("Transfer-Encoding: gzip, chunked\r\n", "");
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "encoding"));

  t.sites[kArticleUrl].response = ok("Content-Length: 0\r\n", "");
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(r.ok && body.size() == 0);
}

void test_fetch_redirects() {
  FakeTransport t;
  t.sites["http://pages.example.test/old"].response =
      "HTTP/1.1 301 Moved Permanently\r\nLocation: https://pages.example.test/article\r\nContent-Length: 5\r\n\r\nmoved";
  t.sites["https://pages.example.test/moved"].response = "HTTP/1.1 302 Found\r\nLocation: /old\r\n\r\n";
  t.sites["https://pages.example.test/old"].response = "HTTP/1.1 303 See Other\r\nLocation: article\r\n\r\n";
  t.sites[kArticleUrl].response = ok("Content-Length: 4\r\n", "wind");
  WebBody body;
  WebFetchReport r = webFetch(t, "http://pages.example.test/old", WebFetchOptions{}, body);
  CHECK(r.ok && r.redirects == 1 && r.finalUrl == kArticleUrl && bodyText(body) == "wind");
  r = webFetch(t, "https://pages.example.test/moved", WebFetchOptions{}, body);
  CHECK(r.ok && r.redirects == 2 && r.finalUrl == kArticleUrl);
  CHECK(r.tlsMs == 900);  // three https connections

  t.sites["https://pages.example.test/loop"].response = "HTTP/1.1 302 Found\r\nLocation: /loop\r\n\r\n";
  t.opens = 0;
  r = webFetch(t, "https://pages.example.test/loop", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "redirects") && r.redirects == kWebMaxRedirects);
  CHECK(t.opens == kWebMaxRedirects + 1);

  t.sites["https://pages.example.test/nowhere"].response = "HTTP/1.1 302 Found\r\n\r\n";
  r = webFetch(t, "https://pages.example.test/nowhere", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "location"));
}

void test_fetch_failures() {
  FakeTransport t;
  WebBody body;
  WebFetchReport r = webFetch(t, "not a url", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "url") && t.opens == 0);

  r = webFetch(t, "https://nowhere.example.test/", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "dns"));

  t.sites["https://bad.example.test/"].openFails = "tls";
  r = webFetch(t, "https://bad.example.test/", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "tls") && r.tlsError == -0x2700);

  t.sites["https://slow.example.test/"].silent = true;
  r = webFetch(t, "https://slow.example.test/", WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "timeout"));

  t.sites[kArticleUrl].response = "HTTP/1.1 404 Not Found\r\nContent-Length: 3\r\n\r\nno.";
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "status") && r.status == 404 && body.size() == 0);

  t.sites[kArticleUrl].response = "garbage\r\n\r\n";
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "head"));

  t.sites[kArticleUrl].response = "HTTP/1.1 200 OK\r\nX-Long: " + std::string(kWebMaxHeadBytes, 'a') + "\r\n\r\n";
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "head"));

  t.sites[kArticleUrl].response = "HTTP/1.1 200 OK\r\nContent-Le";
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "closed"));

  WebFetchOptions small;
  small.maxBytes = 10;
  t.sites[kArticleUrl].response = ok("Content-Length: 11\r\n", "01234567890");
  r = webFetch(t, kArticleUrl, small, body);
  CHECK(!r.ok && same(r.reason, "too_large"));
  t.sites[kArticleUrl].response = ok("Transfer-Encoding: chunked\r\n", "6\r\n012345\r\n6\r\n678901\r\n0\r\n\r\n");
  r = webFetch(t, kArticleUrl, small, body);
  CHECK(!r.ok && same(r.reason, "too_large"));
  t.sites[kArticleUrl].response = ok("", "01234567890");  // to the close
  r = webFetch(t, kArticleUrl, small, body);
  CHECK(!r.ok && same(r.reason, "too_large"));

  t.sites[kArticleUrl].response = ok("Content-Encoding: br\r\nContent-Length: 2\r\n", "xx");
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "encoding"));

  t.sites[kArticleUrl].response = ok("Content-Encoding: gzip\r\nContent-Length: 20\r\n", std::string(20, 'z'));
  r = webFetch(t, kArticleUrl, WebFetchOptions{}, body);
  CHECK(!r.ok && same(r.reason, "gzip") && body.size() == 0);
}

void test_hop_lines() {
  lines.clear();
  FakeTransport t;
  t.sites["https://pages.example.test/a?token=SECRET123"].response =
      "HTTP/1.1 302 Found\r\nLocation: https://pages.example.test/article\r\n\r\n";
  t.sites[kArticleUrl].response = ok("Content-Length: 4\r\n", "wind");
  WebFetchOptions o;
  o.log = collect;
  WebBody body;
  const WebFetchReport r = webFetch(t, "https://pages.example.test/a?token=SECRET123", o, body);
  CHECK(r.ok);
  CHECK(lines.size() == 2);
  CHECK(logged("ui: web hop n=0 host=pages.example.test tls=1 status=302 reason=none"));
  CHECK(logged("ui: web hop n=1 host=pages.example.test tls=1 status=200 reason=none"));
  CHECK(!logged("SECRET123") && !logged("/article"));
}

void test_file_names() {
  CHECK(webFileName("https://news.example.test/item?id=42", "text/html; charset=utf-8") ==
        "news.example.test-item-id-42.html");
  CHECK(webFileName("http://Pages.Example.test/", "text/html") == "pages.example.test.html");
  CHECK(webFileName("https://pages.example.test/notes.txt", "text/plain") == "pages.example.test-notes.txt.txt");
  CHECK(webFileName("https://pages.example.test/data", "application/json") == "pages.example.test-data.bin");
  CHECK(webFileName("https://pages.example.test/a#part", "text/html") == "pages.example.test-a.html");
  const std::string longA = "https://pages.example.test/" + std::string(200, 'a') + "?x=1";
  const std::string longB = "https://pages.example.test/" + std::string(200, 'a') + "?x=2";
  const std::string a = webFileName(longA, "text/html"), b = webFileName(longB, "text/html");
  CHECK(a.size() == kWebFileStemMax + 5 && b.size() == kWebFileStemMax + 5);
  CHECK(a != b);
  CHECK(a == webFileName(longA, "text/html"));
}

void test_root_bundle() {
  int certs = 0;
  CHECK(rootBundleValid(kRootBundle, kRootBundleBytes, certs));
  CHECK(certs == kRootBundleCerts && certs > 100 && certs <= 200);
  std::vector<uint8_t> copy(kRootBundle, kRootBundle + kRootBundleBytes);
  copy[4] ^= 1;  // the second offset
  CHECK(!rootBundleValid(copy.data(), copy.size(), certs));
  CHECK(!rootBundleValid(kRootBundle, kRootBundleBytes - 1, certs));
  CHECK(!rootBundleValid(kRootBundle, 4, certs));
}

// --- The service ---

Credentials creds{"Placeholder Net", "secret"};
bool radioOn = false;
bool joinWorks = true;
int joins = 0, offs = 0;
JoinReport fakeJoin(const Credentials& c) {
  ++joins;
  JoinReport r;
  r.ok = joinWorks && c.password == "secret";
  r.reason = r.ok ? "none" : "refused";
  radioOn = r.ok;
  return r;
}
void fakeOff() {
  ++offs;
  radioOn = false;
}
bool fakeIsOn() { return radioOn; }
Credentials fakeCredentials() { return creds; }
std::map<std::string, std::string> saved;
const char* saveResult = "none";
const char* fakeSave(const std::string& name, const uint8_t* data, size_t len, const std::string& meta) {
  if (!same(saveResult, "none")) return saveResult;
  saved[name] = std::string(reinterpret_cast<const char*>(data), len);
  saved[name + ".meta"] = meta;
  return "none";
}
std::vector<std::string> heaps;
void fakeHeap(const char* when) { heaps.push_back(when); }
FakeTransport* serviceTransport = nullptr;
uint32_t fakeNow() { return serviceTransport->clock; }

void test_service() {
  FakeTransport t;
  serviceTransport = &t;
  t.sites[kArticleUrl].response =
      ok("Content-Type: text/html\r\nContent-Length: 31\r\n", "<title>A &amp; B</title><p>wind");
  WebFns fns{fakeJoin, fakeOff, fakeIsOn, fakeCredentials, fakeSave, fakeHeap, collect, fakeNow};
  WebService web(fns, t);
  lines.clear();
  const char* why = nullptr;
  CHECK(!web.start("nonsense", true, why) && same(why, "url") && !web.busy());
  CHECK(web.start(kArticleUrl, true, why) && web.busy());
  CHECK(!web.start(kArticleUrl, true, why) && same(why, "busy"));
  CHECK(web.work());
  CHECK(!web.busy() && !web.work());
  CHECK(web.last().ok && web.last().file == "/pxos/web/pages.example.test-article.html" && web.last().written == 31);
  CHECK(saved["pages.example.test-article.html"] == "<title>A &amp; B</title><p>wind");
  // The sidecar: where it came from, its type and its title.
  CHECK(saved["pages.example.test-article.html.meta"] ==
        std::string("pxos-web-page 1\nurl: ") + kArticleUrl + "\nfinal-url: " + kArticleUrl +
            "\ncontent-type: text/html\ntitle: A & B\nbytes: 31\n");
  CHECK(joins == 1 && offs == 1 && !radioOn);
  CHECK(logged("ui: web fetch start host=pages.example.test tls=1 encoding=gzip"));
  CHECK(logged("ui: wifi join ok=1 "));
  CHECK(logged("ui: wifi off ms="));
  CHECK(logged("ui: web fetch done ok=1 reason=none status=200 redirects=0 encoding=identity chunked=0 "));
  CHECK(logged("file=/pxos/web/pages.example.test-article.html"));
  CHECK(!logged("secret") && !logged("Placeholder Net") && !logged("/article "));
  CHECK((heaps == std::vector<std::string>{"web_before", "web_joined", "web_connected", "web_body", "web_after"}));

  // The radio already on (a sync's, say): not joined, and left on.
  radioOn = true;
  joins = offs = 0;
  CHECK(web.start(kArticleUrl, false, why));
  web.work();
  CHECK(web.last().ok && joins == 0 && offs == 0 && radioOn);
  radioOn = false;

  // A join that fails: nothing fetched, the radio off.
  joinWorks = false;
  lines.clear();
  CHECK(web.start(kArticleUrl, true, why));
  web.work();
  CHECK(!web.last().ok && same(web.last().reason, "join") && !radioOn && t.requests.size() == 2);
  CHECK(logged("ui: wifi off ms="));
  CHECK(logged("ui: web fetch done ok=0 reason=join "));
  joinWorks = true;

  // No network chosen.
  creds = Credentials{};
  CHECK(web.start(kArticleUrl, true, why));
  web.work();
  CHECK(same(web.last().reason, "no_network"));
  creds = Credentials{"Placeholder Net", "secret"};

  // A fetch that fails: the radio still turned off.
  offs = 0;
  CHECK(web.start("https://nowhere.example.test/", true, why));
  web.work();
  CHECK(same(web.last().reason, "dns") && offs == 1 && !radioOn);

  // The card: full, gone, or a write that fails (the card looked at again).
  for (const char* result : {"card_full", "no_card", "card_write"}) {
    saveResult = result;
    CHECK(web.start(kArticleUrl, true, why));
    web.work();
    CHECK(!web.last().ok && same(web.last().reason, result) && web.last().file.empty());
    CHECK(web.takeCardFailed() == same(result, "card_write"));
    CHECK(!web.takeCardFailed());
  }
  saveResult = "none";

  // A fetch no worker will run.
  CHECK(web.start(kArticleUrl, true, why));
  web.drop();
  CHECK(!web.busy() && !web.work());
}

// The Browser's: a fetch stopped between reads, Cancel before and during
// the join, and a radio it joined left on (keepRadio) for the next.
int stopAfter = -1;  // the stop asked after this many asks; -1 never
bool stopNow() { return stopAfter >= 0 && stopAfter-- == 0; }
WebService* cancelling = nullptr;
JoinReport cancelDuringJoin(const Credentials& c) {
  if (cancelling) cancelling->cancel();
  JoinReport r;
  r.reason = "stopped";  // the wait hook said stop
  (void)c;
  ++joins;
  return r;
}

void test_service_browser() {
  // webFetch stops when asked, between hops and reads: no page.
  {
    FakeTransport t;
    t.piece = 64;
    t.sites[kArticleUrl].response = ok("Content-Type: text/html\r\n", std::string(4000, 'x'));
    for (int after : {0, 1, 5}) {
      stopAfter = after;
      WebFetchOptions o;
      o.stopped = stopNow;
      WebBody body;
      const WebFetchReport r = webFetch(t, kArticleUrl, o, body);
      CHECK(!r.ok && same(r.reason, "cancelled") && body.size() < 4000);
    }
    stopAfter = -1;
  }
  FakeTransport t;
  serviceTransport = &t;
  t.sites[kArticleUrl].response = ok("Content-Type: text/html\r\nContent-Length: 4\r\n", "<p>a");
  WebFns fns{fakeJoin, fakeOff, fakeIsOn, fakeCredentials, fakeSave, fakeHeap, collect, fakeNow};
  WebService web(fns, t);
  const char* why = nullptr;
  radioOn = false;
  joins = offs = 0;
  // Kept: the radio it joined stays on, said in Done.
  CHECK(web.start(kArticleUrl, true, why, true) && web.step() == WebService::Step::Idle);
  CHECK(web.work());
  CHECK(web.last().ok && web.last().radioKept && radioOn && joins == 1 && offs == 0);
  // The next finds it on: no join, and it stays on.
  CHECK(web.start(kArticleUrl, true, why, true));
  web.work();
  CHECK(web.last().ok && !web.last().radioKept && !web.last().joined && joins == 1 && radioOn);
  radioOn = false;
  // A join that fails is turned off, kept or not.
  joinWorks = false;
  CHECK(web.start(kArticleUrl, true, why, true));
  web.work();
  CHECK(!web.last().ok && !web.last().radioKept && offs == 1 && !radioOn);
  joinWorks = true;
  // Cancel before it runs: no join, nothing fetched.
  offs = joins = 0;
  const size_t asked = t.requests.size();
  CHECK(web.start(kArticleUrl, true, why, true));
  web.cancel();
  CHECK(web.cancelled());
  web.work();
  CHECK(same(web.last().reason, "cancelled") && joins == 0 && t.requests.size() == asked && !web.cancelled());
  CHECK(web.step() == WebService::Step::Idle);
  // Cancel during the join: said as cancelled, not as a failed join; off.
  WebFns during = fns;
  during.join = cancelDuringJoin;
  WebService web2(during, t);
  cancelling = &web2;
  CHECK(web2.start(kArticleUrl, true, why, true));
  web2.work();
  CHECK(same(web2.last().reason, "cancelled") && !web2.last().radioKept && offs == 1 && t.requests.size() == asked);
  cancelling = nullptr;
  // Cancel with nothing running does nothing.
  web.cancel();
  CHECK(!web.cancelled());
}

}  // namespace

int main() {
  test_urls();
  test_heads();
  test_chunked();
  test_gzip();
  test_fetch_identity_and_gzip();
  test_fetch_chunked_and_close();
  test_fetch_redirects();
  test_fetch_failures();
  test_hop_lines();
  test_file_names();
  test_root_bundle();
  test_service();
  test_service_browser();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
