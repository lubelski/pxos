// Host tests for the web fetch (src/net/web_fetch.h, web_service.h) and the
// root bundle (src/net/root_bundle.h) and the certificate check's decision on
// real chains (rootsVouchFor): URLs and Location headers, response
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
#include "../../src/net/tls_memory.h"
#include "../../src/ui/clock.h"
#include "../../src/net/web_service.h"
#include "../../src/web/instapaper.h"
#include "../../src/web/web_pages.h"
#include "instapaper_answers.h"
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
  int64_t lastClock = 0;  // the clock the last open() was given

  std::unique_ptr<WebConnection> open(const Url& url, int64_t clockSeconds, WebOpen& r) override {
    ++opens;
    lastClock = clockSeconds;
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

// Which of mbedTLS's blocks the device offers to PSRAM first (tls_memory.h):
// a record buffer and a certificate's copy do, a context or a big number
// does not, and a size that overflows is refused before any heap is asked.
void test_tls_memory() {
  size_t bytes = 0;
  CHECK(net::tlsCallocBytes(1, 16717, bytes) && bytes == 16717 && net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(1, 1400, bytes) && net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(1, 1024, bytes) && net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(1, 1023, bytes) && !net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(128, 4, bytes) && bytes == 512 && !net::tlsPsramFirst(bytes));  // RSA-4096's limbs
  CHECK(net::tlsCallocBytes(256, 4, bytes) && bytes == 1024 && net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(0, 64, bytes) && bytes == 0 && !net::tlsPsramFirst(bytes));
  CHECK(net::tlsCallocBytes(64, 0, bytes) && bytes == 0);
  const size_t big = static_cast<size_t>(-1);
  CHECK(!net::tlsCallocBytes(big / 2 + 1, 2, bytes) && !net::tlsCallocBytes(2, big / 2 + 1, bytes));
  CHECK(net::tlsCallocBytes(big, 1, bytes) && bytes == big);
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

// --- The certificate check's decision (rootsVouchFor), on real chains ---
//
// test/host/fixtures/tls/ holds the certificates some public servers sent
// (README.md there). mbedTLS builds a chain from them and hands each
// certificate to the check from the top down; chainPasses() does what it
// does after building one whose signatures all verified: kCertNotTrusted on
// the top certificate, any other flags as the test gives them.

std::vector<uint8_t> fixture(const std::string& name) {
  const std::string path = "test/host/fixtures/tls/" + name + ".der";
  std::vector<uint8_t> out;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f);
  }
  if (out.empty()) std::fprintf(stderr, "missing fixture %s\n", path.c_str());
  return out;
}

// One DER element at `at`: its start, where its contents start, its end.
struct Element {
  size_t start = 0, body = 0, end = 0;
};
bool element(const std::vector<uint8_t>& d, size_t at, Element& e) {
  if (at + 2 > d.size()) return false;
  e.start = at;
  size_t n = d[at + 1];
  at += 2;
  if (n & 0x80) {
    const size_t count = n & 0x7f;
    if (count == 0 || count > 3 || at + count > d.size()) return false;
    n = 0;
    for (size_t i = 0; i < count; ++i) n = n << 8 | d[at++];
  }
  if (at + n > d.size()) return false;
  e.body = at;
  e.end = at + n;
  return true;
}

// A certificate's issuer, subject and public key, as mbedTLS gives them
// (issuer_raw, subject_raw, pk_raw: each whole element).
ChainCert fields(const std::vector<uint8_t>& d) {
  ChainCert c;
  Element cert, tbs, f;
  if (!element(d, 0, cert) || !element(d, cert.body, tbs)) return c;
  Der parts[7];
  size_t at = tbs.body;
  for (Der& part : parts) {
    if (!element(d, at, f)) return c;
    part = {d.data() + f.start, f.end - f.start};
    at = f.end;
  }
  const Der* rest = d[tbs.body] == 0xa0 ? parts + 1 : parts;  // [0] version
  // serial, signature algorithm, issuer, validity, subject, public key
  c.issuer = rest[2];
  c.subject = rest[4];
  c.publicKey = rest[5];
  return c;
}

