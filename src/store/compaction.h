// When the store compacts: at a moment nobody is waiting on. Pure C++,
// header only; the main loop drives it (src/main.cpp).
//
// Compaction rewrites a collection's file whole, which takes as long as
// writing every record: 1.4 s for 500 records on the device. Inside a save
// that was one Done in many stalling for over a second. So a save only
// appends, a collection says when compaction is due
// (Collection::compactDue), and it runs:
//
//   - before sleep (now("sleep")), after the sleep screen is drawn: the
//     person has just put the device down, and nothing shows the delay;
//   - after kIdleMs with no touch or button (idle()), for a device that
//     does not sleep on its own: Auto-sleep set to Never, or charging,
//     which holds sleep off. Once per quiet spell: a rewrite that fails is
//     not tried again until the device has been used.
//
// The rewrite is crash-safe either way (collection.h): the old file stays
// whole until the new one is renamed over it.
#pragma once

#include <cstdint>
#include <vector>

#include "collection.h"

namespace store {

class QuietCompaction {
 public:
  // A minute without a touch or a button.
  static constexpr uint32_t kIdleMs = 60 * 1000;

  void add(Collection* c) { colls_.push_back(c); }

  // A touch or a button: the device is in use. (Charging is not: it holds
  // sleep off, which is why idle() exists.)
  void activity(uint32_t nowMs) {
    last_ = nowMs;
    tried_ = false;
  }

  // Every loop. `busy`: something is drawing, refreshing or waiting to be.
  // Compacts every collection that is due once the device has been quiet
  // for kIdleMs. Returns how many it compacted.
  int idle(uint32_t nowMs, bool busy) {
    // Signed: a `nowMs` read before the last activity is not idle.
    if (busy || tried_ || static_cast<int32_t>(nowMs - last_) < static_cast<int32_t>(kIdleMs)) return 0;
    bool due = false;
    for (const Collection* c : colls_) due = due || c->compactDue();
    if (!due) return 0;
    tried_ = true;
    return now("idle");
  }

  // Compacts every collection that is due, now: before sleep.
  int now(const char* why) {
    int n = 0;
    for (Collection* c : colls_) n += c->compactIfDue(why) ? 1 : 0;
    return n;
  }

 private:
  std::vector<Collection*> colls_;
  uint32_t last_ = 0;
  bool tried_ = false;
};

}  // namespace store
