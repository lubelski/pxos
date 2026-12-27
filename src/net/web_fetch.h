// An HTTP GET, HTTPS or plain, into memory (docs/web.md): the first step of
// reading web pages on the device itself, with no proxy. Pure C++: the
// connection comes in as an interface (WebTransport), so the host tests and
// the simulator run every byte of the protocol over models, and the device
// over Arduino's NetworkClientSecure (web_transport_esp32.cpp).
//
// What it does:
//   - One request a connection ("Connection: close"), HTTP/1.1, with an
//     honest user agent (kWebUserAgent).
//   - Redirects (301, 302, 303, 307, 308) followed, at most
//     kWebMaxRedirects, each to its Location resolved against the URL it
//     came from; https to http is allowed (a plain link is a plain link).
//   - The body framed by Content-Length, chunked transfer, or the server's
//     close; gzip asked for (or identity, by the caller's choice) and
//     inflated with the Reader's own inflate (book/inflate.h). Any other
//     Content-Encoding fails, since it was not asked for.
//   - Held to kWebMaxBodyBytes, before and after inflating, in bulk memory
//     (store/memory.h): PSRAM on the device.
//   - Times for each part, the bytes read from the network, and a word for
//     the log when it fails.
// It never logs the URL's path or query, which may hold a token.
//
// An API's bearer token (WebFetchOptions::bearer, docs/instapaper.md) goes
// in an Authorization header under three rules: only over TLS (a fetch of
// an http URL with a token is refused, "auth"); only to the host and port
// the fetch was asked for, so a redirect to another host, or from https to
// http, drops it for that hop and every hop after; and never into a log
// line, an error or a report. The request that held it is overwritten
// once sent.
//
// Later steps (reading the page, links, a cache for later) call webFetch()
// as it is.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace net {

constexpr size_t kWebMaxBodyBytes = 2 * 1024 * 1024;  // the body, as sent and as inflated
constexpr int kWebMaxRedirects = 5;
constexpr size_t kWebMaxHeadBytes = 16 * 1024;  // a response's status line and headers
constexpr size_t kWebMaxUrlBytes = 512;         // the serial line is 600
constexpr uint32_t kWebConnectTimeoutMs = 10000;  // the TCP connection, and the TLS handshake, each
constexpr uint32_t kWebReadTimeoutMs = 15000;     // any one read
constexpr uint32_t kWebTotalTimeoutMs = 90000;    // the whole fetch, redirects and all
constexpr const char* kWebUserAgent = "PxOS/1 (e-ink text reader; ESP32-S3)";

// An http or https URL, split. The fragment (#...) is dropped: it is the
// page's business, not the server's.
struct Url {
  bool tls = true;
  std::string host;     // lower case
  uint16_t port = 443;
  std::string target = "/";  // the path and query, as sent
  // "https://host[:port]/target", the port only when it is not the scheme's own.
  std::string text() const;
  // "host" or "host:port", as the Host header and the log give it.
  std::string authority() const;
};
// False for anything but http:// or https:// with a host; for user names
// and passwords in the URL ("user:pass@"), which this never sends; for IPv6
// literals; for spaces and control characters; and past kWebMaxUrlBytes.
bool parseUrl(std::string_view text, Url& out);
// A Location header's URL, read against `base`: absolute, scheme-relative
// ("//host/path"), absolute-path ("/path") or relative ("page?x").
bool resolveUrl(const Url& base, std::string_view location, Url& out);

// The parts of a response's head the fetch acts on.
struct ResponseHead {
  int status = 0;
  std::string location, contentType, contentEncoding, transferEncoding;
  bool hasLength = false;
  uint64_t length = 0;
};
// The head without its blank line: "HTTP/1.x NNN reason", then headers.
// False when the status line is not HTTP's or a header has no colon.
bool parseResponseHead(std::string_view head, ResponseHead& out);

