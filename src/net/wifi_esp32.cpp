// The device's radio (net/wifi.h) and its sync link (store/sync.h): Wi-Fi
// in station mode and one TCP connection, on the main loop, through
// Arduino-ESP32's WiFi. Only the organizer's build has it.
//
// WiFi.persistent(false): the driver keeps no copy of the network or its
// password in its own NVS; the organizer's NVS keys are the only copy.

#include <WiFi.h>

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

}  // namespace net

namespace store {

namespace {

// One TCP connection to the desktop. Reads wait at most
// net::kReadTimeoutMs, so a desktop that stops answering ends the session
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
        if (millis() - t0 > net::kReadTimeoutMs) return false;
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
      if (millis() - t0 > net::kReadTimeoutMs) return -1;
      delay(2);
    }
  }
  void close() { client_.stop(); }

 private:
  WiFiClient client_;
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
