#include "settings.h"

#include <cstdio>
#include <cstring>

namespace ui {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'O', 'S'};
constexpr uint8_t kFormatVersion = 2;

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

constexpr const char* kSizeNames[] = {"16 px", "18 px", "20 px"};
constexpr const char* kWeightNames[] = {"Medium", "SemiBold", "Bold"};
constexpr const char* kSpacingNames[] = {"Normal", "Wide"};
constexpr const char* kRenderingNames[] = {"Standard", "Hinted", "Dark"};

}  // namespace

const char* textOptionLabel(TextOption o) {
  switch (o) {
    case TextOption::Size:
      return "Size:";
    case TextOption::Weight:
      return "Weight:";
    case TextOption::Spacing:
      return "Spacing:";
    case TextOption::Rendering:
      return "Rendering:";
  }
  return "?";
}

int textOptionChoiceCount(TextOption o) {
  switch (o) {
    case TextOption::Size:
      return 3;
    case TextOption::Weight:
      return 3;
    case TextOption::Spacing:
      return 2;
    case TextOption::Rendering:
      return 3;
  }
  return 0;
}

const char* const* textOptionChoiceNames(TextOption o) {
  switch (o) {
    case TextOption::Size:
      return kSizeNames;
    case TextOption::Weight:
      return kWeightNames;
    case TextOption::Spacing:
      return kSpacingNames;
    case TextOption::Rendering:
      return kRenderingNames;
  }
  return kSizeNames;
}

const char* textOptionChoiceName(TextOption o, int i) {
  if (i < 0 || i >= textOptionChoiceCount(o)) return "?";
  return textOptionChoiceNames(o)[i];
}

LabelStyle LabelStyle::defaults() {
  return {LabelSize::Px20, LabelWeight::Medium, LabelSpacing::Normal, LabelRendering::Standard};
}

int LabelStyle::get(TextOption o) const {
  switch (o) {
    case TextOption::Size:
      return static_cast<int>(size);
    case TextOption::Weight:
      return static_cast<int>(weight);
    case TextOption::Spacing:
      return static_cast<int>(spacing);
    case TextOption::Rendering:
      return static_cast<int>(rendering);
  }
  return 0;
}

void LabelStyle::set(TextOption o, int choice) {
  const auto v = static_cast<uint8_t>(choice);
  switch (o) {
    case TextOption::Size:
      size = static_cast<LabelSize>(v);
      break;
    case TextOption::Weight:
      weight = static_cast<LabelWeight>(v);
      break;
    case TextOption::Spacing:
      spacing = static_cast<LabelSpacing>(v);
      break;
    case TextOption::Rendering:
      rendering = static_cast<LabelRendering>(v);
      break;
  }
}

bool LabelStyle::operator==(const LabelStyle& o) const {
  return size == o.size && weight == o.weight && spacing == o.spacing && rendering == o.rendering;
}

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
  s.labels = LabelStyle::defaults();
  return s;
}

bool Settings::operator==(const Settings& o) const {
  if (clockSeconds != o.clockSeconds || autoOffMinutes != o.autoOffMinutes) return false;
  for (int i = 0; i < kControlCount; ++i)
    if (buttons[i] != o.buttons[i]) return false;
  return labels == o.labels;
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
  for (int o = 0; o < kTextOptionCount; ++o) out[i++] = static_cast<uint8_t>(s.labels.get(static_cast<TextOption>(o)));
  const uint32_t crc = crc32(out, i);
  for (int b = 0; b < 4; ++b) out[i++] = static_cast<uint8_t>(crc >> (8 * b));
}

bool decodeSettings(const uint8_t* in, size_t len, Settings& out) {
  if (len < 5 || std::memcmp(in, kMagic, 4) != 0) return false;
  const uint8_t version = in[4];
  const bool v1 = version == 1 && len == kSettingsBytesV1;
  if (!v1 && !(version == kFormatVersion && len == kSettingsBytes)) return false;
  const size_t body = len - 4;
  uint32_t stored = 0;
  for (int b = 0; b < 4; ++b) stored |= static_cast<uint32_t>(in[body + b]) << (8 * b);
  if (stored != crc32(in, body)) return false;
  Settings s = Settings::defaults();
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
  if (!v1) {
    for (int o = 0; o < kTextOptionCount; ++o) {
      const auto opt = static_cast<TextOption>(o);
      if (in[i] >= textOptionChoiceCount(opt)) return false;
      s.labels.set(opt, in[i++]);
    }
  }
  const DateTime t = fromSeconds(s.clockSeconds);
  if (t.year < kMinYear || t.year > kMaxYear) return false;
  out = s;
  return true;
}

}  // namespace ui
