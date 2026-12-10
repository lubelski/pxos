// Sync with a desktop: the device's side of a session. Pure C++, no
// sockets: the bytes go through a SyncLink, which the device makes from a
// Wi-Fi TCP connection (src/net/wifi_esp32.cpp), the simulator from a TCP
// socket on this computer (sim/sync_link.cpp) and the host tests from
// memory. The
// protocol, for a person writing another implementation, is
// docs/sync.md.
//
// The device stays simple. It starts the session, hands over every save
// and deletion after the sequence number the desktop last acknowledged,
// applies the writes the desktop sends only when the record is still at
// the revision each names, says which applied, and keeps the desktop's
// acknowledgement as that desktop's mark (SyncMarks, /store/sync.txt).
// Deletions after the lowest mark are held through compaction
// (Collection::holdDeletionsAfter), so a desktop always hears of them. The
// desktop decides everything else.
//
// One session, each message a few text lines (docs/sync.md):
//   1. device:  pxos-sync 3 hello store=<id> app=<app> firmware=<build>
//      desktop: pxos-sync 3 desktop=<id> since=<seq> library=<version>,
//               or error reason=version sync=<its version>: the session
//               stops there, nothing changed
//   2. device:  changes since=<seq> top=<seq> count=<n>, then each change
//               (record bytes=<n> and its card text, its category by name;
//               or deleted id= rev=), then categories count=<n> and each
//               name (category number= name=), then end
//   3. desktop: writes count=<n>: names added and renamed (category add
//               name=, category rename number= name=), then memos (write
//               bytes=<n> and its card text, whose rev is the revision it
//               expects to replace; or delete id= rev=), then names
//               deleted (category delete number=), then end
//   4. device:  results count=<n> through=<seq>, then each result (applied
//               id= rev=, refused id= rev= reason=, category applied
//               number=, category refused number= reason=), then end
//   5. desktop: ack through=<seq>
//   6. device:  backup unchanged state=<hash>, when the desktop's newest
//               backup of this store (its answer's backup=) holds the
//               device as it is; else backup state=<hash> files=<n>, each
//               file (file name=<name> bytes=<n> and its bytes), then end
//      desktop: backup saved state=<hash>, or error reason=<word>
//   7. only when the desktop's answer named a backup to restore (restore=):
//      device:  restore want state=<hash> (the person confirmed that one
//               here, and step 6 left the Mac holding the device as it is),
//               else restore describe
//      desktop: restore offer state= store= received= settings= <app>=<n>
//               (memos, tasks, events; card-records, every card app's)
//               ... taken=<time>; or, to want, restore state=<hash>
//               files=<n>, each file, end
//      device:  restore applied changed= added= removed= unchanged=
//               settings=, or restore refused reason=<word>
//   8. the Mac's own calendars, read-only here (outside.h):
//      device:  outside unchanged state=<hash>, when it holds what the
//               answer's outside= names, and the session ends; else
//               outside have state=<hash> count=<n>, calendar id= state=
//               per calendar held, end
//      desktop: outside state=<hash> count=<n>, then per calendar either
//               calendar same id=<id> or calendar id= state= events=<n>
//               name=<name> and each event (event bytes=<n>, its card
//               text), then end
//      device:  outside applied calendars=<n> events=<n>, or outside
//               refused reason=<word>
// Since version 3 this runs inside a sealed link (sync_secure.h), after a
// cleartext hello line and the Noise handshake.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "categories.h"
#include "collection.h"
#include "files.h"
#include "outside.h"
#include "snapshot.h"