// A certificate's notBefore and notAfter, as mbedTLS reads them: UTCTime
// (YYMMDDHHMMSSZ, 1950 to 2049) or GeneralizedTime (YYYYMMDDHHMMSSZ).
struct Validity {
  CertTime from, to;
};
CertTime certTimeAt(const uint8_t* p, size_t len, bool utc) {
  auto num = [&](size_t at, size_t n) {
    int v = 0;
    for (size_t i = 0; i < n && at + i < len; ++i) v = v * 10 + (p[at + i] - '0');
    return v;
  };
  CertTime t;
  size_t at = 0;
  if (utc) {
    t.year = num(0, 2);
    t.year += t.year < 50 ? 2000 : 1900;
    at = 2;
  } else {
    t.year = num(0, 4);
    at = 4;
  }
  t.month = num(at, 2);
  t.day = num(at + 2, 2);
  t.hour = num(at + 4, 2);
  t.minute = num(at + 6, 2);
  t.second = num(at + 8, 2);
  return t;
}
Validity validity(const std::vector<uint8_t>& d) {
  Validity v;
  Element cert, tbs, f, from, to;
  if (!element(d, 0, cert) || !element(d, cert.body, tbs)) return v;
  size_t at = tbs.body;
  const int skip = d[tbs.body] == 0xa0 ? 4 : 3;  // [0] version, serial, signature algorithm, issuer
  for (int i = 0; i < skip; ++i) {
    if (!element(d, at, f)) return v;
    at = f.end;
  }
  if (!element(d, at, f) || !element(d, f.body, from) || !element(d, from.end, to)) return v;
  v.from = certTimeAt(d.data() + from.body, from.end - from.body, d[from.start] == 0x17);
  v.to = certTimeAt(d.data() + to.body, to.end - to.body, d[to.start] == 0x17);
  return v;
}

// SignedWith for the tests: the signature verifies with `expectKey` only.
// Records each key it was asked about.
struct FakeSignature {
  Der expectKey;
  int asked = 0;
};
bool fakeSignedWith(void* ctx, const uint8_t* key, size_t keyLen) {
  FakeSignature& f = *static_cast<FakeSignature*>(ctx);
  ++f.asked;
  return f.expectKey.p && keyLen == f.expectKey.len && std::memcmp(key, f.expectKey.p, keyLen) == 0;
}

bool vouched(const ChainCert& c, int depth, uint32_t flags, FakeSignature* sig = nullptr) {
  FakeSignature none;
  return rootsVouchFor(kRootBundle, kRootBundleBytes, c, depth, flags, fakeSignedWith, sig ? sig : &none);
}

// The server's certificates, its own first, as it sent them; `extra[i]`
// added to certificate i's flags. True when every certificate ends with no
// flags, as the handshake requires.
bool chainPasses(const std::vector<std::vector<uint8_t>>& chain, std::vector<uint32_t> extra = {},
                 FakeSignature* sig = nullptr) {
  extra.resize(chain.size(), 0);
  extra.back() |= kCertNotTrusted;
  uint32_t all = 0;
  for (int depth = static_cast<int>(chain.size()) - 1; depth >= 0; --depth) {
    uint32_t flags = extra[depth];
    if (flags && vouched(fields(chain[depth]), depth, flags, sig)) flags = 0;
    all |= flags;
  }
  return all == 0;
}

