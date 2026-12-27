// Where the organizer was when it went to sleep, as the App reports it and
// takes it back after a deep sleep (App::resumeState, App::restore). The
// firmware keeps it in the chip's RTC memory with the rest of its sleep
// record (src/power/power.h). Pure C++.
#pragma once

#include <cstdint>

namespace ui {

// How many screen numbers and Preferences panels the App has used: what a
// sleep record may hold. app.h checks both against its enums as it compiles.
constexpr int kResumeScreens = 24;     // 0 to 23, the retired 4 among them
// Preferences' panels: 0 to 8 the nine panels there were until 2026-12-27
// (General, Buttons, Text, Storage, Keyboard, Light, Wi-Fi, Display,
// Floating Bar), read as the panel that holds what each held; from 9, the
// panels and pages since, by App::PrefsPanel plus 9.
constexpr int kResumeOldPrefsPanels = 9;
constexpr int kResumePrefsPanels = kResumeOldPrefsPanels + 11;  // 0 to 19
// A card app's screens among them.
constexpr int kResumeCardFirst = 17, kResumeCardLast = 21;

struct ResumeState {
  // The screen, in App's order: 0 launcher, 1 memo list, 2 a memo, 3
  // Preferences, 4 retired (a placeholder app until 2026-12-01, restored
  // as the launcher), 5 Restore's list (restored as
  // Preferences > Storage), 6 Tasks' list, 7 a task's note, 8 Calc, 9
  // Clock, 10 Timer, 11 Fonts, 12 Sync, 13 the Reader, 14 Datebook, 15 an
  // event's note, 16 Drive, 17 to 21 a card app: its script's, or its list
  // of records, a record's page, its form and its note; 22
  // Files, restored at the card's root; 23 the Browser. Tasks, Calc,
  // Fonts, the Reader, Datebook, the card apps and the Browser reopen from
  // their own state (as-tasks, as-calc, as-fonts, as-reader, as-datebook,
  // as-card, as-browser), saved as they went to sleep.
  uint8_t screen = 0;
  uint8_t launcherPage = 0;
  uint8_t memosPage = 0;
  uint8_t prefsPanel = 0;  // App::storedPrefsPanel(): the panel's number plus 9, or an older 0 to 8
  // Preferences showed its index, prefsPanel being the panel last open. A
  // record from before the index has none, and restores the panel.
  bool prefsIndex = false;
  // Retired with the placeholder apps (2026-12-01): written 0, read and
  // ignored. A record from before holds the placeholder's AppId, 0 to 22.
  uint8_t placeholder = 0;
  // The memo on screen, or the note's task or event; or which card app, a
  // number made of its folder's name. 0 for none, as builds that woke from
  // a card app to the launcher (until 2026-12-10) wrote for one: they read
  // a newer one's record as theirs, and theirs is read as the launcher's.
  uint32_t memoId = 0;
  uint16_t memoPage = 0;    // the memo's page when reading
  // The organizer's clock when it went to sleep, in ms since 2000-01-01:
  // to the ms, so that the parts of a second do not add up over many sleeps.
  int64_t clockMs = 0;

  bool operator==(const ResumeState& o) const {
    return screen == o.screen && launcherPage == o.launcherPage && memosPage == o.memosPage &&
           prefsPanel == o.prefsPanel && prefsIndex == o.prefsIndex && placeholder == o.placeholder && memoId == o.memoId &&
           memoPage == o.memoPage && clockMs == o.clockMs;
  }
};

// The screen is a card app's, and the record says which: what is needed to
// go back to it is on the card.
constexpr bool resumesCardApp(const ResumeState& r) {
  return r.screen >= kResumeCardFirst && r.screen <= kResumeCardLast && r.memoId != 0;
}

}  // namespace ui
