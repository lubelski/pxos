// The device's radio (net/wifi.h) and its sync link (store/sync.h): Wi-Fi
// in station mode and one TCP connection, on the main loop, through
// Arduino-ESP32's WiFi. Only the organizer's build has it.
//
// WiFi.persistent(false): the driver keeps no copy of the network or its
// password in its own NVS; the organizer's NVS keys are the only copy.

#include <WiFi.h>
#include <mdns.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../store/sync.h"
#include "wifi.h"

namespace net {

namespace {

volatile uint32_t joinedAt = 0;
volatile uint32_t addressAt = 0;
volatile int lastDisconnect = 0;
bool on = false;
bool handlerAdded = false;
uint32_t lastMs = 0;
WaitHook waitHook = nullptr;

void onEvent(arduino_event_id_t event, arduino_event_info_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      joinedAt = millis();
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      addressAt = millis();
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      lastDisconnect = info.wifi_sta_disconnected.reason;
      break;
    default:
      break;
  }
}

}  // namespace

bool radioIsOn() { return on; }

void setWaitHook(WaitHook hook) { waitHook = hook; }

bool waitStopped() { return waitHook && waitHook(); }

void radioOff() {
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  on = false;
}

uint32_t radioLastMs() { return lastMs; }

std::vector<ScanResult> radioScan(bool& ok) {
  const uint32_t t0 = millis();
  std::vector<ScanResult> out;
  ok = false;
  WiFi.persistent(false);
  on = true;
  if (WiFi.mode(WIFI_STA)) {
    // Blocking, with each channel's default dwell: a few seconds. Networks
    // that do not announce their names are left out.
    const int n = WiFi.scanNetworks(false, false);
    ok = n >= 0;
    for (int i = 0; i < n; ++i)
      out.push_back({WiFi.SSID(i).c_str(), WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
    WiFi.scanDelete();
  }
  radioOff();
  lastMs = millis() - t0;
  return out;
}

static JoinReport joinNow(const Credentials& c);

JoinReport radioJoin(const Credentials& c) {
  const uint32_t t0 = millis();
  const JoinReport r = joinNow(c);
  lastMs = millis() - t0;
  return r;
}

static JoinReport joinNow(const Credentials& c) {
  JoinReport r;
  if (!c.set()) {
    r.reason = "no_credentials";
    return r;
  }
  if (!handlerAdded) {
    WiFi.onEvent(onEvent);
    handlerAdded = true;
  }
  joinedAt = addressAt = 0;
  lastDisconnect = 0;
  WiFi.persistent(false);
  const uint32_t t0 = millis();
  on = true;
  if (!WiFi.mode(WIFI_STA)) {
    r.reason = "radio";
    radioOff();
    return r;
  }
  WiFi.setAutoReconnect(false);
  const uint32_t t1 = millis();
  r.radioMs = t1 - t0;
  WiFi.begin(c.network.c_str(), c.password.c_str());
  while (addressAt == 0 && millis() - t1 < kJoinTimeoutMs) {
    // A disconnect before joining is the access point saying no; give it a
    // moment in case the driver retries, then stop.
    if (lastDisconnect != 0 && joinedAt == 0 && millis() - t1 > 3000) break;
    if (waitStopped()) {
      r.reason = "stopped";
      radioOff();
      return r;
    }
    delay(10);
  }
  if (joinedAt) r.joinedMs = joinedAt - t1;
  r.disconnectReason = lastDisconnect;
  if (addressAt == 0) {
    r.reason = lastDisconnect != 0 && joinedAt == 0 ? "refused" : "timeout";
    radioOff();
    return r;
  }
  r.addressMs = addressAt - t1;
  r.rssi = WiFi.RSSI();
  r.ok = true;
  return r;
}

std::vector<FoundMac> findMacs(bool& ok, bool& stopped) {
  std::vector<FoundMac> out;
  ok = false;
  stopped = false;
  if (!on || mdns_init() != ESP_OK) return out;
  // One PTR query for the service, listened to for kFindMacsMs; Bonjour
  // answers with the SRV, TXT and address records alongside, so one
  // query is enough. Polled, so the Sync app's Stop is read meanwhile.
  mdns_search_once_t* search =
      mdns_query_async_new(nullptr, kSyncService, kSyncProto, MDNS_TYPE_PTR, kFindMacsMs, 8, nullptr);
  if (!search) {
    mdns_free();
    return out;
  }
  mdns_result_t* results = nullptr;
  while (!mdns_query_async_get_results(search, 20, &results, nullptr)) {
    if (waitStopped()) {
      stopped = true;
      break;
    }
  }
  if (!stopped) {
    ok = true;
    for (mdns_result_t* r = results; r; r = r->next) {
      if (!r->instance_name || r->port == 0) continue;
      std::string host;
      for (mdns_ip_addr_t* a = r->addr; a && host.empty(); a = a->next) {
        if (a->addr.type != ESP_IPADDR_TYPE_V4) continue;
        char b[16];
        std::snprintf(b, sizeof(b), IPSTR, IP2STR(&a->addr.u_addr.ip4));
        host = b;
      }
      if (host.empty() && r->hostname) {
        // No address alongside: ask for the host's own.
        esp_ip4_addr_t a{};
        if (mdns_query_a(r->hostname, 1000, &a) == ESP_OK) {
          char b[16];
          std::snprintf(b, sizeof(b), IPSTR, IP2STR(&a));
          host = b;
        }
      }
      if (host.empty()) continue;
      bool seen = false;
      for (const FoundMac& m : out) seen = seen || m.name == r->instance_name;
      if (!seen) out.push_back({r->instance_name, host, r->port});
    }
  }
  if (results) mdns_query_results_free(results);
  // A search is deleted only once it has finished.
  while (mdns_query_async_delete(search) == ESP_ERR_INVALID_STATE) delay(10);
  mdns_free();
  return out;
}

}  // namespace net

namespace store {

namespace {

// One TCP connection to the desktop. Reads wait at most
// net::kReadTimeoutMs (or what setReadTimeoutMs() says, while a person
// types a pairing code), so a desktop that stops answering ends the session
// as a cut-off one would.
class WifiLink : public SyncLink {
 public:
  bool connect(const char* host, uint16_t port) {
    return client_.connect(host, port, static_cast<int32_t>(net::kConnectTimeoutMs)) == 1;
  }
  bool send(const uint8_t* data, size_t len) override {
    const uint32_t t0 = millis();
    while (len > 0) {
      if (!client_.connected()) return false;
      const size_t n = client_.write(data, len);
      if (n == 0) {
        if (millis() - t0 > net::kReadTimeoutMs || net::waitStopped()) return false;
        delay(2);
        continue;
      }
      data += n;
      len -= n;
    }
    return true;
  }
  int receive(uint8_t* buf, size_t max) override {
    const uint32_t t0 = millis();
    for (;;) {
      const int avail = client_.available();
      if (avail > 0) {
        const int n = client_.read(buf, max < static_cast<size_t>(avail) ? max : static_cast<size_t>(avail));
        return n < 0 ? -1 : n;
      }
      if (!client_.connected()) return 0;
      if (millis() - t0 > timeoutMs_ || net::waitStopped()) return -1;
      delay(2);
    }
  }
  void setReadTimeoutMs(uint32_t ms) override { timeoutMs_ = ms ? ms : net::kReadTimeoutMs; }
  void close() { client_.stop(); }

 private:
  WiFiClient client_;
  uint32_t timeoutMs_ = net::kReadTimeoutMs;
};

}  // namespace

// The radio must be joined first (net::radioJoin).
SyncLink* openSyncLink(const char* address) {
  if (!address || !net::radioIsOn()) return nullptr;
  const char* colon = std::strrchr(address, ':');
  if (!colon) return nullptr;
  const std::string host(address, static_cast<size_t>(colon - address));
  const long port = std::strtol(colon + 1, nullptr, 10);
  if (host.empty() || port <= 0 || port > 65535) return nullptr;
  auto* link = new WifiLink();
  if (!link->connect(host.c_str(), static_cast<uint16_t>(port))) {
    delete link;
    return nullptr;
  }
  return link;
}

void closeSyncLink(SyncLink* link) {
  auto* w = static_cast<WifiLink*>(link);
  if (w) w->close();
  delete w;
}

}  // namespace store