void test_roots_vouch() {
  const auto ex0 = fixture("example.com.0"), ex1 = fixture("example.com.1"), ex2 = fixture("example.com.2"),
             ex3 = fixture("example.com.3");
  const auto cf0 = fixture("www.cloudflare.com.0"), cf1 = fixture("www.cloudflare.com.1"),
             cf2 = fixture("www.cloudflare.com.2");
  const auto hn0 = fixture("news.ycombinator.com.0"), hn1 = fixture("news.ycombinator.com.1"),
             hn2 = fixture("news.ycombinator.com.2"), hn3 = fixture("news.ycombinator.com.3");
  const auto exp0 = fixture("expired.badssl.com.0"), exp1 = fixture("expired.badssl.com.1"),
             exp2 = fixture("expired.badssl.com.2");
  const auto ur0 = fixture("untrusted-root.badssl.com.0"), ur1 = fixture("untrusted-root.badssl.com.1");

  // A root's cross-signed copy on top. example.com sends SSL.com TLS ECC
  // Root CA 2022 signed by AAA Certificate Services, Cloudflare GTS Root R4
  // signed by GlobalSign Root CA; the bundle has the first of each and not
  // the second. The issuer is not a root, so no signature is checked.
  FakeSignature sig;
  CHECK(vouched(fields(ex3), 3, kCertNotTrusted, &sig));
  CHECK(sig.asked == 0);
  CHECK(vouched(fields(cf2), 2, kCertNotTrusted));
  CHECK(vouched(fields(cf2), 2, kCertNotTrusted | kCertBadMd));
  CHECK(chainPasses({ex0, ex1, ex2, ex3}));
  CHECK(chainPasses({cf0, cf1, cf2}));
  // The copy's own dates and signature algorithm are the older root's word.
  CHECK(vouched(fields(cf2), 2, kCertNotTrusted | kCertExpired));
  CHECK(vouched(fields(cf2), 2, kCertNotTrusted | kCertFuture | kCertBadPk));
  // expired.badssl.com sends COMODO RSA Certification Authority signed by
  // AddTrust External CA Root, which expired in 2020; its own certificate
  // expired in 2015, and that still fails the chain.
  CHECK(vouched(fields(exp2), 2, kCertNotTrusted | kCertExpired));
  CHECK(!chainPasses({exp0, exp1, exp2}, {kCertExpired, 0, kCertExpired}));
  CHECK(chainPasses({exp0, exp1, exp2}, {0, 0, kCertExpired}));

  // A root's name with another key does not stand for the root.
  ChainCert forged = fields(cf2);
  forged.publicKey = fields(cf1).publicKey;
  CHECK(!vouched(forged, 2, kCertNotTrusted));
  forged = fields(cf2);
  std::vector<uint8_t> key(forged.publicKey.p, forged.publicKey.p + forged.publicKey.len);
  key.back() ^= 1;
  forged.publicKey = {key.data(), key.size()};
  CHECK(!vouched(forged, 2, kCertNotTrusted));
  // A root's key with another name does not either.
  forged = fields(cf2);
  forged.subject = fields(cf1).subject;
  CHECK(!vouched(forged, 2, kCertNotTrusted));
  // Nor does a root's form as the server's own certificate.
  CHECK(!vouched(fields(cf2), 0, kCertNotTrusted));
  // Nor with any other flag: the host name not matching, revoked, a weak key.
  CHECK(!vouched(fields(cf2), 2, kCertNotTrusted | 0x04));
  CHECK(!vouched(fields(cf2), 2, kCertNotTrusted | 0x02));
  CHECK(!vouched(fields(cf2), 2, kCertNotTrusted | 0x010000));
  // Without kCertNotTrusted there is nothing for the roots to settle.
  CHECK(!vouched(fields(cf2), 2, kCertExpired));
  CHECK(!vouched(fields(cf2), 2, 0));

  // An issuer that is not a root, and no root's form: refused.
  CHECK(!vouched(fields(ur1), 1, kCertNotTrusted));
  CHECK(!chainPasses({ur0, ur1}));
  CHECK(!chainPasses({ex0, ex1}));  // the chain cut short of the roots
  CHECK(!chainPasses({cf0}));

  // Signed by a root, the path ESP-IDF's own check takes: the issuer's key
  // asked for, and the signature decides. SSL.com TLS Transit ECC CA R2 is
  // signed by SSL.com TLS ECC Root CA 2022, whose key ex3 carries.
  sig = FakeSignature{fields(ex3).publicKey};
  CHECK(vouched(fields(ex2), 2, kCertNotTrusted, &sig));
  CHECK(sig.asked == 1);
  CHECK(vouched(fields(ex2), 2, kCertNotTrusted | kCertBadMd, &sig));
  CHECK(chainPasses({ex0, ex1, ex2}, {}, &sig));
  FakeSignature bad{fields(cf2).publicKey};  // the signature does not verify
  CHECK(!vouched(fields(ex2), 2, kCertNotTrusted, &bad));
  CHECK(bad.asked == 1);
  CHECK(!chainPasses({ex0, ex1, ex2}, {}, &bad));
  // Signed by a root but expired: not settled by the roots.
  CHECK(!vouched(fields(ex2), 2, kCertNotTrusted | kCertExpired, &sig));
  // ISRG Root X2 signed by ISRG Root X1 tops news.ycombinator.com's chain.
  // On the device it passes by its issuer, X1 being a root; it is also X2's
  // own form, which is what passes here, where the fake knows no X1 key.
  FakeSignature any{fields(hn3).publicKey};
  CHECK(chainPasses({hn0, hn1, hn2, hn3}, {}, &any));

  // A certificate under a root's form whose signature did not verify with
  // the root's key (mbedTLS flags it kCertNotTrusted) is not vouched for by
  // the root's form above it: its issuer's key is asked, and refuses.
  bad = FakeSignature{};
  CHECK(!vouched(fields(cf1), 1, kCertNotTrusted, &bad));
  CHECK(!chainPasses({cf0, cf1, cf2}, {0, kCertNotTrusted}, &bad));

  // A bundle cut short matches nothing past its end, and reads nothing there.
  CHECK(!rootsVouchFor(kRootBundle, 6, fields(cf2), 2, kCertNotTrusted, fakeSignedWith, &bad));
}