// A body as it comes, in bulk memory, grown as needed. append() fails,
// keeping what it had, when the block cannot be had or `max` would pass.
class WebBody {
 public:
  WebBody() = default;
  ~WebBody();
  WebBody(const WebBody&) = delete;
  WebBody& operator=(const WebBody&) = delete;
  enum class Append : uint8_t { Ok, TooLarge, NoMemory };
  Append append(const uint8_t* data, size_t len, size_t max);
  // Room for exactly `len` bytes, the size set to it (for an inflate that
  // knows its output's size). False when the block cannot be had.
  bool resizeExact(size_t len);
  uint8_t* data() { return data_; }
  const uint8_t* data() const { return data_; }
  size_t size() const { return size_; }
  void clear();
  void swap(WebBody& other);

 private:
  uint8_t* data_ = nullptr;
  size_t size_ = 0, capacity_ = 0;
};

// Chunked transfer coding (RFC 9112, section 7.1), a piece at a time:
// sizes in hex with any extensions ignored, each chunk's data, and the
// trailers after the last, skipped.
class ChunkedDecoder {
 public:
  enum class Result : uint8_t { More, Done, Bad };
  // Decodes `len` bytes of `in`; each run of data is passed to `out`. Done
  // once the last chunk's trailers end, with `used` the bytes of `in` taken
  // (what follows is not the body's). Bad for a size that is not hex or too
  // large, or a chunk not followed by its line end.
  template <class Out>
  Result feed(const uint8_t* in, size_t len, size_t& used, Out&& out);

 private:
  enum class State : uint8_t { Size, Extension, SizeLf, Data, DataCr, DataLf, Trailer, TrailerLf, Done };
  State state_ = State::Size;
  uint64_t remaining_ = 0;
  int digits_ = 0;
  size_t lineBytes_ = 0;  // the current trailer line's
};

// gzip (RFC 1952), one member, into `out`: the header and its optional
// fields, the deflate data, then the CRC-32 and the size checked. Returns
// "none", or why not: "gzip" (not gzip, damaged, or a CRC or size that does
// not match), "too_large" (it says it holds more than `max`), "no_memory".
const char* gunzip(const uint8_t* in, size_t len, size_t max, WebBody& out);

// One connection to a server.
class WebConnection {
 public:
  virtual ~WebConnection() = default;
  // Sends all of `len` bytes. False when the connection failed.
  virtual bool write(const char* data, size_t len) = 0;
  // Up to `max` bytes: how many (more than 0), 0 when the server closed the
  // connection, -1 when nothing came within kWebReadTimeoutMs or the
  // connection failed.
  virtual int read(uint8_t* out, size_t max) = 0;
};

// How opening a connection went: each part's time, and why it failed.
struct WebOpen {
  // "none"; "dns" (the name did not resolve), "connect" (no TCP
  // connection), "tls" (the handshake failed: often the certificate).
  const char* reason = "none";
  uint32_t dnsMs = 0, tcpMs = 0, tlsMs = 0;
  int tlsError = 0;     // mbedTLS's code on the device, 0 for none
  uint32_t tlsFlags = 0;  // mbedTLS's certificate check flags (MBEDTLS_X509_BADCERT_...), 0 for none
};

// The device's clock as a fetch is asked for: seconds since 2000-01-01
// (ui/clock.h), or kNoClock while it is not known to be right, when the
// certificate check checks no dates (docs/web.md, "Certificates").
constexpr int64_t kNoClock = INT64_MIN;

class WebTransport {
 public:
  virtual ~WebTransport() = default;
  // Resolves the host, connects, and for https makes the TLS handshake,
  // the server's certificate checked against the root bundle
  // (root_bundle.h), its dates against `clockSeconds` (none when kNoClock)
  // and its name against the host. Null on failure, with `r.reason` saying
  // where.
  virtual std::unique_ptr<WebConnection> open(const Url& url, int64_t clockSeconds, WebOpen& r) = 0;
  virtual uint32_t nowMs() = 0;
};

