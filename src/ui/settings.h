// What Preferences stores, and its byte format for the device's NVS. Pure C++.
#pragma once

#include <cstddef>
#include <cstdint>

#include "clock.h"

namespace ui {

// What a device control does. One list serves every control, so each row of
// the Buttons panel offers the same choices.
enum class ButtonAction : uint8_t { Applications, MenuBar, PageUp, PageDown };
constexpr int kButtonActionCount = 4;
const char* buttonActionName(ButtonAction a);

// The controls the Buttons panel sets, in its row order.
enum class Control : uint8_t { LeftButton, RightButton, HomePad, MenuButton };
constexpr int kControlCount = 4;
const char* controlLabel(Control c);  // "Left button:"

// Auto-off choices, in minutes; 0 means never.
constexpr int kAutoOffChoices[] = {1, 2, 3, 5, 0};
constexpr int kAutoOffChoiceCount = 5;
void formatAutoOff(int minutes, char* out, size_t len);  // "2 minutes", "Never"

struct Settings {
  int64_t clockSeconds;     // the clock when it was last set (see clock.h)
  uint8_t autoOffMinutes;   // one of kAutoOffChoices
  ButtonAction buttons[kControlCount];

  static Settings defaults();
  static void defaultButtons(ButtonAction out[kControlCount]);
  bool operator==(const Settings& o) const;
};

// The default clock: 2026-11-29 9:41 am, the time in the design.
constexpr int64_t kDefaultClockSeconds = toSeconds({2026, 11, 29, 9, 41, 0});

// Stored form: "X4OS", format version, fields, then a CRC-32 of the rest.
constexpr size_t kSettingsBytes = 4 + 1 + 8 + 1 + kControlCount + 4;
void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]);
// False, leaving `out` unchanged, when the bytes are short, damaged, from
// another format version, or hold a value out of range.
bool decodeSettings(const uint8_t* in, size_t len, Settings& out);

}  // namespace ui