// --- Dates (certDateFlags), as the device's check adds them ---
//
// The device's mbedTLS sets no date flags (no MBEDTLS_HAVE_TIME_DATE):
// datedChainPasses() adds certDateFlags() to each certificate's flags by a
// pretend clock, as verifyWithRootBundle() does, before rootsVouchFor().
// kNoClock checks no dates. `dates[i]`, when given, stands in for
// certificate i's own validity.

int64_t at(int y, int m, int d, int h = 12) { return ui::toSeconds({y, m, d, h, 0, 0}); }

uint32_t datedChainFlags(const std::vector<std::vector<uint8_t>>& chain, int64_t clock,
                         std::vector<Validity> dates = {}, FakeSignature* sig = nullptr) {
  uint32_t all = 0;
  for (int depth = static_cast<int>(chain.size()) - 1; depth >= 0; --depth) {
    uint32_t flags = depth == static_cast<int>(chain.size()) - 1 ? kCertNotTrusted : 0;
    const Validity v = depth < static_cast<int>(dates.size()) && dates[depth].to.year ? dates[depth]
                                                                                        : validity(chain[depth]);
    if (clock != kNoClock) flags |= certDateFlags(v.from, v.to, clock);
    if (flags && vouched(fields(chain[depth]), depth, flags, sig)) flags = 0;
    all |= flags;
  }
  return all;
}

