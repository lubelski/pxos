#include "fonts.h"

namespace ui::fonts {

namespace {

const Family kFamilies[kFontFamilyCount] = {
    {&classic::kStandard, &classic::kBold, &classic::kLarge, &classic::kLargeBold},
    {&thin::kStandard, &thin::kBold, &thin::kLarge, &thin::kLargeBold},
    {&compact::kStandard, &compact::kBold, &compact::kLarge, &compact::kLargeBold},
};

const Family kDrafts[kDraftFamilyCount] = {
    {&drafts::kClassicV2, nullptr, nullptr, nullptr}, {&drafts::kThinV2, nullptr, nullptr, nullptr},
    {&drafts::kCompactV2, nullptr, nullptr, nullptr},    {&drafts::kBlock, nullptr, nullptr, nullptr},
    {&drafts::kNouveau, nullptr, nullptr, nullptr},
};
constexpr const char* kShownNames[kShownFamilyCount] = {
    "Classic",         "Thin",          "Compact", "Classic v2 (draft)", "Thin v2 (draft)", "Compact v2 (draft)",
    "Block (draft)", "Nouveau (draft)"};

FontFamily inUse = FontFamily::Classic;

}  // namespace

// The collection is kFamilies above and these names: swapping a font for
// a redrawn one is a change to its entry in kFamilies, and a new font is a
// FontFamily value, an entry there and a name here and in fontFamilyName().
const char* const kAppFontChoices[kAppFontChoiceCount] = {"Default", "Classic", "Thin", "Compact"};

FontFamily appFont(uint32_t choice, FontFamily defaultFont) {
  if (choice == kAppFontDefault || choice >= static_cast<uint32_t>(kAppFontChoiceCount)) return defaultFont;
  return static_cast<FontFamily>(choice - 1);
}

// Copies of compiled fonts, which are constant-initialized, so these are
// good before any other code runs.
Font kStandard = classic::kStandard;
Font kBold = classic::kBold;
Font kLarge = classic::kLarge;
Font kLargeBold = classic::kLargeBold;

const Family& family(FontFamily f) {
  const int i = static_cast<int>(f);
  return kFamilies[i < kFontFamilyCount ? i : 0];
}

const Family& shownFamily(int i) {
  if (i >= kFontFamilyCount && i < kShownFamilyCount) return kDrafts[i - kFontFamilyCount];
  return family(static_cast<FontFamily>(i >= 0 ? i : 0));
}

const char* shownFamilyName(int i) { return kShownNames[i >= 0 && i < kShownFamilyCount ? i : 0]; }

const char* const* shownFamilyNames() { return kShownNames; }

void useFamily(FontFamily f) {
  const Family& fam = family(f);
  kStandard = *fam.standard;
  kBold = *fam.bold;
  kLarge = *fam.large;
  kLargeBold = *fam.largeBold;
  inUse = static_cast<int>(f) < kFontFamilyCount ? f : FontFamily::Classic;
}

FontFamily familyInUse() { return inUse; }

}  // namespace ui::fonts