namespace store {

// The sync version: what the two sides must share to sync. Both say it
// first in every session, and a session between two versions stops before
// anything changes (docs/sync.md, "Versions"). 2: memos carry their
// category by name, and the category names sync. 3: a device pairs with a
// Mac once, and every session is sealed (sync_secure.h). 4: after the
// memos, the session carries a backup of the whole device (step 6). 5: a
// backup the person chose on the Mac can be restored onto the device
// (step 7). 6: the events of the Mac's own calendars the person chose come
// to the device, read-only (step 8, outside.h).
constexpr int kSyncProtocolVersion = 6;
// The mark file in the store's folder.
constexpr const char* kSyncMarksFile = "sync.txt";
// The longest line either side sends, and the largest record.
constexpr size_t kSyncMaxLine = 200;
constexpr size_t kSyncMaxRecordBytes = 64 * 1024;
constexpr int kSyncMaxWrites = 1000;
// restoreWant for the serial command and the tests: whatever the Mac offers.
constexpr uint64_t kSyncRestoreAny = ~0ull;
// The largest file of a restore the device takes (step 7).
constexpr size_t kSyncMaxRestoreFile = 8 * 1024 * 1024;
// And the most files: a card app that has records is one (card_records.h).
constexpr uint32_t kSyncMaxRestoreFiles = 128;

// The bytes of one session, both ways. A socket in the simulator.
class SyncLink {
 public:
  virtual ~SyncLink() = default;
  // All of it, or false.
  virtual bool send(const uint8_t* data, size_t len) = 0;
  // Up to `max` bytes: how many, 0 when the other side closed, -1 for an
  // error or a timeout.
  virtual int receive(uint8_t* buf, size_t max) = 0;
  // How long a receive() may wait from now on; 0 puts the link's own limit
  // (net::kReadTimeoutMs) back. Pairing waits for a person to type.
  virtual void setReadTimeoutMs(uint32_t ms) { (void)ms; }
};

// The line that starts every session, from the device, in the clear:
//   pxos-sync 3 hello store=<id> app=<app> firmware=<build>[ pair=<id>|new]
// The firmware's build is one word, its spaces as '_'. Version 2's shape,
// so a desktop of another version can answer with its own.
std::string syncHelloLine(uint32_t storeId, const char* app, const char* firmware, const char* pair = nullptr);

// One connection to the desktop at `address` ("host:port"), over the
// radio, which must be joined first (net/wifi.h): Wi-Fi and TCP on the
// device (src/net/wifi_esp32.cpp), a socket on this computer in the
// simulator (sim/sync_link.cpp). Null when it cannot connect.
SyncLink* openSyncLink(const char* address);
void closeSyncLink(SyncLink* link);

// How far each desktop has caught up with each app: the sequence number it
// acknowledged last. /store/sync.txt:
//   pxos sync
//   desktop: 0a1b2c3d memos 17
class SyncMarks {
 public:
  explicit SyncMarks(Files* files) : files_(files) {}
  // False when the file is there and does not read: no marks then.
  bool load();
  // 0 when this desktop has none for the app.
  uint32_t mark(uint32_t desktop, std::string_view app) const;
  // Sets and writes the file. False when it did not reach flash (the mark
  // is kept in memory).
  bool set(uint32_t desktop, std::string_view app, uint32_t seq);
  // The lowest mark of any desktop for the app: deletions after it are
  // held. Collection::kHoldNothing when no desktop has one.
  uint32_t holdFor(std::string_view app) const;
  std::string text() const;