void test_cert_dates() {
  const auto ex0 = fixture("example.com.0"), ex1 = fixture("example.com.1"), ex2 = fixture("example.com.2"),
             ex3 = fixture("example.com.3");
  const auto cf0 = fixture("www.cloudflare.com.0"), cf1 = fixture("www.cloudflare.com.1"),
             cf2 = fixture("www.cloudflare.com.2");
  const auto exp0 = fixture("expired.badssl.com.0"), exp1 = fixture("expired.badssl.com.1"),
             exp2 = fixture("expired.badssl.com.2");
  const int64_t today = at(2026, 12, 26);

  // The fixtures' dates read as openssl shows them.
  const Validity leaf = validity(exp0);
  CHECK(leaf.to.year == 2015 && leaf.to.month == 4 && leaf.to.day == 12);
  const Validity cfLeaf = validity(cf0);
  CHECK(cfLeaf.from.year == 2026 && cfLeaf.from.month == 12 && cfLeaf.from.day == 24 && cfLeaf.from.hour == 1);
  CHECK(cfLeaf.to.year == 2027 && cfLeaf.to.month == 2 && cfLeaf.to.day == 22);

  // In date: no flags.
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, today) == 0);
  CHECK(datedChainFlags({cf0, cf1, cf2}, today) == 0);
  CHECK(datedChainFlags({ex0, ex1, ex2, ex3}, today) == 0);

  // An expired certificate of the server's own: refused, with 0x1.
  CHECK(certDateFlags(leaf.from, leaf.to, today) == kCertExpired);
  CHECK(datedChainFlags({exp0, exp1, exp2}, today) == kCertExpired);
  // Not yet valid: refused, with kCertFuture. Cloudflare's certificate
  // starts on 2026-12-24 at 01:12 UTC.
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, at(2026, 12, 20)) == kCertFuture);
  CHECK(datedChainFlags({cf0, cf1, cf2}, at(2026, 12, 20)) == kCertFuture);
  // A day's slack either way, for a clock with no time zone.
  const int64_t ends = ui::toSeconds({2027, 2, 22, 0, 12, 22});
  CHECK(cfLeaf.to.hour == 0 && cfLeaf.to.minute == 12 && cfLeaf.to.second == 22);
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, ends + kClockSlackSeconds) == 0);
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, ends + kClockSlackSeconds + 1) == kCertExpired);
  const int64_t starts = ui::toSeconds({2026, 12, 24, 1, 12, 52});
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, starts - kClockSlackSeconds) == 0);
  CHECK(certDateFlags(cfLeaf.from, cfLeaf.to, starts - kClockSlackSeconds - 1) == kCertFuture);

  // An expired intermediate: refused. WE6's notAfter moved into the past,
  // the rest as sent.
  Validity we6 = validity(cf1);
  we6.to = {2026, 12, 1, 0, 0, 0};
  CHECK(datedChainFlags({cf0, cf1, cf2}, today, {{}, we6}) == kCertExpired);
  // Signed by a root but expired: the issuer path does not settle it either.
  FakeSignature sig{fields(ex3).publicKey};
  Validity r2 = validity(ex2);
  r2.to = {2026, 1, 1, 0, 0, 0};
  CHECK(datedChainFlags({ex0, ex1, ex2}, today, {{}, {}, r2}, &sig) == (kCertExpired | kCertNotTrusted));
  CHECK(datedChainFlags({ex0, ex1, ex2}, today, {}, &sig) == 0);  // in date, the same path passes

  // A root's cross-signed form out of date still stands for the root:
  // COMODO RSA Certification Authority signed by AddTrust, which expired on
  // 2020-05-30. With the server's own certificate in date (its notAfter
  // moved on), the chain passes.
  const Validity cross = validity(exp2);
  CHECK(cross.to.year == 2020 && cross.to.month == 5 && cross.to.day == 30);
  CHECK(certDateFlags(cross.from, cross.to, today) == kCertExpired);
  Validity leafInDate = leaf;
  leafInDate.to = {2027, 1, 1, 0, 0, 0};
  CHECK(datedChainFlags({exp0, exp1, exp2}, today, {leafInDate}) == 0);
  // GTS Root R4's cross-signed form after it ends (2028-01-28), the rest
  // pretended in date: still passes.
  Validity later = validity(cf0);
  later.to = {2030, 1, 1, 0, 0, 0};
  CHECK(datedChainFlags({cf0, cf1, cf2}, at(2028, 6, 1), {later}) == 0);

  // The clock not known: no dates checked, so the expired certificate is
  // not refused for them.
  CHECK(datedChainFlags({exp0, exp1, exp2}, kNoClock) == 0);

  // The Browser's out-of-date alert: dates and nothing else.
  CHECK(certOnlyOutOfDate(kCertExpired) && certOnlyOutOfDate(kCertFuture) &&
        certOnlyOutOfDate(kCertExpired | kCertFuture));
  CHECK(!certOnlyOutOfDate(0) && !certOnlyOutOfDate(kCertNotTrusted) &&
        !certOnlyOutOfDate(kCertExpired | kCertNotTrusted) && !certOnlyOutOfDate(0x04) &&
        !certOnlyOutOfDate(0xffffffffu));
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
  CHECK(logged("ui: web fetch start host=pages.example.test tls=1 encoding=gzip dates=unchecked"));
  CHECK(t.lastClock == kNoClock);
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
  // The clock the main loop gave reaches the transport, for the dates.
  CHECK(web.start(kArticleUrl, true, why, false, 123456789) && web.work());
  CHECK(logged("ui: web fetch start host=pages.example.test tls=1 encoding=gzip dates=checked"));
  CHECK(t.lastClock == 123456789);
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


