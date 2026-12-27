// Each app's own preferences, apart from the device's settings, as Palm OS
// kept them with PrefGetAppPreferences and PrefSetAppPreferences: keyed by
// the app, versioned, and at their defaults when none are saved or when the
// saved version is one the app does not know. Pure C++.
//
// An app declares its preferences as an AppPrefsSpec: a name, a version and
// a few preferences, each a choice among named values. That one
// declaration gives it everything else, with no change here:
//   - its stored form (encodeAppPrefs, decodeAppPrefs), which the firmware
//     keeps in NVS under its own key, "ap-<app>" (docs/storage.md);
//   - its lines in a snapshot's settings.txt, "<app>-<key>: <choice>"
//     (appPrefsText), which Restore's "Restore settings too" applies
//     (applyAppPrefsText);
//   - its Preferences dialog, a picker row per preference with OK and
//     Cancel (app.h), opened from the app's Options menu.
// The shell lists the apps that have preferences (ui::organizerAppPrefs()
// in app.h); an app with none has no Preferences item in its Options menu.
//
// Two kinds, as Palm OS had saved and unsaved preferences:
//   - Saved: what a person chose. In snapshots, brought back by Restore,
//     and shown in the app's Preferences dialog.
//   - Unsaved: an app's state, such as where the person was (the memo
//     open, the page). Kept on the device under its own key, "as-<app>",
//     never in a snapshot, never in a dialog, and harmless to lose: a
//     missing or damaged record is the defaults. An app may declare one
//     spec of each kind; nothing here needs to change for it.
//
// A value is a choice among named words (`choices`), or, with no
// choices, a number (0 to 2^32 - 1), such as a record's id.
//
// Stored form, one record per spec: "X4AP", the spec's version (1 byte),
// the number of values (1 byte), each value in the spec's order (a
// choice's index in 1 byte, a number in 4, little-endian), then a CRC-32
// of everything before it. A preference added at the end of a spec needs
// no new version: a shorter record loads with it at its default. A new
// version is for a change of meaning, and an older record then loads as
// the defaults, unless the spec has an upgrade for it (Memos' and Tasks'
// Font, version 2: Small, Medium, Large became Standard, Bold, Large,
// Large Bold).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ui {

// A word an older build wrote in settings.txt for a choice since renamed,
// and the choice it now loads as ("Medium" -> Standard, Memos' Font).
struct AppPrefAlias {
  const char* word;
  uint8_t choice;
};

// One preference: a choice among named values, or a number.
struct AppPref {
  const char* key;              // "font": "<app>-font" in settings.txt; a-z, 0-9 and -
  const char* label;            // "Font:", the dialog's label (nullptr for a number)
  const char* const* choices;   // the words the dialog and settings.txt show; nullptr: a number
  uint8_t count;                // 2 to kMaxAppPrefChoices (0 for a number)
  uint8_t initial;              // the default
  const AppPrefAlias* aliases = nullptr;  // older words settings.txt may hold
  uint8_t aliasCount = 0;
  // A preference no longer offered: it keeps its place in the stored
  // record, so the ones after it keep theirs, but no dialog shows it, no
  // settings.txt has its line, and nothing reads it (the launcher's Font,
  // 2026-12-04).
  bool retired = false;
};
constexpr bool isNumber(const AppPref& p) { return p.choices == nullptr; }

enum class AppPrefsKind : uint8_t { Saved, Unsaved };

constexpr int kMaxAppPrefs = 16;         // preferences in one app (the Reader's state has 15)
constexpr int kMaxAppPrefChoices = 16;   // choices in one preference

// Brings the values of an older version's record to this version's
// meaning, in place: `values` holds the record's values in this spec's
// order (a value the record lacked at its default). False when the record
// cannot be brought forward, so it loads as the defaults.
using AppPrefsUpgrade = bool (*)(uint8_t fromVersion, uint32_t* values, int count);