 private:
  struct Mark {
    uint32_t desktop;
    std::string app;
    uint32_t seq;
  };
  Files* files_;
  std::vector<Mark> marks_;
};

struct DeviceSyncOptions {
  const char* app = "memos";
  // A record's title from its body (a memo's first line).
  std::string (*title)(std::string_view body) = nullptr;
  // The longest body the app takes: a longer write is refused.
  size_t maxBody = 4000;
  // The app's category names (categories.h), synced with its records:
  // null for an app without. `categoryApp` is its index there.
  Categories* categories = nullptr;
  int categoryApp = -1;
  // The firmware's build, said in the hello for the desktop to show.
  const char* firmware = "";
  // For tests: the device stops after this step (1 to 4), closing the
  // link as a session cut off would. After 3 the writes are applied and
  // stored but not reported. 0: none.
  int cutAfter = 0;
  // Called before each of steps 2 to 5 starts, with the report so far
  // (step 2's counts are filled in by step 3): the Sync app shows the step.
  // False stops the session there, as a cut does (reason "stopped").
  // Null: nothing is called.
  bool (*onStep)(void* context, int step, const struct DeviceSyncReport& soFar) = nullptr;
  void* stepContext = nullptr;
  // Step 6, the whole device's backup: what it holds now (Backups::state())
  // and, only when the desktop's newest backup holds something else, its
  // files (Backups::snapshotFiles, snapshot.txt last). Null: "backup none",
  // nothing sent. A cut after 6 sends the backup's first line and first
  // file, then closes.
  uint64_t (*backupState)(void* context) = nullptr;
  SnapshotFiles (*backupFiles)(void* context) = nullptr;
  void* backupContext = nullptr;
  // Step 7, a restore from the Mac. `restoreWant`: the state of the backup
  // the person confirmed on this device (0: none). When the Mac offers that
  // one, and step 6 left it holding the device as it is (saved or
  // unchanged), the device asks for its files and `restoreApply` checks
  // and applies them (Backups::restoreFrom): false changes nothing, with
  // `counts.failed` saying why. Otherwise the device asks only what the
  // Mac offers (DeviceSyncReport::offer), for the person to confirm.
  uint64_t restoreWant = 0;
  bool (*restoreApply)(void* context, const std::vector<std::pair<std::string, Text>>& files, uint64_t state,
                       struct SyncRestoreCounts& counts) = nullptr;
  void* restoreContext = nullptr;
  // Step 8, the Mac's own calendars, replaced whole when the Mac's differ.
  // Null: the device holds none and takes none (refused, reason
  // "unavailable"). A cut after 8 reads them, then closes without keeping
  // them.
  OutsideStore* outside = nullptr;
};

// What a restore changed, or why it changed nothing.
struct SyncRestoreCounts {
  const char* failed = "none";  // "read", "state", "newer", "battery", "busy", ...
  int changed = 0, added = 0, removed = 0, unchanged = 0;
  bool settings = false;  // the settings came back too
};

// A backup the Mac offers to restore (step 7).
struct SyncRestoreOffer {
  uint64_t state = 0;     // 0: none offered
  uint32_t store = 0;     // the store it came from: another when the device was erased since
  uint32_t received = 0;  // when the Mac received it, seconds since 1970 by its clock
  std::string taken;      // the device's clock when it was made, "" when it had none
  bool settings = false;
  int memos = -1, tasks = -1, events = -1;  // -1: it holds none of that app
  int cardRecords = -1;                     // every card app's together
};

struct DeviceSyncReport {
  bool ok = false;
  int step = 0;                 // the step it reached
  // Why it stopped: "closed", "bad_reply", "error", "not_stored", "cut",
  // "stopped", "version", "other_device" (the desktop syncs with another
  // device), ...
  const char* reason = "none";
  uint32_t desktop = 0;
  uint32_t since = 0, top = 0, through = 0;
  int records = 0, deletions = 0;  // sent
  int writes = 0, applied = 0, refused = 0;
  int categoryWrites = 0, categoryApplied = 0;
  // The desktop's sync version, when it said one (0: it did not). With
  // reason "version" it is not ours: the larger one is newer.
  int desktopVersion = 0;
  // Step 6, once the memos are acknowledged (ok is true by then, whatever
  // happens to the backup): "none" (not reached, or no backup to send),
  // "unchanged" (the desktop holds it already), "saved" (sent, and the
  // desktop said it kept it), "refused" (the desktop's error), "closed",
  // "link", "bad_reply", "stopped", "cut".
  const char* backup = "none";
  uint64_t desktopBackup = 0;  // the state of the desktop's newest backup (0: none)
  uint64_t backupState = 0;    // the device's
  int backupFiles = 0;
  uint32_t backupBytes = 0;    // the files' bytes sent
  // Step 7: "none" (the Mac offers nothing), "offered" (described, in
  // `offer`, for the person to confirm), "applied", "refused" (this device
  // would not: restored.failed), "no_backup" (wanted, but the Mac does not
  // hold the device as it is: not asked for), "gone" (the Mac no longer
  // has it), "closed", "link", "bad_reply", "cut".
  const char* restore = "none";
  SyncRestoreOffer offer;
  SyncRestoreCounts restored;
  uint32_t restoreBytes = 0;
  // Step 8: "none" (not reached), "unchanged" (the device holds the Mac's
  // calendars as they are), "applied", "refused" (`outsideWhy`: "damaged",
  // "state", "full", "unavailable"), "closed", "link", "bad_reply",
  // "stopped", "cut".
  const char* outside = "none";
  const char* outsideWhy = "none";
  uint64_t desktopOutside = 0;  // the answer's outside=
  int outsideCalendars = 0;     // held after it
  int outsideEvents = 0;
  int outsideSent = 0;          // calendars the Mac sent whole
  uint32_t outsideBytes = 0;
  bool outsideStored = true;    // false: kept in memory, not in flash
};

// One session over `link`, for one collection. Logs nothing itself; the
// caller logs the report.
DeviceSyncReport runDeviceSync(Collection& c, uint32_t storeId, SyncMarks& marks, SyncLink& link,
                               const DeviceSyncOptions& options);

// A link in memory, for the host tests: `input` is what the desktop sends,
// read as it is asked for; `output` collects what the device sends.
class MemorySyncLink : public SyncLink {
 public:
  bool send(const uint8_t* data, size_t len) override {
    output.append(reinterpret_cast<const char*>(data), len);
    return true;
  }
  int receive(uint8_t* buf, size_t max) override {
    if (pos >= input.size()) return 0;
    const size_t n = input.size() - pos < max ? input.size() - pos : max;
    for (size_t i = 0; i < n; ++i) buf[i] = static_cast<uint8_t>(input[pos + i]);
    pos += n;
    return static_cast<int>(n);
  }
  std::string input, output;
  size_t pos = 0;
};

}  // namespace store
