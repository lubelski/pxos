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
  if (busy()) {
    refused = "busy";
    return false;
  }
  Url parsed;
  if (!parseUrl(url, parsed)) {
    refused = "url";
    return false;
  }
  url_ = url;
  gzip_ = gzip;
  keepRadio_ = keepRadio;
  clockSeconds_ = clockSeconds;
  cancel_ = false;
  state_ = State::Waiting;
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
  Url url;
  parseUrl(url_, url);  // start() checked it
  log("ui: web fetch start host=%s tls=%d encoding=%s dates=%s", url.authority().c_str(), url.tls ? 1 : 0,
      gzip_ ? "gzip" : "identity", clockSeconds_ == kNoClock ? "unchecked" : "checked");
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
    o.gzip = gzip_;
    o.heap = fns_.heap;
    o.log = fns_.log;
    o.stopped = runningStopped;
    o.clockSeconds = clockSeconds_;
    WebBody body;
    d.fetch = webFetch(transport_, url_, o, body);
    if (!d.fetch.ok) {
      d.reason = d.fetch.reason;
    } else {
      const std::string name = webFileName(url_, d.fetch.contentType);
      web::PageMeta meta;
      meta.url = url_;
      meta.finalUrl = d.fetch.finalUrl;
      meta.contentType = d.fetch.contentType;
      meta.bytes = body.size();
      if (name.size() > 5 && name.compare(name.size() - 5, 5, ".html") == 0)
        meta.title = web::pageTitle(std::string_view(reinterpret_cast<const char*>(body.data()), body.size()),
                                    d.fetch.contentType);
      const char* why = fns_.save ? fns_.save(name, body.data(), body.size(), web::metaText(meta)) : "card_write";
      if (std::strcmp(why, "none") == 0) {
        d.ok = true;
        d.file = std::string(kWebFolder) + "/" + name;
        d.written = body.size();
      } else {
        d.reason = why;
        if (std::strcmp(why, "card_write") == 0) cardFailed_ = true;
      }
    }
  }
  running = nullptr;
  // After any join of its own, the join failed or not: a failed join can
  // leave the driver up with no link. The Browser keeps a radio that joined.
  d.radioKept = d.joined && d.join.ok && keepRadio_;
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
      d.file.empty() ? "none" : d.file.c_str(), static_cast<unsigned long>(now() - t0));
  last_ = std::move(d);
  step_ = Step::Idle;
  cancel_ = false;
  state_ = State::Idle;
  return true;
}

}  // namespace net