// One app's preferences, or its state (kind Unsaved).
struct AppPrefsSpec {
  const char* app;     // "memos": the NVS key "ap-memos" (at most 12 characters)
  const char* title;   // the dialog's title, "Memos Preferences" (nullptr for state)
  uint8_t version;     // 1 at first; a new one for a change of meaning
  const AppPref* prefs;
  uint8_t count;       // 1 to kMaxAppPrefs
  AppPrefsKind kind = AppPrefsKind::Saved;
  // How an older version's record loads, or nullptr: it loads as the
  // defaults. Only for a record laid out as this version's (the same
  // values, each the same size), whose values changed meaning.
  AppPrefsUpgrade upgrade = nullptr;
  // The preferences its dialog shows, in order, `rowCount` of them, where
  // they are not all of them in the record's; the rest are chosen elsewhere
  // (the Reader's Font, in a dialog of its own).
  const uint8_t* rows = nullptr;
  uint8_t rowCount = 0;
  // The dialog is laid out as Palm's at the area's foot were: its labels'
  // column to 4/9 of its width, rows 66 px apart. It stands where every
  // dialog does (until 2026-12-27 it was across the area, at its foot).
  bool atFoot = false;
};

// The spec's key in the device's NVS: "ap-memos" for preferences,
// "as-memos" for state.
std::string appPrefsKey(const AppPrefsSpec& spec);

constexpr size_t kAppPrefsHeaderBytes = 4 + 1 + 1;
// The largest record: every value a number.
constexpr size_t kMaxAppPrefsBytes = kAppPrefsHeaderBytes + 4 * kMaxAppPrefs + 4;

// How a stored record loaded.
enum class AppPrefsLoad : uint8_t {
  Loaded,       // as stored (a value it lacked, or one out of range, at its default),
                // or an older version's record brought forward by the spec's upgrade
  None,         // nothing stored: the defaults
  Damaged,      // too short, not ours, or a bad CRC: the defaults
  OldVersion,   // a version this build does not know: the defaults
};
const char* appPrefsLoadName(AppPrefsLoad l);  // "loaded", "none", "damaged", "version"

// Every app with preferences, and each one's values.
class AppPrefs {
 public:
  AppPrefs() = default;
  // `specs` must outlive this object; the values start at their defaults.
  AppPrefs(const AppPrefsSpec* const* specs, int count);

  int apps() const { return static_cast<int>(specs_.size()); }
  const AppPrefsSpec& spec(int app) const { return *specs_[static_cast<size_t>(app)]; }
  // The app named `name` with preferences of kind `kind`, or -1.
  int find(const char* name, AppPrefsKind kind = AppPrefsKind::Saved) const;

  uint32_t get(int app, int pref) const { return values_[static_cast<size_t>(app)][static_cast<size_t>(pref)]; }
  // False, changing nothing, when `value` is already set, or is out of
  // range for a choice.
  bool set(int app, int pref, uint32_t value);
  void setDefaults(int app);
  bool operator==(const AppPrefs& o) const { return values_ == o.values_; }
  bool operator!=(const AppPrefs& o) const { return !(*this == o); }

  // The stored form of one spec's values (above).
  void encode(int app, std::vector<uint8_t>& out) const;
  // Loads a stored record into app `app`. Anything but Loaded leaves the
  // app at its defaults. `len` 0 is None.
  AppPrefsLoad decode(int app, const uint8_t* in, size_t len);

 private:
  std::vector<const AppPrefsSpec*> specs_;
  std::vector<std::vector<uint32_t>> values_;
};

// Every app's saved preferences as settings.txt lines (store/snapshot.h),
// after the device's settings: "<app>-<key>: <choice>" (a number in
// decimal), in each spec's order. State (Unsaved) is left out. An app's
// name must not begin a device setting's key ("light", "label", ...): the
// tests check every one.
//   memos-font: Medium
//   memos-sort-by: Created
std::string appPrefsText(const AppPrefs& p);
// Applies a settings.txt's lines to `p`: each "<app>-<key>: <choice>" of
// a saved spec it knows. Every other line, and an app's preference the text does not name,
// is left as `p` has it. False when the text is not a settings file of
// ours.
bool applyAppPrefsText(const char* text, size_t n, AppPrefs& p);

}  // namespace ui
