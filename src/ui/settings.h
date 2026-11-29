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

// How the launcher draws the labels under its icons, set in the Text panel.
// The fonts for each size, weight and rendering are generated ahead of time
// (fonts::kLabelFonts, in this order); spacing is applied when drawing.
enum class LabelSize : uint8_t { Px16, Px18, Px20 };
enum class LabelWeight : uint8_t { Medium, SemiBold, Bold };
enum class LabelSpacing : uint8_t { Normal, Wide };  // Wide: 1 px more between letters
// Standard: anti-aliased, unhinted, Mono cutting at half coverage (v0.1's
// look). Hinted: FreeType's auto-hinter in 1-bit mode, stems on whole
// pixels. Dark: Standard's outlines with doubled coverage, a darker cut.
enum class LabelRendering : uint8_t { Standard, Hinted, Dark };

// The Text panel's rows, in order. Each is one field of LabelStyle.
enum class TextOption : uint8_t { Size, Weight, Spacing, Rendering };
constexpr int kTextOptionCount = 4;
const char* textOptionLabel(TextOption o);               // "Size:"
int textOptionChoiceCount(TextOption o);
const char* const* textOptionChoiceNames(TextOption o);  // {"16 px", "18 px", "20 px"}
const char* textOptionChoiceName(TextOption o, int i);   // "16 px", "Hinted"

struct LabelStyle {
  LabelSize size;
  LabelWeight weight;
  LabelSpacing spacing;
  LabelRendering rendering;

  // v0.1's labels: Inter Medium 20 px, Standard, normal spacing.
  static LabelStyle defaults();
  int get(TextOption o) const;
  void set(TextOption o, int choice);  // choice < textOptionChoiceCount(o)
  bool operator==(const LabelStyle& o) const;
  bool operator!=(const LabelStyle& o) const { return !(*this == o); }
};

struct Settings {
  int64_t clockSeconds;     // the clock when it was last set (see clock.h)
  uint8_t autoOffMinutes;   // one of kAutoOffChoices
  ButtonAction buttons[kControlCount];
  LabelStyle labels;

  static Settings defaults();
  static void defaultButtons(ButtonAction out[kControlCount]);
  bool operator==(const Settings& o) const;
};

// The default clock: 2026-11-29 9:41 am, the time in the design.
constexpr int64_t kDefaultClockSeconds = toSeconds({2026, 11, 29, 9, 41, 0});

// Stored form: "X4OS", format version, fields, then a CRC-32 of the rest.
// Version 2 adds the four label choices after the buttons. A version 1
// record (v0.1, 22 bytes) still decodes, with the default labels.
constexpr size_t kSettingsBytesV1 = 4 + 1 + 8 + 1 + kControlCount + 4;
constexpr size_t kSettingsBytes = kSettingsBytesV1 + kTextOptionCount;
void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]);
// False, leaving `out` unchanged, when the bytes are short, damaged, of an
// unknown format version, or hold a value out of range.
bool decodeSettings(const uint8_t* in, size_t len, Settings& out);

}  // namespace ui
