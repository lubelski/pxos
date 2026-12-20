// Where PxOS keeps its settings: one record in NVS (Arduino's Preferences),
// in namespace "organizer" under key "settings", encoded by settings.h's
// encodeSettings() and read back by decodeSettings(). PxOS's glue
// (src/main.cpp) reads it at boot and writes it whenever a setting
// changes. WxOS's glue (src/wx/wx_main.cpp) reads it at boot for the black
// border, the frontlight and the appearance, and writes it, the whole
// record, only when one of those changes there, so the two shells share
// them and PxOS finds WxOS's choices after a flash back (docs/wxos.md,
// "Screen edges", "Light", "Dark mode").
//
// The record is the current format's size, or an older, shorter one,
// which decodes into the current settings (see settings.h).
#pragma once

#include <Preferences.h>

#include <cstddef>
#include <cstdint>

#include "settings.h"

namespace ui::settings_nvs {

constexpr const char* kNamespace = "organizer";
constexpr const char* kKey = "settings";

enum class Read : uint8_t {
  Loaded,      // a record this build decodes
  Missing,     // no record
  Unreadable,  // a record too long for this build, cut short, or damaged
};
inline const char* readName(Read r) {
  return r == Read::Loaded ? "loaded" : r == Read::Missing ? "missing" : "unreadable";
}

// Decodes the record into `s`, which holds the defaults on the way in.
// Unreadable may leave `s` partly decoded.
inline Read read(Preferences& nvs, Settings& s, size_t* bytes = nullptr) {
  uint8_t buf[kSettingsBytes];
  const size_t len = nvs.getBytesLength(kKey);
  if (bytes) *bytes = len;
  if (len == 0) return Read::Missing;
  if (len > sizeof(buf) || nvs.getBytes(kKey, buf, len) != len) return Read::Unreadable;
  return decodeSettings(buf, len, s) ? Read::Loaded : Read::Unreadable;
}

// Writes the whole record in the current format. The bytes written:
// kSettingsBytes when it took.
inline size_t write(Preferences& nvs, const Settings& s) {
  uint8_t buf[kSettingsBytes];
  encodeSettings(s, buf);
  return nvs.putBytes(kKey, buf, sizeof(buf));
}

}  // namespace ui::settings_nvs
