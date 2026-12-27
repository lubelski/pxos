// The Sync app (docs/sync-app.md), after Palm's HotSync: one large button
// that starts a session with PxOS Sync on a Mac, the Mac's name, when it
// last synced and how many memos went each way, a sentence for how the
// last session went, and a short log. While a session runs the button
// reads Stop and the steps show as they happen, in the log's place.
//
// The session itself runs in src/main.cpp on the main loop: the App asks
// for one (takeSyncRequest), and main.cpp tells it each step and the end.

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "clock.h"
#include "fonts.h"
#include "icons.h"
#include "text_fit.h"

namespace ui {

namespace {

// as-sync: the last session that synced (when, and its counts), then the
// last three sessions, the latest first, each as when and one word of
// outcome and counts (syncWord()).
constexpr AppPref kSyncStateList[] = {{"last-when", nullptr, nullptr, 0, 0}, {"last-counts", nullptr, nullptr, 0, 0},
                                      {"log1-when", nullptr, nullptr, 0, 0}, {"log1", nullptr, nullptr, 0, 0},
                                      {"log2-when", nullptr, nullptr, 0, 0}, {"log2", nullptr, nullptr, 0, 0},
                                      {"log3-when", nullptr, nullptr, 0, 0}, {"log3", nullptr, nullptr, 0, 0}};

constexpr int kCountMax = 4095;

uint32_t syncWord(SyncOutcome o, int sent, int received) {
  return static_cast<uint32_t>(o) | static_cast<uint32_t>(std::min(sent, kCountMax)) << 8 |
         static_cast<uint32_t>(std::min(received, kCountMax)) << 20;
}

const char* const kOutcomeNames[kSyncOutcomeCount] = {
    "none",    "done", "stopped",      "wifi_off",     "no_network", "join_failed", "no_mac", "unreachable",
    "refused", "device_older", "mac_older", "lost", "failed", "busy", "choose", "not_paired", "code_wrong",
    "pair_cancelled", "pair_timeout", "mac_busy", "unproven", "device_crypto"};
const char* const kOutcomeShort[kSyncOutcomeCount] = {
    "",
    "Synced",
    "Stopped",
    "Wi-Fi was off",
    "No network set",
    "Could not join",
    "No Mac found",
    "The Mac did not answer",
    "Refused by the Mac",
    "This device is older",
    "PxOS Sync is older",
    "Connection lost",
    "Did not finish",
    "Wi-Fi was busy",
    "Macs to choose from",
    "Not paired",
    "The code did not match",
    "Pairing cancelled",
    "No code was typed",
    "The Mac was busy",
    "Not the paired Mac",
    "Encryption failed here",
};

// "2 sent, 1 received", "Nothing to sync".
std::string countsText(int sent, int received) {
  if (sent == 0 && received == 0) return "Nothing to sync";
  return std::to_string(sent) + " sent, " + std::to_string(received) + " received";
}

// The join's reason, as the end of "Could not join X: ...".
const char* joinWords(const std::string& reason) {
  if (reason == "refused") return "wrong password";
  if (reason == "radio") return "the radio did not start";
  if (reason == "stopped") return "stopped";
  return "it did not answer";
}

// "9:41" today ("21:41" on the 24-hour clock: the log's column has room
// for no more), "Yesterday", or "29 Nov".
std::string whenText(uint32_t when, int64_t nowMs, TimeFormat f) {
  const DateTime t = fromSeconds(when), now = fromSeconds(nowMs / 1000);
  char b[24];
  const int64_t day = daysFromCivil(t.year, t.month, t.day), today = daysFromCivil(now.year, now.month, now.day);
  if (day == today) {
    formatShortTime(t, f, b, sizeof(b));
    return b;
  }
  if (day == today - 1) return "Yesterday";
  std::snprintf(b, sizeof(b), "%d %s", t.day, monthAbbrev(t.month));
  return b;
}

// "Today, 9:41", "Yesterday, 9:41", "29 Nov, 9:41" ("Today, 21:41" on
// the 24-hour clock), or "Never": the digits alone, as the log's, since
// the value's room turned is little more than "Yesterday, 12:59".
std::string lastSyncText(uint32_t when, int64_t nowMs, TimeFormat f) {
  if (when == 0) return "Never";
  const DateTime t = fromSeconds(when);
  char time[12];
  formatShortTime(t, f, time, sizeof(time));
  std::string day = whenText(when, nowMs, f);
  if (day.find(':') != std::string::npos) day = "Today";
  return day + ", " + time;
}

}  // namespace

const AppPrefsSpec kSyncState = {"sync", nullptr, 1, kSyncStateList, 8, AppPrefsKind::Unsaved};

const char* syncOutcomeName(SyncOutcome o) {
  const int i = static_cast<int>(o);
  return i >= 0 && i < kSyncOutcomeCount ? kOutcomeNames[i] : "none";
}

const char* syncOutcomeShort(SyncOutcome o) {
  const int i = static_cast<int>(o);
  return i >= 0 && i < kSyncOutcomeCount ? kOutcomeShort[i] : "";
}

bool syncOutcomeNeedsWifi(SyncOutcome o) {
  return o == SyncOutcome::WifiOff || o == SyncOutcome::NoNetwork || o == SyncOutcome::JoinFailed;
}

std::string syncSentence(const SyncEnd& e, bool paired) {
  const std::string mac = e.mac.empty() ? "the Mac" : e.mac;
  switch (e.outcome) {
    case SyncOutcome::None:
      return paired ? "Press Sync to sync your memos with PxOS Sync on your Mac."
                    : "Press Sync to pair with PxOS Sync on your Mac.";
    case SyncOutcome::Done:
      return "Synced with " + mac + ".";
    case SyncOutcome::Stopped:
      return "Stopped. Nothing is lost: sync again to finish.";
    case SyncOutcome::WifiOff:
      return "Wi-Fi is off. Turn it on in Preferences > Wi-Fi.";
    case SyncOutcome::NoNetwork:
      return "No Wi-Fi network is set. Choose one in Preferences > Wi-Fi.";
    case SyncOutcome::JoinFailed:
      return "Could not join " + e.network + ": " + joinWords(e.joinReason) + ".";
    case SyncOutcome::NoMac:
      return "No Mac found on " + e.network + ". Turn on PxOS Sync on a Mac.";
    case SyncOutcome::Unreachable:
      return mac + " did not answer. Is PxOS Sync still on?";
    case SyncOutcome::Refused:
      return mac + " syncs with another device. Forget it in PxOS Sync.";
    case SyncOutcome::DeviceOlder:
      return "PxOS Sync on " + mac + " is newer. Update this device.";
    case SyncOutcome::MacOlder:
      return "PxOS Sync on " + mac + " is older. Update PxOS Sync.";
    case SyncOutcome::Lost:
      return "The connection to " + mac + " was lost. Sync again.";
    case SyncOutcome::Failed:
      return "The sync did not finish. Sync again.";
    case SyncOutcome::Busy:
      return "Wi-Fi is busy in Preferences. Sync again in a moment.";
    case SyncOutcome::Choose:
      return std::to_string(e.macs) + " Macs answered. Choose the one to sync with.";
    case SyncOutcome::NotPaired:
      return mac + " no longer knows this device. Sync to pair again.";
    case SyncOutcome::CodeWrong:
      return "The code did not match. Sync again for a new code.";
    case SyncOutcome::PairCancelled:
      return "Pairing was cancelled on " + mac + ".";
    case SyncOutcome::PairTimeout:
      return "No code was typed on " + mac + " in 2 minutes. Sync again.";
    case SyncOutcome::MacBusy:
      return mac + " is busy pairing. Sync again in a moment.";
    case SyncOutcome::Unproven:
      return mac + " did not prove it is the paired Mac. Nothing was synced.";
    case SyncOutcome::DeviceCrypto:
      return "Encryption failed on this device. Nothing was synced. Sync again.";
  }
  return "";
}

// --- State -----------------------------------------------------------------------------------

void App::loadSyncState() {
  if (syncState_ < 0) return;
  uint32_t v[8];
  for (int i = 0; i < 8; ++i) v[i] = appPrefs_.get(syncState_, i);
  syncLast_ = {v[0], v[0] ? SyncOutcome::Done : SyncOutcome::None, static_cast<int>(v[1] & 0xFFFF),
               static_cast<int>(v[1] >> 16)};
  for (int i = 0; i < kSyncLogLines; ++i) {
    const uint32_t w = v[3 + 2 * i];
    const int o = static_cast<int>(w & 0xFF);
    syncLog_[i] = {v[2 + 2 * i], o < kSyncOutcomeCount ? static_cast<SyncOutcome>(o) : SyncOutcome::Failed,
                   static_cast<int>((w >> 8) & 0xFFF), static_cast<int>(w >> 20)};
    if (syncLog_[i].when == 0) syncLog_[i].outcome = SyncOutcome::None;
  }
}

void App::saveSyncState() {
  uint32_t v[8];
  v[0] = syncLast_.when;
  v[1] = static_cast<uint32_t>(std::min(syncLast_.sent, 0xFFFF)) |
         static_cast<uint32_t>(std::min(syncLast_.received, 0xFFFF)) << 16;
  for (int i = 0; i < kSyncLogLines; ++i) {
    v[2 + 2 * i] = syncLog_[i].when;
    v[3 + 2 * i] = syncWord(syncLog_[i].outcome, syncLog_[i].sent, syncLog_[i].received);
  }
  setAppState(syncState_, v);
}

// --- Requests and the session's steps ---------------------------------------------------------

bool App::takeSyncRequest(std::string& mac) {
  if (!syncRequest_) return false;
  syncRequest_ = false;
  mac = syncRequestMac_;
  syncRequestMac_.clear();
  return true;
}

bool App::takeForgetMac() {
  const bool f = syncForgetMac_;
  syncForgetMac_ = false;
  return f;
}

Refresh App::syncBegan(uint32_t nowMs) {
  nowMs_ = nowMs;
  syncRunning_ = true;
  syncStopping_ = false;
  syncSteps_.clear();
  syncChoices_.clear();
  log("ui: sync app session start");
  return screen_ == Screen::Sync && overlay_ == Overlay::None && !asleep_ ? noteRefresh(Refresh::Fast)
                                                                         : Refresh::None;
}

Refresh App::syncStep(const std::string& doing, const std::string& did) {
  if (!did.empty() && !syncSteps_.empty()) syncSteps_.back() = did;
  if (!doing.empty()) syncSteps_.push_back(doing);
  log("ui: sync app step n=%d", static_cast<int>(syncSteps_.size()));
  return screen_ == Screen::Sync && overlay_ == Overlay::None && !asleep_ ? noteRefresh(Refresh::Fast)
                                                                         : Refresh::None;
}

bool App::syncTapDuringSession(int x, int y) {
  // As tap() takes it: the panel's portrait coordinates.
  const bool onKeyboard = touchOnKeyboard(x, y);
  const Point p = portraitToScreen(orientation(), x, y);
  x = p.x;
  y = p.y;
  const SyncLayout l = syncLayout();
  if (screen_ == Screen::Sync && overlay_ == Overlay::None && !syncStopping_ && l.button.contains(x, y)) {
    syncStopping_ = true;
    log("ui: sync app stop");
    return true;
  }
  if (onKeyboard) {
    log("ui: tap ignored reason=syncing kb=1");
  } else {
    log("ui: tap ignored reason=syncing x=%d y=%d", x, y);
  }
  return false;
}

// "5 Dec, 10:29 am" ("5 Dec, 10:29" on the 24-hour clock) from the
// device's clock text ("2026-12-05T10:29:51"); "" when it had none.
static std::string offerWhen(const std::string& taken, TimeFormat f) {
  int y = 0, mo = 0, d = 0, h = 0, mi = 0;
  if (std::sscanf(taken.c_str(), "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) != 5 || mo < 1 || mo > 12) return "";
  DateTime t{};
  t.year = y;
  t.month = mo;
  t.day = d;
  t.hour = h;
  t.minute = mi;
  char time[12];
  formatTime(t, f, time, sizeof(time));
  return std::to_string(d) + " " + monthAbbrev(mo) + ", " + time;
}

// "14 memos, 3 tasks, 2 events".
static std::string offerCounts(const SyncOffer& o) {
  std::string out;
  // Tasks and events only when it holds some: memos always.
  auto add = [&](int n, const char* one, const char* many) {
    if (n < 0 || (n == 0 && std::strcmp(one, "memo") != 0)) return;
    if (!out.empty()) out += ", ";
    out += std::to_string(n) + " " + (n == 1 ? one : many);
  };
  add(o.memos, "memo", "memos");
  add(o.tasks, "task", "tasks");
  add(o.events, "event", "events");
  add(o.cardRecords, "card app record", "card app records");
  return out;
}

std::string App::syncRestoreQuestion() const {
  // Five lines at most: the Mac is named on the screen behind it, and how
  // to undo it is said when it is done.
  const std::string when = offerWhen(syncOffer_.taken, timeFormat());
  std::string q = "Restore the backup" + (when.empty() ? std::string() : " of " + when);
  // Another store's: this device was erased since, and its settings box
  // is ticked.
  if (syncOffer_.store != syncEnd_.store) q += ", from before this device was erased";
  q += "? " + offerCounts(syncOffer_) + ".";
  if (syncOffer_.store == syncEnd_.store) q += " Records not in it are removed.";
  return q;
}

uint64_t App::takeSyncRestore(bool& settings) {
  const uint64_t s = syncRestoreWant_;
  settings = syncRestoreSettings_;
  syncRestoreWant_ = 0;
  return s;
}

Refresh App::tapConfirmMacRestore(int x, int y) {
  if (questionCheckRow().contains(x, y)) {
    syncRestoreSettings_ = !syncRestoreSettings_;
    log("ui: sync restore settings=%d", syncRestoreSettings_ ? 1 : 0);
    return Refresh::Fast;
  }
  if (questionButton(1).contains(x, y)) {
    // Not now: the Mac keeps offering it, and asks again at the next sync.
    syncOffer_ = SyncOffer();
    return closeOverlay("cancel");
  }
  if (!questionButton(0).contains(x, y)) return Refresh::None;
  // A sync now, which asks the Mac for the backup and restores it.
  syncRestoreWant_ = syncOffer_.state;
  syncRequest_ = true;
  syncRequestMac_.clear();
  log("ui: sync restore confirmed settings=%d", syncRestoreSettings_ ? 1 : 0);
  syncOffer_ = SyncOffer();
  return closeOverlay("restore");
}

// The alert a restore ends with, when one was asked for or applied: three
// lines of body at most. How to undo one is in docs/sync.md: restore the
// backup the Mac kept just before it.
Refresh App::restoreEndAlert(const SyncEnd& e) {
  if (e.restore == "applied") {
    std::string body;
    std::vector<std::string> parts;
    if (e.restoreChanged) parts.push_back(std::to_string(e.restoreChanged) + " changed");
    if (e.restoreAdded) parts.push_back(std::to_string(e.restoreAdded) + " back");
    if (e.restoreRemoved) parts.push_back(std::to_string(e.restoreRemoved) + " removed");
    for (size_t i = 0; i < parts.size(); ++i) body += (i ? ", " : "") + parts[i];
    body += parts.empty() ? "Nothing was different." : ".";
    if (e.restoreSettings) body += " Settings too.";
    return openAlert("Restore", "Restored", body.c_str());
  }
  const char* why;
  if (e.restore == "refused") {
    why = e.restoreFailed == "battery" ? "The battery is low. Charge it, then sync again."
          : e.restoreFailed == "newer" ? "That backup is from newer firmware. Update this device first."
          : e.restoreFailed == "busy"  ? "Storage is busy. Sync again in a moment."
                                       : "That backup did not check out.";
  } else if (e.restore == "no_backup") {
    why = "The Mac could not keep a backup first. Sync again.";
  } else if (e.restore == "gone" || e.restore == "withdrawn") {
    why = "The Mac no longer offers that backup.";
  } else {
    why = "The sync ended first. Sync again.";
  }
  log("ui: sync restore alert result=%s failed=%s", e.restore.c_str(), e.restoreFailed.c_str());
  return openAlert("Restore", "Nothing restored", why);
}

Refresh App::syncEnded(const SyncEnd& e, uint32_t nowMs, const std::vector<std::string>& names) {
  nowMs_ = nowMs;
  syncRunning_ = false;
  syncStopping_ = false;
  syncCode_.clear();
  syncEnd_ = e;
  syncChoices_ = e.outcome == SyncOutcome::Choose ? names : std::vector<std::string>{};
  if (e.outcome == SyncOutcome::Done && !e.mac.empty()) syncMac_ = e.mac;
  const uint32_t when = static_cast<uint32_t>(clockMs(nowMs) / 1000);
  if (e.outcome == SyncOutcome::Done) syncLast_ = {when, SyncOutcome::Done, e.sent, e.received};
  for (int i = kSyncLogLines - 1; i > 0; --i) syncLog_[i] = syncLog_[i - 1];
  syncLog_[0] = {when, e.outcome, e.sent, e.received};
  saveSyncState();
  log("ui: sync app end outcome=%s sent=%d received=%d macs=%d restore=%s", syncOutcomeName(e.outcome), e.sent,
      e.received, e.macs, e.restore.c_str());
  const bool shown = screen_ == Screen::Sync && overlay_ == Overlay::None && !asleep_;
  if (e.restore == "offered" && e.offer.state != 0 && shown) {
    // The Mac offers a backup to restore: asked here. Settings are ticked
    // when it is another store's (an erased device wants everything back).
    syncOffer_ = e.offer;
    syncRestoreSettings_ = e.offer.settings && e.offer.store != e.store;
    overlay_ = Overlay::ConfirmMacRestore;
    log("ui: alert open title=\"Restore\" from=mac store=%s settings=%d",
        e.offer.store == e.store ? "same" : "other", syncRestoreSettings_ ? 1 : 0);
    return noteRefresh(Refresh::Fast);
  }
  if (e.restore != "none" && e.restore != "offered" && shown) return noteRefresh(restoreEndAlert(e));
  return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
}

// --- The screen --------------------------------------------------------------------------------

App::SyncLayout App::syncLayout() const {
  SyncLayout l;
  const Size a = area();
  if (a.w > kScreenW) {
    // Turned: the button and its lines at the left, the steps or the log
    // at the right.
    constexpr int kLeftW = 380;
    l.dx = 0;
    l.button = {(kLeftW - 200) / 2, 64, 200, 116};
    l.labelRight = 166;
    l.rowTop[0] = 192;
    l.rowTop[1] = 226;
    l.rowTop[2] = 260;
    l.statusX = 16;
    l.statusW = kLeftW - 32;
    l.statusTop = 302;
    l.statusLineH = 30;
    // A fourth line in the room Wi-Fi… takes when it is shown: a wider font
    // (Block) needs it for the longer sentences.
    l.statusLines = 4;
    l.listX = kLeftW + 8;
    l.logTextX = 72;
    l.listW = a.w - kLeftW - 24;
    l.headingTop = 64;
    l.ruleY = 98;
    l.listTop = 108;
  } else {
    l.dx = (a.w - kScreenW) / 2;
    l.button = {l.dx + (kScreenW - 220) / 2, 68, 220, 120};
    l.labelRight = l.dx + 188;
    l.rowTop[0] = 204;
    l.rowTop[1] = 240;
    l.rowTop[2] = 276;
    l.statusX = l.dx + 16;
    l.statusW = kScreenW - 32;
    l.statusTop = 320;
    l.statusLineH = 32;
    l.listX = l.dx + 16;
    l.listW = kScreenW - 32;
    l.ruleY = 432;
    l.headingTop = 442;
    l.listTop = 478;
  }
  l.wifi = lowerLeftButton(l.dx + 16, 150);
  return l;
}

Refresh App::openSync() {
  screen_ = Screen::Sync;
  log("ui: sync app open mac=%s last=%lu", syncMac_.empty() ? "none" : "kept",
      static_cast<unsigned long>(syncLast_.when));
  return Refresh::Fast;
}

std::string App::syncStatusText() const {
  if (syncRunning_) {
    if (syncStopping_) return "Stopping…";
    if (!syncCode_.empty())
      return "Type this code into PxOS Sync on " + (syncMac_.empty() ? std::string("your Mac") : syncMac_) + ".";
    return syncMac_.empty() ? "Syncing…" : "Syncing with " + syncMac_ + "…";
  }
  return syncSentence(syncEnd_, syncPaired_);
}

Refresh App::syncPairing(const std::string& code) {
  syncCode_ = code;
  log("ui: sync app pairing code=%s", code.empty() ? "hidden" : "shown");
  return screen_ == Screen::Sync && overlay_ == Overlay::None && !asleep_ ? noteRefresh(Refresh::Fast)
                                                                         : Refresh::None;
}

Refresh App::tapSync(int x, int y) {
  const SyncLayout l = syncLayout();
  if (l.button.contains(x, y)) {
    syncRequest_ = true;
    syncRequestMac_.clear();
    log("ui: sync app press");
    return Refresh::None;
  }
  if (syncOutcomeNeedsWifi(syncEnd_.outcome) && l.wifi.contains(x, y)) {
    log("ui: sync app wifi");
    openApp(AppId::Prefs);
    openPrefsPanel(static_cast<int>(PrefsPanel::Wifi), "sync");
    return fullRefresh();
  }
  // A Mac from the list: kept, and synced with at once.
  for (size_t i = 0; i < syncChoices_.size(); ++i) {
    const Rect r = {l.listX, l.listTop + static_cast<int>(i) * l.choiceH, l.listW, l.choiceH};
    if (r.contains(x, y)) {
      syncRequest_ = true;
      syncRequestMac_ = syncChoices_[i];
      log("ui: sync app choose index=%d", static_cast<int>(i));
      return Refresh::None;
    }
  }
  return Refresh::None;
}

void App::drawSync(Surface& s) const {
  const SyncLayout l = syncLayout();
  const Rect& b = l.button;
  // The button: the arrows and Sync, or a square and Stop while a session
  // runs, at the same size so nothing moves.
  s.fillRoundRect(b.x, b.y, b.w, b.h, Corners::all(16), kWhite);
  s.strokeRoundRect(b.x, b.y, b.w, b.h, Corners::all(16), 3, kBlack);
  const Font& big = fonts::kBold;
  const float cx = b.x + b.w / 2.0f, iconY = b.y + b.h * 0.33f;
  const float r = std::min(b.h * 0.2f, 28.0f);
  if (syncRunning_) {
    s.fillRoundRect(cx - r * 0.8f, iconY - r * 0.8f, r * 1.6f, r * 1.6f, Corners::all(3), kBlack);
  } else {
    drawSyncMark(s, static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(iconY)));
  }
  const char* label = syncRunning_ ? (syncStopping_ ? "Stopping…" : "Stop") : "Sync";
  s.textCentered(big, b.x, b.w, b.y + b.h - big.lineHeight - 10, label, kBlack);

  // The value may run to 8 px short of the sentence's right edge, so "Not
  // found yet" fits in the turned layout's narrower column.
  const int valueW = l.dx + (l.statusX - l.dx) + l.statusW - l.labelRight - 8;
  const std::string mac = !syncPaired_ && !syncRunning_ ? "Not paired" : syncMac_.empty() ? "Not found yet" : syncMac_;
  chrome::valueRow(s, l.labelRight, l.rowTop[0], "Mac:", fitted(fonts::kStandard, mac, valueW).c_str());
  chrome::valueRow(s, l.labelRight, l.rowTop[1], "Last sync:", lastSyncText(syncLast_.when, clockMs(nowMs_), timeFormat()).c_str());
  chrome::valueRow(s, l.labelRight, l.rowTop[2], "Memos:",
                   syncLast_.when ? countsText(syncLast_.sent, syncLast_.received).c_str() : "None yet");

  // The sentence: three lines kept whatever it says (four turned, when
  // Wi-Fi… is not shown under it).
  const bool wifiShown = !syncRunning_ && syncOutcomeNeedsWifi(syncEnd_.outcome);
  std::vector<std::string> lines =
      wrapLines(fonts::kStandard, syncStatusText(), l.statusW, wifiShown ? 3 : l.statusLines);
  for (size_t i = 0; i < lines.size(); ++i)
    s.text(fonts::kStandard, l.statusX, l.statusTop + static_cast<int>(i) * l.statusLineH, lines[i].c_str(), kBlack);
  if (!syncRunning_ && syncOutcomeNeedsWifi(syncEnd_.outcome)) chrome::actionButton(s, l.wifi, "Wi-Fi…");

  // The steps while a session runs (the code, while it pairs); the Macs to
  // choose from; else the log.
  const bool code = syncRunning_ && !syncCode_.empty();
  const char* heading = code ? "Pairing code" : syncRunning_ ? "This sync" : !syncChoices_.empty() ? "Choose a Mac" : "Log";
  if (l.ruleY < l.headingTop) {
    s.fill({l.listX, l.ruleY, l.listW, 2}, kBlack);
    s.text(fonts::kBold, l.listX, l.headingTop, heading, kBlack);
  } else {
    s.text(fonts::kBold, l.listX, l.headingTop, heading, kBlack);
    s.fill({l.listX, l.ruleY, l.listW, 2}, kBlack);
  }
  const Font& f = fonts::kStandard;
  if (code) {
    // The six digits in the display digits, three and three, centered in
    // the steps' place.
    // The large digits where they fit (upright), else the medium (turned).
    const std::string a = syncCode_.substr(0, 3), b2 = syncCode_.substr(3);
    auto width = [&](const Font& d) {
      return Surface::textWidth(d, a.c_str()) + d.lineHeight / 3 + Surface::textWidth(d, b2.c_str());
    };
    const Font& d = width(fonts::kDigitsLarge) <= l.listW ? fonts::kDigitsLarge : fonts::kDigitsMedium;
    const int gap = d.lineHeight / 3;
    const int w = width(d);
    const int x = l.listX + (l.listW - w) / 2;
    const int y = l.listTop + 24;
    s.text(d, x, y, a.c_str(), kBlack);
    s.text(d, x + Surface::textWidth(d, a.c_str()) + gap, y, b2.c_str(), kBlack);
    return;
  }
  if (syncRunning_) {
    for (size_t i = 0; i < syncSteps_.size(); ++i) {
      const int y = l.listTop + static_cast<int>(i) * l.stepH;
      const bool current = i + 1 == syncSteps_.size();
      // Done steps ticked; the current one marked with a dot.
      if (current) {
        s.fillEllipse(l.listX + 4, y + 9, 10, 10, kBlack);
      } else {
        const float tick[] = {static_cast<float>(l.listX), y + 14.0f, l.listX + 6.0f, y + 21.0f, l.listX + 16.0f,
                              y + 6.0f};
        s.polyline(tick, 3, 3, kBlack);
      }
      s.text(f, l.listX + 28, y, fitted(f, syncSteps_[i], l.listW - 28).c_str(), kBlack);
    }
    return;
  }
  if (!syncChoices_.empty()) {
    for (size_t i = 0; i < syncChoices_.size(); ++i) {
      const int y = l.listTop + static_cast<int>(i) * l.choiceH;
      s.text(f, l.listX + 8, y + (l.choiceH - f.lineHeight) / 2, fitted(f, syncChoices_[i], l.listW - 16).c_str(),
             kBlack);
      if (i + 1 < syncChoices_.size()) s.fill({l.listX, y + l.choiceH - 1, l.listW, 1}, kBlack);
    }
    return;
  }
  bool any = false;
  for (int i = 0; i < kSyncLogLines; ++i) {
    const SyncLogEntry& e = syncLog_[i];
    if (e.outcome == SyncOutcome::None) continue;
    any = true;
    const int y = l.listTop + i * l.stepH;
    s.text(f, l.listX, y, whenText(e.when, clockMs(nowMs_), timeFormat()).c_str(), kBlack);
    const std::string what =
        e.outcome == SyncOutcome::Done ? countsText(e.sent, e.received) : syncOutcomeShort(e.outcome);
    s.text(f, l.listX + l.logTextX, y, fitted(f, what, l.listW - l.logTextX).c_str(), kBlack);
  }
  // Centered in the room the log has, over Wi-Fi… upright when that is shown.
  const int bottom = wifiShown && l.wifi.y > l.listTop && l.wifi.right() > l.listX ? l.wifi.y : contentBottom();
  if (!any && bottom - l.listTop >= f.lineHeight)
    chrome::emptyState(s, {l.listX, l.listTop, l.listW, bottom - l.listTop}, "No syncs");
}

}  // namespace ui
