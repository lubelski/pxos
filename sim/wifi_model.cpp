// The simulator's radio (net/wifi.h): no radio, a model of one. With
// --wifi joins (the default) a join works whatever the credentials, even
// none, since the sync link is a socket on this computer that needs no
// network; its times are made up (radio 40 ms, joined 900 ms, address
// 1,200 ms, on the virtual clock) and its signal -55 dBm. With --wifi
// no-network it finds nothing and times out after net::kJoinTimeoutMs.
// The runner exits 6 at QUIT if the firmware left the radio on.

#include "net/wifi.h"
#include "sim_host.h"

namespace net {

namespace {
bool on = false;
}

bool radioIsOn() { return on; }

void radioOff() { on = false; }

JoinReport radioJoin(const Credentials& c) {
  (void)c;
  JoinReport r;
  on = true;
  sim::advance(40);
  r.radioMs = 40;
  if (sim::wifi() == sim::WifiModel::NoNetwork) {
    sim::advance(kJoinTimeoutMs);
    r.reason = "timeout";
    r.disconnectReason = 201;  // the driver's "no access point found"
    on = false;
    return r;
  }
  sim::advance(1200);
  r.joinedMs = 900;
  r.addressMs = 1200;
  r.rssi = -55;
  r.ok = true;
  return r;
}

}  // namespace net
