// The device's connections for a web fetch (web_transport.h): the name
// looked up with Network.hostByName, then NetworkClient for http and
// NetworkClientSecure for https. For https the TCP connection is made first
// with the handshake held back (setPlainStart), then the handshake, so the
// log can say which of the two took the time. The server's
// certificate chain is checked against the root bundle (root_bundle.h) by
// this project's verify callback (root_bundle_mbedtls.h), set on the
// connection in place of the one ESP-IDF's esp_crt_bundle sets; the bundle
// still goes to esp_crt_bundle through setCACertBundle, whose stand-in root
// mbedTLS needs before it checks a chain at all. The name is checked against
// the host (mbedTLS's own check, given the host as the TLS server name).
//
// What the framework fixes (its prebuilt sdkconfig): TLS 1.2 only, mbedTLS's
// memory from internal RAM, 16 KB record buffers each way.

#include <Arduino.h>
#include <Network.h>
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include <mbedtls/ssl.h>

#include <memory>

#include "root_bundle.h"
#include "root_bundle_mbedtls.h"
#include "web_transport.h"

namespace net {

namespace {

// NetworkClientSecure, with the handshake made here so its error and the
// certificate check's flags are kept: startTLS() stops the connection on a
// failure, which frees both, and keeps no code.
class SecureClient : public NetworkClientSecure {
 public:
  // `clock`: the device's clock for the certificates' dates, or null for
  // none (verifyWithRootBundle); it must last until the handshake ends.
  bool handshake(const int64_t* clock, int& error, uint32_t& flags) {
    // The connection's own callback is used before the configuration's
    // (mbedtls_ssl_verify_certificate). A chain it leaves flagged fails the
    // handshake, since mbedTLS's client default is MBEDTLS_SSL_VERIFY_REQUIRED
    // and NetworkClientSecure keeps it with a bundle; flags left after a
    // handshake that passed anyway fail here too (ssl_starttls_handshake()
    // only logs them).
    mbedtls_ssl_set_verify(&sslclient->ssl_ctx, verifyWithRootBundle, const_cast<int64_t*>(clock));
    const int ret = ssl_starttls_handshake(sslclient.get());
    const uint32_t result = mbedtls_ssl_get_verify_result(&sslclient->ssl_ctx);
    if (ret < 0 || result != 0) {
      error = ret < 0 ? ret : MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
      flags = result;
      stop();
      return false;
    }
    // `clock` need not outlast the handshake: nothing checks a chain again.
    mbedtls_ssl_set_verify(&sslclient->ssl_ctx, verifyWithRootBundle, nullptr);
    _stillinPlainStart = false;
    return true;
  }
};

class DeviceConnection : public WebConnection {
 public:
  explicit DeviceConnection(bool tls) : tls_(tls) {}
  ~DeviceConnection() override { client().stop(); }

  NetworkClient& client() { return tls_ ? static_cast<NetworkClient&>(secure_) : plain_; }
  SecureClient& secure() { return secure_; }
  NetworkClient& plain() { return plain_; }

  bool write(const char* data, size_t len) override {
    size_t sent = 0;
    const uint32_t t0 = millis();
    while (sent < len) {
      const size_t n = client().write(reinterpret_cast<const uint8_t*>(data) + sent, len - sent);
      if (n == 0) {
        if (!client().connected() || millis() - t0 >= kWebReadTimeoutMs) return false;
        delay(2);
        continue;
      }
      sent += n;
    }
    return true;
  }

  int read(uint8_t* out, size_t max) override {
    const uint32_t t0 = millis();
    for (;;) {
      const int n = client().read(out, max);
      if (n > 0) return n;
      if (!client().connected()) {
        // What came before the close may still be buffered.
        const int last = client().read(out, max);
        return last > 0 ? last : 0;
      }
      if (millis() - t0 >= kWebReadTimeoutMs) return -1;
      delay(2);
    }
  }

 private:
  bool tls_;
  SecureClient secure_;
  NetworkClient plain_;
};

class DeviceTransport : public WebTransport {
 public:
  std::unique_ptr<WebConnection> open(const Url& url, int64_t clockSeconds, WebOpen& r) override {
    uint32_t t0 = millis();
    IPAddress ip;
    const bool found = Network.hostByName(url.host.c_str(), ip) == 1;
    r.dnsMs = millis() - t0;
    if (!found) {
      r.reason = "dns";
      return nullptr;
    }
    auto c = std::make_unique<DeviceConnection>(url.tls);
    t0 = millis();
    if (!url.tls) {
      const bool ok = c->plain().connect(ip, url.port, static_cast<int32_t>(kWebConnectTimeoutMs)) == 1;
      r.tcpMs = millis() - t0;
      if (!ok) {
        r.reason = "connect";
        return nullptr;
      }
      c->plain().setConnectionTimeout(kWebReadTimeoutMs);
      return c;
    }
    SecureClient& s = c->secure();
    s.setCACertBundle(kRootBundle, kRootBundleBytes);
    s.setConnectionTimeout(kWebConnectTimeoutMs);
    s.setHandshakeTimeout(kWebConnectTimeoutMs / 1000);
    s.setPlainStart();
    const bool connected = s.connect(ip, url.port, url.host.c_str(), nullptr, nullptr, nullptr) == 1;
    r.tcpMs = millis() - t0;
    if (!connected) {
      r.reason = "connect";
      return nullptr;
    }
    t0 = millis();
    const bool handshake = s.handshake(clockSeconds == kNoClock ? nullptr : &clockSeconds, r.tlsError, r.tlsFlags);
    r.tlsMs = millis() - t0;
    if (!handshake) {
      r.reason = "tls";
      return nullptr;
    }
    s.setConnectionTimeout(kWebReadTimeoutMs);
    return c;
  }

  uint32_t nowMs() override { return millis(); }
};

DeviceTransport transport;

}  // namespace

WebTransport& webTransport() { return transport; }

}  // namespace net
