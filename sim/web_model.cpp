// The simulator's web (src/net/web_transport.h): no network, model sites
// on the simulator's virtual clock, so `web fetch` and its failures run in
// the scenarios. Every name is a placeholder under .test, which no real
// network resolves. The pages are test/host/web_pages.h's.
//
//   https://pages.example.test/article    200, the article; gzipped when
//                                          the request asks for gzip
//   https://pages.example.test/chunked    200, the article in chunks of 700
//                                          bytes (one with an extension)
//   http://pages.example.test/old         301 to https://.../article
//   https://pages.example.test/moved      302 to "article?from=moved"
//   https://pages.example.test/loop       302 to itself
//   https://pages.example.test/missing    404
//   https://pages.example.test/huge       200, saying 3,000,000 bytes
//   https://pages.example.test/brotli     200, Content-Encoding: br
//   https://pages.example.test/notes.txt  200, text/plain
//   https://pages.example.test/links      200, a list of links (an
//                                          aggregator's front page)
//   https://pages.example.test/lamps      200, an article with links
//   https://pages.example.test/item?id=101  the same article: the list's
//                                          first link, which the Browser's
//                                          scenario taps
//   https://pages.example.test/story      302 to /lamps, so its links are
//                                          read against /lamps
//   https://pages.example.test/           302 to /links, the site's front
//                                          page (what the Browser's Go to…
//                                          fetches for a bare host)
//   https://expired.example.test/...      the handshake fails: an expired
//                                          certificate (mbedTLS's -0x2700,
//                                          flags 0x1)
//   https://slow.example.test/...         connects, then never answers
//   https://www.instapaper.com/api/2/...  Instapaper (docs/instapaper.md):
//                                          /me, /bookmarks and
//                                          /bookmarks/{id}/parse (1001 and
//                                          1003 an article, 1002 a 400),
//                                          test/host/instapaper_answers.h,
//                                          for the placeholder token
//                                          "test-token-not-real" as a
//                                          bearer, 401 for any other or
//                                          none, as the real API answers.
//                                          The only real name here, and
//                                          only ever answered by this model
//   any other host                        does not resolve
//
// A lookup takes 25 ms, a TCP connection 45, a handshake 850, the first
// byte 150 after the request, then 3 ms each further 1,460 bytes.

#include <algorithm>
#include <cstring>
#include <string>

#include "../test/host/instapaper_answers.h"
#include "../test/host/web_pages.h"
#include "net/web_transport.h"
#include "sim_host.h"

