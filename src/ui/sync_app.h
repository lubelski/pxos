// The Sync app's words for how a session went (docs/sync-app.md). The
// session itself runs in src/main.cpp, which tells the App each step and
// how it ended; the App draws them and keeps the last sync and a short log
// in its state (as-sync).
#pragma once

#include <cstdint>
#include <string>

namespace ui {

// How a session ended. The state record stores the number: new ones go at
// the end.
enum class SyncOutcome : uint8_t {
  None = 0,
  Done,         // synced
  Stopped,      // Stop, mid-session
  WifiOff,      // Preferences > Wi-Fi is Off: the radio was not turned on
  NoNetwork,    // no network chosen
  JoinFailed,   // the network did not take the device
  NoMac,        // nothing answered the lookup
  Unreachable,  // a Mac answered, then took no connection
  Refused,      // the Mac syncs with another device
  DeviceOlder,  // the Mac speaks a newer sync version
  MacOlder,     // the Mac speaks an older one
  Lost,         // the connection dropped mid-session
  Failed,       // any other end: a bad reply, the store not written
  Busy,         // Preferences > Wi-Fi was using the radio
  Choose,       // several Macs answered and none was chosen yet
  // Pairing (docs/sync.md, "Pairing and sealed sessions"). Each is new at
  // the end, since the log keeps outcomes by number.
  NotPaired,    // the Mac does not know this device (it forgot it): the next sync pairs
  CodeWrong,    // the code typed on the Mac did not match
  PairCancelled,  // cancelled on the Mac
  PairTimeout,  // nobody typed the code on the Mac in time
  MacBusy,      // the Mac is pairing with another device, or paused after one failed
  Unproven,     // the Mac did not prove it is the paired Mac (another key, or tampered)
  DeviceCrypto,  // this device's own encryption failed (mbedTLS refused a call): its error, not the Mac's
};
constexpr int kSyncOutcomeCount = 22;

// The log's word for it: "done", "no_mac", ...
const char* syncOutcomeName(SyncOutcome o);
// The log line's words for it on screen: "No Mac found".
const char* syncOutcomeShort(SyncOutcome o);
// Whether the way to Preferences > Wi-Fi goes with it.
bool syncOutcomeNeedsWifi(SyncOutcome o);

// A backup a Mac offers to restore onto this device (docs/sync.md, step 7).
struct SyncOffer {
  uint64_t state = 0;     // 0: none
  uint32_t store = 0;     // the store it came from
  std::string taken;      // the device's clock when it was made ("2026-12-05T10:29:51"), or ""
  bool settings = false;  // it holds the settings
  int memos = -1, tasks = -1, events = -1;  // -1: none of that app in it
  int cardRecords = -1;                     // every card app's together
};

// What main.cpp reports at the end of a session.
struct SyncEnd {
  SyncOutcome outcome = SyncOutcome::None;
  int sent = 0, received = 0;  // memos to the Mac (records and deletions), and applied from it
  std::string network;         // the network's name, for the sentence
  std::string mac;             // the Mac's
  std::string joinReason;      // net::JoinReport::reason, for JoinFailed
  int macs = 0;                // Choose: how many answered
  // A restore (step 7): "none", "offered" (`offer` holds it, for the person
  // to confirm), "applied", "refused" (`restoreFailed` says why: "battery",
  // "newer", "read", "state", "busy"), "no_backup", "gone", "withdrawn",
  // or how the link ended ("closed", "link", "bad_reply", "stopped").
  std::string restore = "none";
  std::string restoreFailed;
  int restoreChanged = 0, restoreAdded = 0, restoreRemoved = 0;
  bool restoreSettings = false;
  SyncOffer offer;
  uint32_t store = 0;  // this device's store id, to tell an offer from another store
};

// The sentence under the button for an end: "No Mac found on Placeholder
// Net. Is PxOS Sync on, on a Mac on this network?"
// `paired`: the device keeps a pairing (what to say before any sync).
std::string syncSentence(const SyncEnd& e, bool paired = true);

}  // namespace ui
