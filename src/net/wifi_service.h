// The radio's work for Preferences > Wi-Fi (ui/wifi.h): a scan or a join at
// a time, run off the main loop, and the network remembered. Pure C++: the
// radio and the place the network is kept come in as functions and an
// interface, so the host tests run it with fakes.
//
// Who runs what: the main loop asks (scan(), join(), forget()) and calls
// service() each pass, which publishes a finished job; work() runs the
// waiting job, blocking for its seconds. On the device work() runs on a
// FreeRTOS task of its own (src/main.cpp), so the screen answers taps while
// the radio works; in the simulator the main loop calls it between frames.
// A finished job is published only once its time has passed on the clock
// service() is given (the model's, in the simulator), so "Scanning…" shows
// for as long as a scan takes.
//
// The password is kept only in the CredentialStore (NVS on the device),
// never logged, never in the state the screen reads, and never in the
// settings that snapshots copy to the card.
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "../ui/wifi.h"
#include "wifi.h"

namespace net {

// Where the network is kept: NVS on the device, memory in the tests.
class CredentialStore {
 public:
  virtual ~CredentialStore() = default;
  virtual Credentials load() = 0;
  virtual bool save(const Credentials& c) = 0;
  virtual void clear() = 0;
  // Preferences > Wi-Fi's switch. A store with a network and no switch
  // saved yet is on.
  virtual bool enabled() = 0;
  virtual void setEnabled(bool on) = 0;
};

struct RadioFns {
  std::vector<ScanResult> (*scan)(bool& ok) = nullptr;
  JoinReport (*join)(const Credentials& c) = nullptr;
  void (*off)() = nullptr;
  uint32_t (*lastMs)() = nullptr;  // how long the last scan or join took
};

using LogFn = void (*)(const char* line);

class WifiService : public ui::Wifi {
 public:
  WifiService(RadioFns radio, CredentialStore& store, LogFn log = nullptr);

  // ui::Wifi, from the main loop.
  bool enabled() const override { return enabled_; }
  void setEnabled(bool on) override;
  std::string network() const override { return network_; }
  void scan() override;
  void join(const std::string& name, const std::string& password) override;
  void rejoin() override;
  void forget() override;
  const ui::WifiState& state() const override { return state_; }

  // Reads the store: the network and the switch. Call once at boot.
  void load();
  // The main loop: publishes a finished job once `nowMs` has passed its
  // end. True when the state changed.
  bool service(uint32_t nowMs);
  // The worker: runs the waiting job, if any. True when it ran one.
  bool work();
  // A job waiting or running: a sync then waits for the radio.
  bool busy() const;
  // While `held` says so, work() leaves the waiting job waiting: another
  // user has the radio (a web fetch, web_service.h). Null: never held.
  void setHold(bool (*held)()) { held_ = held; }
  // The credentials a sync joins with.
  Credentials credentials();

 private:
  struct Job {
    enum Kind : uint8_t { Scan, Join } kind;
    Credentials creds;
  };
  struct Done {
    bool ready = false;
    Job job;
    std::vector<ScanResult> networks;
    bool scanOk = false;
    JoinReport join;
    uint32_t ms = 0;
  };
  void startNext();  // main loop: shows the next waiting job
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));

  RadioFns radio_;
  CredentialStore& store_;
  LogFn log_;
  bool (*held_)() = nullptr;
  bool enabled_ = false;
  std::string network_;
  ui::WifiState state_;

  // Shared with the worker, under mutex_.
  mutable std::mutex mutex_;
  std::deque<Job> waiting_;
  bool running_ = false;  // the worker holds waiting_.front()
  Done done_;
  // Main loop only: when the job shown started, by service()'s clock.
  bool shownStarted_ = false;
  uint32_t shownStart_ = 0;
};

}  // namespace net