namespace net {

namespace {

constexpr uint32_t kDnsMs = 25, kTcpMs = 45, kTlsMs = 850, kFirstByteMs = 150, kSegmentMs = 3;
constexpr size_t kSegment = 1460;

std::string response(const std::string& status, const std::string& headers, const std::string& body) {
  return "HTTP/1.1 " + status + "\r\n" + headers + "Connection: close\r\n\r\n" + body;
}

std::string chunked(const std::string& body) {
  std::string out;
  for (size_t at = 0; at < body.size(); at += 700) {
    const std::string piece = body.substr(at, 700);
    char size[32];
    std::snprintf(size, sizeof(size), "%zx%s\r\n", piece.size(), at == 700 ? ";note=model" : "");
    out += size + piece + "\r\n";
  }
  return out + "0\r\n\r\n";
}

// The response to `request` (its first line and headers) on `host`.
std::string serve(const std::string& host, bool tls, const std::string& request) {
  const size_t sp1 = request.find(' '), sp2 = request.find(' ', sp1 + 1);
  const std::string target = request.substr(sp1 + 1, sp2 - sp1 - 1);
  const bool gzip = request.find("Accept-Encoding: gzip") != std::string::npos;
  const std::string article(web_pages::kArticle, web_pages::kArticleBytes);
  const std::string html = "Content-Type: text/html; charset=utf-8\r\n";
  if (host == "www.instapaper.com") {
    const std::string jsonType = "Content-Type: application/json; charset=UTF-8\r\n";
    const bool placeholder = request.find("\r\nAuthorization: Bearer test-token-not-real\r\n") != std::string::npos;
    auto json = [&](const char* status, const std::string& body) {
      return response(status, jsonType + "Content-Length: " + std::to_string(body.size()) + "\r\n", body);
    };
    namespace ia = instapaper_answers;
    const bool known = target == "/api/2/me" || target.rfind("/api/2/bookmarks?", 0) == 0 ||
                       target.rfind("/api/2/bookmarks/", 0) == 0;
    if (!tls || !known) return response("404 Not Found", "Content-Length: 0\r\n", "");
    if (!placeholder) return json("401 Unauthorized", ia::kDenied);
    if (target == "/api/2/me") return json("200 OK", "{\"id\": 1, \"username\": \"reader@example.test\", \"premium\": false}");
    if (target.rfind("/api/2/bookmarks?", 0) == 0) return json("200 OK", ia::kBookmarks);
    if (target == "/api/2/bookmarks/1001/parse") return json("200 OK", ia::kParse1001);
    if (target == "/api/2/bookmarks/1003/parse") return json("200 OK", ia::kParse1003);
    if (target == "/api/2/bookmarks/1002/parse") return json("400 Bad Request", ia::kUnavailable);
    return json("404 Not Found", "{\"error\": {\"code\": 404, \"message\": \"Not found\"}}");
  }
  if (host != "pages.example.test") return response("404 Not Found", "Content-Length: 0\r\n", "");
  if (!tls) {
    if (target == "/old") return response("301 Moved Permanently", "Location: https://pages.example.test/article\r\nContent-Length: 0\r\n", "");
    return response("404 Not Found", "Content-Length: 0\r\n", "");
  }
  if (target == "/article" || target == "/article?from=moved") {
    if (gzip) {
      const std::string g(reinterpret_cast<const char*>(web_pages::kArticleGzip), web_pages::kArticleGzipBytes);
      return response("200 OK", html + "Content-Encoding: gzip\r\nContent-Length: " + std::to_string(g.size()) + "\r\n", g);
    }
    return response("200 OK", html + "Content-Length: " + std::to_string(article.size()) + "\r\n", article);
  }
  if (target == "/chunked") return response("200 OK", html + "Transfer-Encoding: chunked\r\n", chunked(article));
  if (target == "/moved") return response("302 Found", "Location: article?from=moved\r\nContent-Length: 0\r\n", "");
  if (target == "/loop") return response("302 Found", "Location: /loop\r\nContent-Length: 0\r\n", "");
  if (target == "/huge") return response("200 OK", html + "Content-Length: 3000000\r\n", std::string(4000, 'x'));
  if (target == "/brotli")
    return response("200 OK", html + "Content-Encoding: br\r\nContent-Length: 4\r\n", std::string("\x0b\x02\x80\x03", 4));
  if (target == "/notes.txt") {
    const std::string notes = "wind, sea, sky\n";
    return response("200 OK", "Content-Type: text/plain\r\nContent-Length: " + std::to_string(notes.size()) + "\r\n", notes);
  }
  if (target == "/links") {
    const std::string links(web_pages::kLinks, web_pages::kLinksBytes);
    return response("200 OK", html + "Content-Length: " + std::to_string(links.size()) + "\r\n", links);
  }
  if (target == "/lamps" || target == "/item?id=101") {
    const std::string lamps(web_pages::kLamps, web_pages::kLampsBytes);
    return response("200 OK", html + "Content-Length: " + std::to_string(lamps.size()) + "\r\n", lamps);
  }
  if (target == "/story") return response("302 Found", "Location: /lamps\r\nContent-Length: 0\r\n", "");
  if (target == "/") return response("302 Found", "Location: /links\r\nContent-Length: 0\r\n", "");
  const std::string missing = "<p>Not here.</p>\n";
  return response("404 Not Found", html + "Content-Length: " + std::to_string(missing.size()) + "\r\n", missing);
}

class ModelConnection : public WebConnection {
 public:
  ModelConnection(std::string host, bool tls, bool silent) : host_(std::move(host)), tls_(tls), silent_(silent) {}

  bool write(const char* data, size_t len) override {
    request_.append(data, len);
    if (request_.find("\r\n\r\n") != std::string::npos && !answered_) {
      answered_ = true;
      if (!silent_) reply_ = serve(host_, tls_, request_);
    }
    return true;
  }

  int read(uint8_t* out, size_t max) override {
    if (silent_) {
      sim::advance(kWebReadTimeoutMs);
      return -1;
    }
    if (sent_ >= reply_.size()) return 0;
    sim::advance(sent_ == 0 ? kFirstByteMs : kSegmentMs);
    const size_t n = std::min({max, kSegment, reply_.size() - sent_});
    std::memcpy(out, reply_.data() + sent_, n);
    sent_ += n;
    return static_cast<int>(n);
  }

 private:
  std::string host_;
  bool tls_, silent_;
  std::string request_, reply_;
  bool answered_ = false;
  size_t sent_ = 0;
};

class ModelTransport : public WebTransport {
 public:
  std::unique_ptr<WebConnection> open(const Url& url, int64_t, WebOpen& r) override {
    sim::advance(kDnsMs);
    r.dnsMs = kDnsMs;
    const bool known =
        url.host == "pages.example.test" || url.host == "expired.example.test" || url.host == "slow.example.test" ||
        url.host == "www.instapaper.com";
    if (!known) {
      r.reason = "dns";
      return nullptr;
    }
    sim::advance(kTcpMs);
    r.tcpMs = kTcpMs;
    if (url.tls) {
      sim::advance(kTlsMs);
      r.tlsMs = kTlsMs;
      if (url.host == "expired.example.test") {
        r.reason = "tls";
        r.tlsError = -0x2700;  // MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
        r.tlsFlags = 0x01;     // MBEDTLS_X509_BADCERT_EXPIRED
        return nullptr;
      }
    }
    return std::make_unique<ModelConnection>(url.host, url.tls, url.host == "slow.example.test");
  }

  uint32_t nowMs() override { return sim::now(); }
};

ModelTransport transport;

}  // namespace

WebTransport& webTransport() { return transport; }

}  // namespace net
