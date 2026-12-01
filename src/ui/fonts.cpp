#include "fonts.h"

namespace ui::fonts {

namespace {

const Family kFamilies[kFontFamilyCount] = {
    {&classic::kStandard, &classic::kBold, &classic::kLarge, &classic::kLargeBold},
    {&thin::kStandard, &thin::kBold, &thin::kLarge, &thin::kLargeBold},
    {&medium::kStandard, &medium::kBold, &medium::kLarge, &medium::kLargeBold},
};

FontFamily inUse = FontFamily::Classic;

}  // namespace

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
