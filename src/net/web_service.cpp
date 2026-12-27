#include "web_service.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../web/html_page.h"
#include "../web/web_pages.h"

namespace net {

void WebService::log(const char* fmt, ...) const {
  if (!fns_.log) return;
  char buf[400];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  fns_.log(buf);
}

namespace {
// The service whose fetch is running, for WebFetchOptions::stopped: one
// runs at a time.
std::atomic<const WebService*> running{nullptr};
bool runningStopped() {
  const WebService* s = running.load();
  return s && s->cancelled();
}
}  // namespace

bool WebService::start(const std::string& url, bool gzip, const char*& refused, bool keepRadio,
                       int64_t clockSeconds) {
  WebRequest r;
  r.url = url;
  r.gzip = gzip;
  r.keepRadio = keepRadio;
  r.clockSeconds = clockSeconds;
  return start(std::move(r), refused);
}

namespace {
void wipeText(std::string& s) {
  volatile char* p = s.data();
  for (size_t i = 0; i < s.size(); ++i) p[i] = '\0';
  s.clear();
}
}  // namespace

bool WebService::start(WebRequest&& request, const char*& refused) {
  if (busy()) {
    refused = "busy";
    wipeText(request.bearer);
    return false;
  }
  Url parsed;
  if (!parseUrl(request.url, parsed) || (!request.bearer.empty() && !parsed.tls)) {
    refused = "url";
    wipeText(request.bearer);
    return false;
  }
  // Copied, not moved: a moved short string may leave its bytes behind.
  wipeText(request_.bearer);
  request_.url = request.url;
  request_.gzip = request.gzip;
  request_.keepRadio = request.keepRadio;
  request_.clockSeconds = request.clockSeconds;
  request_.bearer = request.bearer;
  request_.accept = request.accept;
  request_.toMemory = request.toMemory;
  request_.saveAs = request.saveAs;
  request_.pageUrl = request.pageUrl;
  request_.shape = request.shape;
  wipeText(request.bearer);
  body_.clear();
  hasBody_ = false;
  cancel_ = false;
  state_ = State::Waiting;
  return true;
}

bool WebService::takeBody(WebBody& out) {
  if (busy() || !hasBody_) return false;
  out.clear();
  out.swap(body_);
  hasBody_ = false;
  return true;
}

bool WebService::work() {
  State waiting = State::Waiting;
  if (!state_.compare_exchange_strong(waiting, State::Running)) return false;
  auto now = [this]() { return fns_.nowMs ? fns_.nowMs() : 0u; };
  auto heap = [this](const char* when) {
    if (fns_.heap) fns_.heap(when);
  };
  const uint32_t t0 = now();
  Done d;
  const WebRequest& q = request_;
  Url url;
  parseUrl(q.url, url);  // start() checked it
  // " auth=1" only on an authorized fetch: the token itself, never.
  log("ui: web fetch start host=%s tls=%d encoding=%s dates=%s%s", url.authority().c_str(), url.tls ? 1 : 0,
      q.gzip ? "gzip" : "identity", q.clockSeconds == kNoClock ? "unchecked" : "checked",
      q.bearer.empty() ? "" : " auth=1");
  heap("web_before");

  // The radio: joined here if it is off, and off again after.
  bool radioOk = fns_.isOn && fns_.isOn();
  uint32_t joinMs = 0;
  running = this;
  if (!radioOk) {
    const Credentials c = fns_.credentials ? fns_.credentials() : Credentials{};
    step_ = Step::Joining;
    if (!c.set()) {
      d.reason = "no_network";
    } else if (cancel_) {
      d.reason = "cancelled";
    } else if (fns_.join) {
      const uint32_t j0 = now();
      d.join = fns_.join(c);
      joinMs = now() - j0;
      d.joined = true;
      log("ui: wifi join ok=%d reason=%s radio_ms=%lu joined_ms=%lu address_ms=%lu rssi=%d disconnect_reason=%d",
          d.join.ok ? 1 : 0, d.join.reason, static_cast<unsigned long>(d.join.radioMs),
          static_cast<unsigned long>(d.join.joinedMs), static_cast<unsigned long>(d.join.addressMs), d.join.rssi,
          d.join.disconnectReason);
      radioOk = d.join.ok;
      if (radioOk) {
        heap("web_joined");
      } else {
        d.reason = cancel_ ? "cancelled" : "join";
      }
    }
  }

  if (radioOk) {
    step_ = Step::Loading;
    WebFetchOptions o;
    o.gzip = q.gzip;
    o.heap = fns_.heap;
    o.log = fns_.log;
    o.stopped = runningStopped;
    o.clockSeconds = q.clockSeconds;
    o.bearer = q.bearer;
    o.accept = q.accept;
    WebBody body;
    d.fetch = webFetch(transport_, q.url, o, body);
    if (!d.fetch.ok) {
      d.reason = d.fetch.reason;
    } else if (q.toMemory) {
      // For the main loop to take (takeBody()), before the service is idle.
      d.ok = true;
      body_.swap(body);
      hasBody_ = true;
    } else {
      const std::string name = !q.saveAs.empty() ? q.saveAs : webFileName(q.url, d.fetch.contentType);
      web::PageMeta meta;
      meta.url = !q.pageUrl.empty() ? q.pageUrl : q.url;
      meta.finalUrl = !q.pageUrl.empty() ? q.pageUrl : d.fetch.finalUrl;
      meta.contentType = d.fetch.contentType;
      size_t start = 0, len = body.size();
      const char* why = "none";
      if (q.shape) {
        const uint32_t s0 = now();
        why = q.shape(body, start, len, meta.title);
        meta.contentType = "text/html; charset=utf-8";
        log("ui: web shape ok=%d reason=%s bytes=%lu ms=%lu", std::strcmp(why, "none") == 0 ? 1 : 0, why,
            static_cast<unsigned long>(len), static_cast<unsigned long>(now() - s0));
      } else if (name.size() > 5 && name.compare(name.size() - 5, 5, ".html") == 0) {
        meta.title = web::pageTitle(std::string_view(reinterpret_cast<const char*>(body.data()), body.size()),
                                    d.fetch.contentType);
      }
      meta.bytes = len;
      if (std::strcmp(why, "none") == 0)
        why = fns_.save ? fns_.save(name, body.data() + start, len, web::metaText(meta)) : "card_write";
      if (std::strcmp(why, "none") == 0) {
        d.ok = true;
        d.file = std::string(kWebFolder) + "/" + name;
        d.written = len;
      } else {
        d.reason = why;
        if (std::strcmp(why, "card_write") == 0) cardFailed_ = true;
      }
    }
  }
  running = nullptr;
  wipeText(request_.bearer);
  // After any join of its own, the join failed or not: a failed join can
  // leave the driver up with no link. The Browser keeps a radio that joined.
  d.radioKept = d.joined && d.join.ok && q.keepRadio;
  if (d.joined && !d.radioKept && fns_.off) {
    const uint32_t o0 = now();
    fns_.off();
    log("ui: wifi off ms=%lu", static_cast<unsigned long>(now() - o0));
  }
  heap("web_after");
  const WebFetchReport& f = d.fetch;
  log("ui: web fetch done ok=%d reason=%s status=%d redirects=%d encoding=%s chunked=%d join_ms=%lu dns_ms=%lu "
      "tcp_ms=%lu tls_ms=%lu first_byte_ms=%lu body_ms=%lu inflate_ms=%lu wire_bytes=%llu sent_bytes=%lu "
      "written=%lu tls_error=%d file=%s ms=%lu",
      d.ok ? 1 : 0, d.reason, f.status, f.redirects, f.encoding, f.chunked ? 1 : 0, static_cast<unsigned long>(joinMs),
      static_cast<unsigned long>(f.dnsMs), static_cast<unsigned long>(f.tcpMs), static_cast<unsigned long>(f.tlsMs),
      static_cast<unsigned long>(f.firstByteMs), static_cast<unsigned long>(f.bodyMs),
      static_cast<unsigned long>(f.inflateMs), static_cast<unsigned long long>(f.wireBytes),
      static_cast<unsigned long>(f.sentBytes), static_cast<unsigned long>(d.written), f.tlsError,
      !d.file.empty() ? d.file.c_str() : hasBody_ ? "memory" : "none", static_cast<unsigned long>(now() - t0));
  last_ = std::move(d);
  step_ = Step::Idle;
  cancel_ = false;
  state_ = State::Idle;
  return true;
}

}  // namespace net
