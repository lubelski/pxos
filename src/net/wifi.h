// The radio, for a sync session or a probe, and nothing else (docs/sync.md,
// "Over Wi-Fi"). Plain declarations: the device's are in wifi_esp32.cpp
// (Arduino-ESP32's WiFi), the simulator's a model in sim/wifi_model.cpp.
//
// The radio is off unless a probe or a session has it on: radioJoin()
// turns it on and joins, radioOff() turns it off, and every caller turns
// it off again on every path, a failed join included.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace net {

// The network to join, kept in NVS (src/main.cpp). The password is never
// printed, logged or echoed.
struct Credentials {
  std::string network;
  std::string password;
  bool set() const { return !network.empty(); }
};

// How long each part may take.
constexpr uint32_t kJoinTimeoutMs = 20000;     // radio on to an address
constexpr uint32_t kConnectTimeoutMs = 5000;   // the TCP connection to the desktop
constexpr uint32_t kReadTimeoutMs = 10000;     // any one read in a session

struct JoinReport {
  bool ok = false;
  // "none"; "no_credentials"; "radio" (the radio did not start);
  // "timeout" (no address in kJoinTimeoutMs); "refused" (the access point
  // turned the device away: a wrong password, usually).
  const char* reason = "none";
  uint32_t radioMs = 0;    // the radio on, in station mode
  uint32_t joinedMs = 0;   // from then to joined (associated), 0 if never
  uint32_t addressMs = 0;  // from then to an address, 0 if never
  int rssi = 0;            // dBm once joined
  int disconnectReason = 0;  // the driver's last disconnect reason, if any
};

// Turns the radio on and joins `c`, waiting at most kJoinTimeoutMs. On
// failure the radio is off again.
JoinReport radioJoin(const Credentials& c);

// A network in range: its name, its signal in dBm, and whether it asks
// for a password. A network that does not announce its name is not listed.
struct ScanResult {
  std::string network;
  int rssi = 0;
  bool secured = false;
};
// Turns the radio on, lists the networks in range, and turns it off again.
// `ok` false when the radio did not start or the scan failed.
std::vector<ScanResult> radioScan(bool& ok);
// How long the last radioScan() or radioJoin() took, in ms: the real time
// on the device, the model's on the simulator's virtual clock.
uint32_t radioLastMs();
void radioOff();
bool radioIsOn();

// Called every few milliseconds while the radio waits on the main loop (a
// join, the lookup of a Mac, a connection, a read): the Sync app reads its
// Stop button there, so a tap is seen while a session waits. True ends the
// wait as a failure ("stopped"). Null: nothing is called.
using WaitHook = bool (*)();
void setWaitHook(WaitHook hook);
// True when the hook says stop (and the hook was set).
bool waitStopped();

// PxOS Sync on a Mac, found on the network joined (DNS-SD over mDNS, the
// service kSyncService): its name as the Mac shows it ("Placeholder Mac"),
// the address to connect to, and the port.
constexpr const char* kSyncService = "_pxos-sync";
constexpr const char* kSyncProto = "_tcp";
constexpr uint32_t kFindMacsMs = 3000;  // how long the lookup listens for answers
struct FoundMac {
  std::string name;
  std::string host;  // a numeric IPv4 address
  uint16_t port = 0;
};
// With the radio joined: every Mac that answers within kFindMacsMs, each
// once, in the order they answered. `ok` false when the lookup could not
// run; `stopped` true when the wait hook ended it.
std::vector<FoundMac> findMacs(bool& ok, bool& stopped);

}  // namespace net