// --- A bearer token (docs/instapaper.md) ---

constexpr const char* kToken = "test-token-not-real";
const std::string kApi = "https://api.example.test/api/2/me";
bool hasAuth(const std::string& request) { return request.find("Authorization: Bearer ") != std::string::npos; }
bool anyLineHolds(const char* needle) { return logged(needle); }

void test_fetch_bearer() {
  // Sent to the host asked for, over TLS, with the Accept asked for.
  {
    FakeTransport t;
    t.sites[kApi].response = ok("Content-Type: application/json\r\nContent-Length: 8\r\n", "{\"id\":1}");
    WebFetchOptions o;
    o.bearer = kToken;
    o.accept = "application/json";
    o.log = collect;
    lines.clear();
    WebBody body;
    const WebFetchReport r = webFetch(t, kApi, o, body);
    CHECK(r.ok && r.authHops == 1 && !r.authDropped && bodyText(body) == "{\"id\":1}");
    CHECK(t.requests.size() == 1);
    CHECK(t.requests[0].find(std::string("Authorization: Bearer ") + kToken + "\r\n") != std::string::npos);
    CHECK(t.requests[0].find("Accept: application/json\r\n") != std::string::npos);
    CHECK(logged("ui: web hop n=0 host=api.example.test tls=1 status=200 reason=none ") && logged(" auth=sent"));
    CHECK(!anyLineHolds(kToken) && !anyLineHolds("Bearer"));
  }
  // A redirect on the same host keeps it; to another host, or to http,
  // drops it for that hop and every one after, even back on the host.
  {
    FakeTransport t;
    t.sites[kApi].response = "HTTP/1.1 302 Found\r\nLocation: /api/2/me2\r\n\r\n";
    t.sites["https://api.example.test/api/2/me2"].response =
        "HTTP/1.1 302 Found\r\nLocation: https://cdn.example.test/x\r\n\r\n";
    t.sites["https://cdn.example.test/x"].response =
        "HTTP/1.1 302 Found\r\nLocation: https://api.example.test/api/2/back\r\n\r\n";
    t.sites["https://api.example.test/api/2/back"].response = ok("Content-Length: 2\r\n", "{}");
    WebFetchOptions o;
    o.bearer = kToken;
    o.log = collect;
    lines.clear();
    WebBody body;
    const WebFetchReport r = webFetch(t, kApi, o, body);
    CHECK(r.ok && r.redirects == 3 && r.authHops == 2 && r.authDropped);
    CHECK(t.requests.size() == 4);
    CHECK(hasAuth(t.requests[0]) && hasAuth(t.requests[1]) && !hasAuth(t.requests[2]) && !hasAuth(t.requests[3]));
    CHECK(logged(" auth=dropped") && !anyLineHolds(kToken));
  }
  {
    FakeTransport t;
    t.sites[kApi].response = "HTTP/1.1 301 Moved\r\nLocation: http://api.example.test/api/2/me\r\n\r\n";
    t.sites["http://api.example.test/api/2/me"].response = ok("Content-Length: 2\r\n", "{}");
    WebFetchOptions o;
    o.bearer = kToken;
    WebBody body;
    const WebFetchReport r = webFetch(t, kApi, o, body);
    CHECK(r.ok && r.authDropped && t.requests.size() == 2 && hasAuth(t.requests[0]) && !hasAuth(t.requests[1]));
  }
  // Another port on the same host is another origin.
  {
    FakeTransport t;
    t.sites[kApi].response = "HTTP/1.1 302 Found\r\nLocation: https://api.example.test:8443/x\r\n\r\n";
    t.sites["https://api.example.test:8443/x"].response = ok("Content-Length: 2\r\n", "{}");
    WebFetchOptions o;
    o.bearer = kToken;
    WebBody body;
    CHECK(webFetch(t, kApi, o, body).ok && t.requests.size() == 2 && !hasAuth(t.requests[1]));
  }
  // Never over plain http, and never a token a header cannot carry: refused
  // before any connection.
  {
    FakeTransport t;
    t.sites["http://api.example.test/api/2/me"].response = ok("Content-Length: 2\r\n", "{}");
    WebFetchOptions o;
    o.bearer = kToken;
    WebBody body;
    WebFetchReport r = webFetch(t, "http://api.example.test/api/2/me", o, body);
    CHECK(!r.ok && same(r.reason, "auth") && t.opens == 0);
    o.bearer = "bad\r\nX-Injected: 1";
    r = webFetch(t, kApi, o, body);
    CHECK(!r.ok && same(r.reason, "auth") && t.opens == 0);
    o.bearer = "has space";
    CHECK(same(webFetch(t, kApi, o, body).reason, "auth"));
  }
  // Without one, no header and no auth note: requests as before.
  {
    FakeTransport t;
    t.sites[kApi].response = ok("Content-Length: 2\r\n", "{}");
    WebFetchOptions o;
    o.log = collect;
    lines.clear();
    WebBody body;
    CHECK(webFetch(t, kApi, o, body).ok && !hasAuth(t.requests[0]) && !logged("auth="));
    CHECK(t.requests[0].find("Accept: text/html,") != std::string::npos);
  }
  CHECK(bearerFits(kToken) && !bearerFits("") && !bearerFits("a b") && !bearerFits(std::string(513, 'a')));
}

