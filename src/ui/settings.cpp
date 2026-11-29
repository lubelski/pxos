#include "settings.h"

#include <cstdio>
#include <cstring>

namespace ui {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'O', 'S'};
constexpr uint8_t kFormatVersion = 1;

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

bool validAutoOff(int m) {
  for (int c : kAutoOffChoices)
    if (c == m) return true;
  return false;
}

}  // namespace

const char* buttonActionName(ButtonAction a) {
  switch (a) {
    case ButtonAction::Applications:
      return "Applications";
    case ButtonAction::MenuBar:
      return "Menu bar";
    case ButtonAction::PageUp:
      return "Page up";
    case ButtonAction::PageDown:
      return "Page down";
  }
  return "?";
}

const char* controlLabel(Control c) {
  switch (c) {
    case Control::LeftButton:
      return "Left button:";
    case Control::RightButton:
      return "Right button:";
    case Control::HomePad:
      return "Home pad:";
    case Control::MenuButton:
      return "Menu button:";
  }
  return "?";
}

void formatAutoOff(int minutes, char* out, size_t len) {
  if (minutes == 0) {
    std::snprintf(out, len, "Never");
  } else {
    std::snprintf(out, len, "%d minute%s", minutes, minutes == 1 ? "" : "s");
  }
}

void Settings::defaultButtons(ButtonAction out[kControlCount]) {
  out[0] = ButtonAction::PageUp;
  out[1] = ButtonAction::PageDown;
  out[2] = ButtonAction::Applications;
  out[3] = ButtonAction::MenuBar;
}

Settings Settings::defaults() {
  Settings s{};
  s.clockSeconds = kDefaultClockSeconds;
  s.autoOffMinutes = 2;
  defaultButtons(s.buttons);
  return s;
}

bool Settings::operator==(const Settings& o) const {
  if (clockSeconds != o.clockSeconds || autoOffMinutes != o.autoOffMinutes) return false;
  for (int i = 0; i < kControlCount; ++i)
    if (buttons[i] != o.buttons[i]) return false;
  return true;
}

void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]) {
  size_t i = 0;
  std::memcpy(out, kMagic, 4);
  i += 4;
  out[i++] = kFormatVersion;
  const uint64_t clock = static_cast<uint64_t>(s.clockSeconds);
  for (int b = 0; b < 8; ++b) out[i++] = static_cast<uint8_t>(clock >> (8 * b));
  out[i++] = s.autoOffMinutes;
  for (int c = 0; c < kControlCount; ++c) out[i++] = static_cast<uint8_t>(s.buttons[c]);
  const uint32_t crc = crc32(out, i);
  for (int b = 0; b < 4; ++b) out[i++] = static_cast<uint8_t>(crc >> (8 * b));
}

bool decodeSettings(const uint8_t* in, size_t len, Settings& out) {
  if (len != kSettingsBytes || std::memcmp(in, kMagic, 4) != 0 || in[4] != kFormatVersion) return false;
  const size_t body = kSettingsBytes - 4;
  uint32_t stored = 0;
  for (int b = 0; b < 4; ++b) stored |= static_cast<uint32_t>(in[body + b]) << (8 * b);
  if (stored != crc32(in, body)) return false;
  Settings s{};
  size_t i = 5;
  uint64_t clock = 0;
  for (int b = 0; b < 8; ++b) clock |= static_cast<uint64_t>(in[i++]) << (8 * b);
  s.clockSeconds = static_cast<int64_t>(clock);
  s.autoOffMinutes = in[i++];
  if (!validAutoOff(s.autoOffMinutes)) return false;
  for (int c = 0; c < kControlCount; ++c) {
    if (in[i] >= kButtonActionCount) return false;
    s.buttons[c] = static_cast<ButtonAction>(in[i++]);
  }
  const DateTime t = fromSeconds(s.clockSeconds);
  if (t.year < kMinYear || t.year > kMaxYear) return false;
  out = s;
  return true;
}

}  // namespace ui
