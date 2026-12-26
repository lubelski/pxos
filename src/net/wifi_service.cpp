#include "wifi_service.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace net {

WifiService::WifiService(RadioFns radio, CredentialStore& store, LogFn log)
    : radio_(radio), store_(store), log_(log) {}

void WifiService::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

void WifiService::load() {
  network_ = store_.load().network;
  enabled_ = store_.enabled();
  ++state_.revision;
}

void WifiService::setEnabled(bool on) {
  if (on == enabled_) return;
  enabled_ = on;
  store_.setEnabled(on);
  log("ui: wifi enabled=%d", on ? 1 : 0);
  ++state_.revision;
}

void WifiService::scan() {
  {
    std::lock_guard<std::mutex> l(mutex_);
    // One scan waiting is enough.
    for (const Job& j : waiting_)
      if (j.kind == Job::Scan) return;
    waiting_.push_back({Job::Scan, {}});
  }
  startNext();
}

void WifiService::join(const std::string& name, const std::string& password) {
  {
    std::lock_guard<std::mutex> l(mutex_);
    waiting_.push_back({Job::Join, {name, password}});
  }
  startNext();
}

void WifiService::rejoin() {
  const Credentials c = store_.load();
  if (c.set()) join(c.network, c.password);
}

void WifiService::forget() {
  store_.clear();
  network_.clear();
  state_.joined = ui::WifiState::Joined::None;
  state_.joinedName.clear();
  state_.failure.clear();
  log("ui: wifi forgotten");
  ++state_.revision;
}

Credentials WifiService::credentials() { return store_.load(); }

bool WifiService::busy() const {
  std::lock_guard<std::mutex> l(mutex_);
  return running_ || !waiting_.empty() || done_.ready;
}

void WifiService::startNext() {
  Job next;
  {
    std::lock_guard<std::mutex> l(mutex_);
    if (waiting_.empty() || state_.job != ui::WifiState::Job::None) return;
    next = waiting_.front();
  }
  shownStarted_ = false;
  if (next.kind == Job::Scan) {
    state_.job = ui::WifiState::Job::Scanning;
    log("ui: wifi scan start");
  } else {
    state_.job = ui::WifiState::Job::Joining;
    state_.joiningName = next.creds.network;
    log("ui: wifi join start secured=%d", next.creds.password.empty() ? 0 : 1);
  }
  ++state_.revision;
}

bool WifiService::work() {
  if (held_ && held_()) return false;
  Job job;
  {
    std::lock_guard<std::mutex> l(mutex_);
    if (running_ || done_.ready || waiting_.empty()) return false;
    running_ = true;
    job = waiting_.front();
  }
  Done d;
  d.job = job;
  if (job.kind == Job::Scan) {
    d.networks = radio_.scan ? radio_.scan(d.scanOk) : std::vector<ScanResult>();
  } else {
    d.join = radio_.join ? radio_.join(job.creds) : JoinReport{};
    // Joined only to see that it works: the radio is on only for a scan, a
    // join or a sync.
    if (radio_.off) radio_.off();
  }
  d.ms = radio_.lastMs ? radio_.lastMs() : 0;
  d.ready = true;
  {
    std::lock_guard<std::mutex> l(mutex_);
    waiting_.pop_front();
    running_ = false;
    done_ = std::move(d);
  }
  return true;
}

bool WifiService::service(uint32_t nowMs) {
  if (state_.job != ui::WifiState::Job::None && !shownStarted_) {
    shownStarted_ = true;
    shownStart_ = nowMs;
  }
  Done d;
  {
    std::lock_guard<std::mutex> l(mutex_);
    if (!done_.ready) return false;
    // Shown for as long as it took.
    if (nowMs - shownStart_ < done_.ms) return false;
    d = std::move(done_);
    done_ = Done{};
  }
  if (d.job.kind == Job::Scan) {
    // Strongest first, each name once (an access point on two bands
    // answers twice).
    std::vector<ScanResult> n = d.networks;
    std::sort(n.begin(), n.end(), [](const ScanResult& a, const ScanResult& b) { return a.rssi > b.rssi; });
    state_.networks.clear();
    for (const ScanResult& r : n) {
      if (r.network.empty()) continue;
      const bool seen = std::any_of(state_.networks.begin(), state_.networks.end(),
                                    [&](const ui::WifiNetwork& w) { return w.name == r.network; });
      if (!seen) state_.networks.push_back({r.network, r.rssi, r.secured});
    }
    state_.scanned = true;
    state_.scanFailed = !d.scanOk;
    log("ui: wifi scan done ok=%d networks=%u ms=%lu", d.scanOk ? 1 : 0,
        static_cast<unsigned>(state_.networks.size()), static_cast<unsigned long>(d.ms));
  } else {
    state_.joinedName = d.job.creds.network;
    state_.joiningName.clear();
    if (d.join.ok) {
      state_.joined = ui::WifiState::Joined::Ok;
      state_.joinedRssi = d.join.rssi;
      state_.failure.clear();
      // Remembered once it works, in place of any other.
      store_.save(d.job.creds);
      network_ = d.job.creds.network;
      if (!enabled_) {
        enabled_ = true;
        store_.setEnabled(true);
      }
    } else {
      state_.joined = ui::WifiState::Joined::Failed;
      state_.failure = ui::joinFailureText(d.join.reason, d.join.disconnectReason);
    }
    log("ui: wifi join done ok=%d reason=%s disconnect_reason=%d address_ms=%lu rssi=%d ms=%lu", d.join.ok ? 1 : 0,
        d.join.reason, d.join.disconnectReason, static_cast<unsigned long>(d.join.addressMs), d.join.rssi,
        static_cast<unsigned long>(d.ms));
  }
  state_.job = ui::WifiState::Job::None;
  ++state_.revision;
  startNext();
  return true;
}

}  // namespace net