// The service: an API's call kept in memory, its token in no line, the
// token's copy wiped, and an http URL with a token refused.
void test_service_memory() {
  FakeTransport t;
  serviceTransport = &t;
  const std::string me = "{\"id\":42,\"username\":\"reader@example.test\",\"x\":1}  ";
  t.sites[kApi].response =
      ok("Content-Type: application/json\r\nContent-Length: " + std::to_string(me.size()) + "\r\n", me);
  t.sites["https://api.example.test/api/2/denied"].response =
      "HTTP/1.1 401 Unauthorized\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{}";
  WebFns fns{fakeJoin, fakeOff, fakeIsOn, fakeCredentials, fakeSave, fakeHeap, collect, fakeNow};
  WebService web(fns, t);
  saved.clear();
  lines.clear();
  radioOn = false;
  const char* why = nullptr;
  WebRequest q;
  q.url = kApi;
  q.bearer = kToken;
  q.accept = "application/json";
  q.toMemory = true;
  CHECK(web.start(std::move(q), why));
  CHECK(q.bearer.empty());  // the caller's copy wiped
  WebBody body;
  CHECK(!web.takeBody(body));  // not yet
  CHECK(web.work());
  CHECK(web.last().ok && web.last().file.empty() && web.last().written == 0 && saved.empty());
  CHECK(web.takeBody(body) && bodyText(body).rfind("{\"id\":42,", 0) == 0);
  CHECK(!web.takeBody(body));  // once
  CHECK(hasAuth(t.requests.back()));
  CHECK(logged("ui: web fetch start host=api.example.test tls=1 encoding=gzip dates=unchecked auth=1"));
  CHECK(logged("file=memory"));
  CHECK(!anyLineHolds(kToken) && !anyLineHolds("reader@example.test") && !anyLineHolds("/api/2/me"));
  // A 401: no body kept, the status said.
  WebRequest d;
  d.url = "https://api.example.test/api/2/denied";
  d.bearer = kToken;
  d.toMemory = true;
  CHECK(web.start(std::move(d), why) && web.work());
  CHECK(!web.last().ok && same(web.last().reason, "status") && web.last().fetch.status == 401 && !web.takeBody(body));
  // An http URL with a token: refused at once, its copy wiped all the same.
  WebRequest h;
  h.url = "http://api.example.test/api/2/me";
  h.bearer = kToken;
  CHECK(!web.start(std::move(h), why) && same(why, "url") && h.bearer.empty() && !web.busy());
  CHECK(!anyLineHolds(kToken));
}