struct WebFetchOptions {
  bool gzip = true;  // ask for gzip; false asks for identity
  size_t maxBytes = kWebMaxBodyBytes;
  int maxRedirects = kWebMaxRedirects;
  // Called with "web_connected" after each connection is made (the TLS
  // handshake's memory is still held) and "web_body" once the body is in.
  void (*heap)(const char* when) = nullptr;
  // One line a request, "ui: web hop ...", for the log. Null: none.
  void (*log)(const char* line) = nullptr;
  // Asked before each connection and each read: true stops the fetch,
  // with the reason "cancelled". Null: it runs to its end.
  bool (*stopped)() = nullptr;
  // For the certificates' dates (WebTransport::open).
  int64_t clockSeconds = kNoClock;
  // An API's token, sent as "Authorization: Bearer <token>" under the rules
  // above; empty: none. It must outlast the fetch.
  std::string_view bearer;
  // The Accept header's value; null: a web page's.
  const char* accept = nullptr;
};

struct WebFetchReport {
  bool ok = false;
  // "none"; "url"; "dns", "connect", "tls" (WebOpen); "send"; "timeout" (a
  // read, or the whole fetch past kWebTotalTimeoutMs); "closed" (the server
  // closed before the head or the body ended); "head" (not HTTP, or a head
  // past kWebMaxHeadBytes); "redirects" (more than the limit); "location"
  // (a redirect with no usable Location); "status" (the last response was
  // not 2xx); "chunked" (bad chunk framing); "encoding" (a Content-Encoding
  // not asked for); "gzip"; "too_large"; "no_memory"; "cancelled"
  // (WebFetchOptions::stopped said so); "auth" (a bearer token for an http
  // URL, or one holding a byte a header cannot carry).
  const char* reason = "none";
  int status = 0;     // the last response's
  int redirects = 0;  // followed
  std::string finalUrl;
  std::string contentType;  // the last response's, as sent
  const char* encoding = "identity";  // the body's as sent: "identity" or "gzip"
  bool chunked = false;
  // Summed over every connection the redirects made.
  uint32_t dnsMs = 0, tcpMs = 0, tlsMs = 0;
  uint32_t firstByteMs = 0;  // the last request: sent to its first byte back
  uint32_t bodyMs = 0;       // the last response: head in to body in
  uint32_t inflateMs = 0;
  uint32_t totalMs = 0;
  uint64_t wireBytes = 0;  // every byte read from the network, heads and framing included
  size_t sentBytes = 0;    // the body as sent (compressed, if it was)
  int tlsError = 0;
  uint32_t tlsFlags = 0;  // the last connection's (WebOpen)
  // With a bearer token: the hops it went with, and whether a redirect
  // dropped it.
  int authHops = 0;
  bool authDropped = false;
};

// Fetches `url` into `body` (cleared first). On failure `body` is empty.
WebFetchReport webFetch(WebTransport& transport, std::string_view url, const WebFetchOptions& options, WebBody& body);

// The request webFetch sends for `url`: GET, Host, User-Agent, Accept
// (`accept`, else a web page's), Accept-Encoding (gzip or identity),
// Authorization when `bearer` is not empty, Connection: close. The caller
// has checked the rules above.
std::string webRequest(const Url& url, bool gzip, std::string_view bearer = {}, const char* accept = nullptr);
// Whether `token` can go in a header as it is: 1 to 512 bytes of printable
// ASCII other than space.
bool bearerFits(std::string_view token);

// A file name for what `url` fetched, inside /pxos/web/: the host, path
// and query, every run of characters outside [A-Za-z0-9.-] one '-', cut to
// kWebFileStemMax with a hash of the whole URL after it when longer, then
// ".html" for HTML, ".txt" for other text, ".bin" for the rest. The same URL
// always gives the same name, so a later fetch of it replaces the file.
constexpr size_t kWebFileStemMax = 96;
std::string webFileName(std::string_view url, std::string_view contentType);

}  // namespace net

#include "web_fetch_chunked.h"
