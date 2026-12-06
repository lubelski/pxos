// Outside calendars: events from the Mac's own calendars (iCloud, Google,
// Exchange: whatever its accounts hold), which the Mac sends in a sync's
// step 8 (sync.h, docs/sync.md "Outside calendars") for Datebook to show,
// read-only. Pure C++.
//
// They are the Mac's, not this device's: never edited here, never sent
// back, not in the sync's changes, the card copy, snapshots, the whole
// device's backup, Import or Restore. The Mac replaces them whole, a
// calendar at a time, and can always send them again. They are kept in
// flash as /store/outside.txt, in the same text the Mac sends:
//
//   pxos outside 1
//   calendar id=1a2b3c4d state=<16 hex> events=2 name=Work
//   event bytes=<n>
//   <card text: id, v, rev, hash, start:, end:, location:, then the title>
//   event bytes=<n>
//   ...
//   end
//
// A calendar's state is FNV-1a of its name, a LF, then each event's card
// text and a LF; the whole set's state is 0 for none, else FNV-1a of
// "<id> <state>\n" per calendar in order. Nothing here logs a name, a title
// or a place.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "files.h"
#include "record.h"

namespace store {

constexpr const char* kOutsideFile = "outside.txt";
// What the device takes at most (the Mac leaves out the farthest events to
// stay under it).
constexpr int kOutsideMaxCalendars = 32;
constexpr int kOutsideMaxEvents = 4000;
constexpr size_t kOutsideMaxBytes = 1024 * 1024;
// The field that holds an event's place.
constexpr const char* kOutsideLocationKey = "location";

struct OutsideCalendar {
  uint32_t id = 0;
  std::string name;
  uint64_t state = 0;
  std::vector<Text> events;  // each its card text, in the Mac's order
};

uint64_t outsideCalendarState(const OutsideCalendar& c);
uint64_t outsideState(const std::vector<OutsideCalendar>& calendars);
// A card text the Mac sent: ours, its hash matching its fields and title,
// with a start and an end. `out` gets it read.
bool readOutsideEvent(const char* p, size_t n, CardRecord& out);

class OutsideStore {
 public:
  explicit OutsideStore(Files* files) : files_(files) {}

  struct LoadReport {
    bool ok = true;     // false: the file was there and did not read (kept, not shown)
    int calendars = 0;
    int events = 0;
  };
  LoadReport load();

  const std::vector<OutsideCalendar>& calendars() const { return calendars_; }
  uint64_t state() const { return state_; }
  int eventCount() const;
  // Moves at every change: Datebook reads the events again when it did.
  uint32_t generation() const { return generation_; }

  // The Mac's calendars, in its order, replacing all held; the file is
  // written whole (or removed for none). False when it did not reach
  // flash: they are kept in memory, and the next sync sends them again
  // (the device then holds another state than the file says).
  bool replace(std::vector<OutsideCalendar>&& calendars);

  // The file's text, and back.
  static std::string fileText(const std::vector<OutsideCalendar>& calendars);
  static bool parseFile(const uint8_t* p, size_t n, std::vector<OutsideCalendar>& out);

 private:
  Files* files_;
  std::vector<OutsideCalendar> calendars_;
  uint64_t state_ = 0;
  uint32_t generation_ = 0;
};

}  // namespace store