// An Instapaper article: /parse's answer made into its page on the worker
// (WebRequest::shape), kept under the name asked for, its sidecar giving
// the article's own address; a body that is not the answer is not kept.
void test_service_shape() {
  FakeTransport t;
  serviceTransport = &t;
  const std::string parse = instapaper_answers::kParse1001;
  t.sites["https://api.example.test/api/2/bookmarks/1001/parse"].response =
      ok("Content-Type: application/json\r\nContent-Length: " + std::to_string(parse.size()) + "\r\n", parse);
  t.sites["https://api.example.test/api/2/bookmarks/9/parse"].response = ok("Content-Length: 2\r\n", "[]");
  WebFns fns{fakeJoin, fakeOff, fakeIsOn, fakeCredentials, fakeSave, fakeHeap, collect, fakeNow};
  WebService web(fns, t);
  saved.clear();
  lines.clear();
  saveResult = "none";
  radioOn = false;
  const char* why = nullptr;
  WebRequest q;
  q.url = "https://api.example.test/api/2/bookmarks/1001/parse";
  q.bearer = kToken;
  q.saveAs = "instapaper_1001.html";
  q.pageUrl = "https://pages.example.test/lamps";
  q.shape = web::instapaperArticlePage;
  CHECK(web.start(std::move(q), why) && web.work());
  CHECK(web.last().ok && web.last().file == "/pxos/web/instapaper_1001.html");
  const std::string& page = saved["instapaper_1001.html"];
  CHECK(page.rfind("<!DOCTYPE html>", 0) == 0 && page.find("<h1>The lamp keeper's year</h1>") != std::string::npos);
  CHECK(page.find("<a href=\"/links\">") != std::string::npos);
  CHECK(page.find("keeper\xE2\x80\x99s year began") != std::string::npos);
  CHECK(web.last().written == page.size());
  web::PageMeta meta;
  CHECK(web::parseMeta(saved["instapaper_1001.html.meta"], meta));
  CHECK(meta.url == "https://pages.example.test/lamps" && meta.finalUrl == "https://pages.example.test/lamps");
  CHECK(meta.contentType == "text/html; charset=utf-8" && meta.title == "The lamp keeper's year");
  CHECK(meta.bytes == page.size());
  CHECK(logged("ui: web shape ok=1 reason=none bytes="));
  CHECK(logged("file=/pxos/web/instapaper_1001.html"));
  CHECK(!logged(kToken) && !logged("lamp keeper") && !logged("/api/2") && !logged("/lamps"));
  // Not the answer: nothing kept.
  saved.clear();
  WebRequest b;
  b.url = "https://api.example.test/api/2/bookmarks/9/parse";
  b.bearer = kToken;
  b.saveAs = "instapaper_9.html";
  b.shape = web::instapaperArticlePage;
  CHECK(web.start(std::move(b), why) && web.work());
  CHECK(!web.last().ok && same(web.last().reason, "unreadable") && saved.empty());
  CHECK(logged("ui: web shape ok=0 reason=unreadable"));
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
  test_tls_memory();
  test_roots_vouch();
  test_cert_dates();
  test_service();
  test_service_browser();
  test_fetch_bearer();
  test_service_memory();
  test_service_shape();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
