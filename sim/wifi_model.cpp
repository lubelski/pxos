// The simulator's radio (net/wifi.h): no radio, a model of one, on the
// simulator's virtual clock.
//
// With --wifi joins (the default) these networks are in range, all
// placeholders:
//   Placeholder Net   -48 dBm, password "secret"
//   Corner Cafe       -71 dBm, open
//   Upstairs          -84 dBm, password "upstairs"
// and one that does not announce its name, Back Office, password
// "office": a scan leaves it out, and a join by name finds it.
// A join with no network named (the sync tests, which set none) works, since
// the sync link is a socket on this computer. A wrong password is refused
// (disconnect reason 15), an unknown name not found (201).
// With --wifi no-network nothing is in range: a scan finds none and a join
// times out after net::kJoinTimeoutMs.
//
// A scan takes 2,400 ms and a join 1,240 ms. radioJoin() moves the clock on
// itself, as the sync command's blocking join takes that long; radioScan()
// does not, and reports its time (radioLastMs) for the Wi-Fi panel's
// service to show "Scanning…" that long. The runner exits 6 at QUIT if the
// firmware left the radio on.

#include <algorithm>
#include <cstring>

#include "net/wifi.h"
#include "sim_host.h"

namespace net {

namespace {
bool on = false;
uint32_t lastMs = 0;

struct ModelNetwork {
  const char* name;
  int rssi;
  const char* password;  // "" for open
  bool announced;
};
constexpr ModelNetwork kNetworks[] = {
    {"Placeholder Net", -48, "secret", true},
    {"Corner Cafe", -71, "", true},
    {"Upstairs", -84, "upstairs", true},
    {"Back Office", -60, "office", false},
};
}  // namespace

bool radioIsOn() { return on; }

namespace {
WaitHook waitHook = nullptr;
}

void setWaitHook(WaitHook hook) { waitHook = hook; }

bool waitStopped() { return waitHook && waitHook(); }

namespace {
// The model's wait of `ms` on the virtual clock: in 20 ms ticks while a
// wait hook is set, as the device polls, so a tap meanwhile is read. True
// when the hook said stop.
bool modelWait(uint32_t ms) {
  if (!waitHook) {
    sim::advance(ms);
    return false;
  }
  for (uint32_t waited = 0; waited < ms; waited += 20) {
    sim::advance(std::min<uint32_t>(20, ms - waited));
    if (waitStopped()) return true;
  }
  return false;
}
}  // namespace

// The lookup listens for its whole time, as the device's does, and finds
// the Macs --mac names, when a network is in range.
std::vector<FoundMac> findMacs(bool& ok, bool& stopped) {
  ok = on;
  stopped = false;
  std::vector<FoundMac> out;
  if (!on) return out;
  lastMs = kFindMacsMs;
  if (modelWait(kFindMacsMs)) {
    stopped = true;
    return out;
  }
  if (sim::wifi() == sim::WifiModel::NoNetwork) return out;
  for (const sim::ModelMac& m : sim::macs()) out.push_back({m.name, m.host, m.port});
  return out;
}

void radioOff() { on = false; }

uint32_t radioLastMs() { return lastMs; }

std::vector<ScanResult> radioScan(bool& ok) {
  ok = true;
  lastMs = 2400;
  std::vector<ScanResult> out;
  if (sim::wifi() == sim::WifiModel::NoNetwork) return out;
  for (const ModelNetwork& n : kNetworks)
    if (n.announced) out.push_back({n.name, n.rssi, n.password[0] != 0});
  return out;
}

JoinReport radioJoin(const Credentials& c) {
  JoinReport r;
  on = true;
  sim::advance(40);
  r.radioMs = 40;
  const ModelNetwork* found = nullptr;
  for (const ModelNetwork& n : kNetworks)
    if (c.network == n.name) found = &n;
  if (sim::wifi() == sim::WifiModel::NoNetwork || (!c.network.empty() && !found)) {
    sim::advance(kJoinTimeoutMs);
    lastMs = 40 + kJoinTimeoutMs;
    r.reason = "timeout";
    r.disconnectReason = 201;  // the driver's "no access point found"
    on = false;
    return r;
  }
  if (found && c.password != found->password) {
    sim::advance(3000);
    lastMs = 3040;
    r.reason = "refused";
    r.disconnectReason = 15;  // the four-way handshake timed out: the password
    on = false;
    return r;
  }
  lastMs = 1240;
  if (modelWait(1200)) {
    r.reason = "stopped";
    on = false;
    return r;
  }
  r.joinedMs = 900;
  r.addressMs = 1200;
  r.rssi = found ? found->rssi : -55;
  r.ok = true;
  return r;
}

}  // namespace net
