// Host tests for Preferences > Wi-Fi's radio service (src/net/wifi_service.h)
// and its words (src/ui/wifi.h): a scan and a join run as the worker runs
// them, shown for as long as they take, a network remembered only once a
// join works, rejoin and forget, and the password never in what is logged.
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/net/wifi_service.h"

using namespace net;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

std::vector<std::string> lines;
void collect(const char* l) { lines.push_back(l); }
bool loggedAny(const char* needle) {
  for (const std::string& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

// A radio in range of two placeholder networks.
Credentials lastJoin;
int offs = 0;
uint32_t lastMs = 0;
std::vector<ScanResult> fakeScan(bool& ok) {
  ok = true;
  lastMs = 2000;
  return {{"Corner Cafe", -71, false}, {"Placeholder Net", -48, true}, {"Placeholder Net", -60, true}, {"", -40, true}};
}
JoinReport fakeJoin(const Credentials& c) {
  lastJoin = c;
  lastMs = 1500;
  JoinReport r;
  if (c.network == "Placeholder Net" && c.password == "secret") {
    r.ok = true;
    r.rssi = -48;
  } else if (c.network == "Placeholder Net") {
    r.reason = "refused";
    r.disconnectReason = 15;
  } else {
    r.reason = "timeout";
    r.disconnectReason = 201;
  }
  return r;
}
void fakeOff() { ++offs; }
uint32_t fakeLastMs() { return lastMs; }

class MemoryStore : public CredentialStore {
 public:
  Credentials load() override { return c; }
  bool save(const Credentials& n) override {
    c = n;
    ++saves;
    return true;
  }
  void clear() override { c = {}; }
  bool enabled() override { return on; }
  void setEnabled(bool v) override { on = v; }
  Credentials c;
  bool on = false;
  int saves = 0;
};

void test_scan_and_join() {
  MemoryStore store;
  WifiService w({fakeScan, fakeJoin, fakeOff, fakeLastMs}, store, collect);
  w.load();
  CHECK(!w.enabled() && w.network().empty() && !w.busy());
  w.setEnabled(true);
  CHECK(store.on);
  w.scan();
  w.scan();  // one scan waiting is enough
  CHECK(w.state().job == ui::WifiState::Job::Scanning && w.busy());
  CHECK(!w.service(0));  // seen started at 0
  CHECK(w.work());
  CHECK(!w.work());          // nothing else waiting
  CHECK(!w.service(1999));   // shown for as long as it took
  CHECK(w.service(2000));
  const ui::WifiState& st = w.state();
  CHECK(st.job == ui::WifiState::Job::None && st.scanned && !st.scanFailed);
  // Strongest first, each name once, the unnamed left out.
  CHECK(st.networks.size() == 2 && st.networks[0].name == "Placeholder Net" && st.networks[0].rssi == -48);
  CHECK(st.networks[1].name == "Corner Cafe" && !st.networks[1].secured);

  // A wrong password: nothing remembered, a sentence, the radio off.
  lines.clear();
  w.join("Placeholder Net", "wrong-one");
  CHECK(w.state().job == ui::WifiState::Job::Joining && w.state().joiningName == "Placeholder Net");
  w.service(10000);
  w.work();
  CHECK(offs == 1);
  CHECK(w.service(11500));
  CHECK(w.state().joined == ui::WifiState::Joined::Failed);
  CHECK(w.state().failure == "Wrong password. Choose the network to try again.");
  CHECK(w.network().empty() && store.saves == 0);
  // The right one: remembered, password and all.
  w.join("Placeholder Net", "secret");
  w.service(20000);
  w.work();
  CHECK(w.service(21500));
  CHECK(w.state().joined == ui::WifiState::Joined::Ok && w.state().joinedRssi == -48);
  CHECK(w.network() == "Placeholder Net" && store.c.password == "secret" && w.credentials().password == "secret");
  // Neither password, nor the network's name, ever logged.
  CHECK(!loggedAny("secret") && !loggedAny("wrong-one") && !loggedAny("Placeholder"));
  // Rejoin uses what was saved.
  lastJoin = {};
  w.rejoin();
  w.service(30000);
  w.work();
  w.service(31500);
  CHECK(lastJoin.network == "Placeholder Net" && lastJoin.password == "secret");
  // Forget.
  w.forget();
  CHECK(w.network().empty() && !store.c.set() && w.state().joined == ui::WifiState::Joined::None);
}

void test_queued() {
  MemoryStore store;
  WifiService w({fakeScan, fakeJoin, fakeOff, fakeLastMs}, store);
  w.load();
  // A join asked for during a scan waits its turn, and then runs.
  w.scan();
  w.join("Elsewhere", "");
  CHECK(w.state().job == ui::WifiState::Job::Scanning);
  w.service(0);
  w.work();
  CHECK(w.service(2000));
  CHECK(w.state().job == ui::WifiState::Job::Joining);
  w.service(2000);
  w.work();
  CHECK(w.service(3500));
  CHECK(w.state().failure == "Not found. It is out of range, or its name is not right.");
  CHECK(!w.busy());
}

void test_words() {
  CHECK(ui::signalBars(-40) == 4 && ui::signalBars(-60) == 3 && ui::signalBars(-70) == 2 && ui::signalBars(-90) == 1);
  CHECK(std::string(ui::signalWord(-48)) == "excellent" && std::string(ui::signalWord(-90)) == "weak");
  CHECK(ui::joinFailureText("refused", 202) == "Wrong password. Choose the network to try again.");
  CHECK(ui::joinFailureText("timeout", 201) == "Not found. It is out of range, or its name is not right.");
  CHECK(ui::joinFailureText("timeout", 0) == "Out of range: the network did not answer in time.");
  CHECK(ui::joinFailureText("radio", 0) == "The radio did not start. Try again.");
}

}  // namespace

// While another user has the radio (a web fetch), a scan waits, shown as
// waiting, and runs once the radio is free.
bool radioHeld = false;
bool held() { return radioHeld; }
void test_hold() {
  MemoryStore store;
  WifiService w({fakeScan, fakeJoin, fakeOff, fakeLastMs}, store, collect);
  w.setHold(held);
  radioHeld = true;
  w.scan();
  CHECK(w.busy() && w.state().job == ui::WifiState::Job::Scanning);
  CHECK(!w.work() && !w.work());
  CHECK(!w.service(5000) && w.busy());
  radioHeld = false;
  CHECK(w.work());
  CHECK(w.service(10000) && w.state().scanned && !w.busy());
}

int main() {
  test_scan_and_join();
  test_queued();
  test_words();
  test_hold();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
