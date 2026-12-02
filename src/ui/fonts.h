// The system font: the family of pixel fonts every screen's text is drawn
// in, Preferences > Text > System font (docs/fonts.md). A family is the four
// text styles, Standard, Bold, Large and Large Bold; the display digits are
// one set for every family. Pure C++.
#pragma once

#include "font_data.h"
#include "settings.h"

namespace ui::fonts {

// The four styles of the family in use. Each is a copy of that family's
// font, rewritten in place by useFamily(), so a reference or a pointer to
// one held anywhere (a layout table, a cached choice) draws in the family
// chosen since. They start as Classic's. Every text role keeps its style
// (docs/fonts.md, "Where each style is used"); the family decides which
// drawing of the style it gets. A font's glyph table (Font::glyphs) tells
// families apart, for a cache that must notice a change.
extern Font kStandard;
extern Font kBold;
extern Font kLarge;
extern Font kLargeBold;

// One family's four styles, as compiled.
struct Family {
  const Font* standard;
  const Font* bold;
  const Font* large;
  const Font* largeBold;
};
const Family& family(FontFamily f);

// The families the Fonts app shows (docs/fonts-app.md): the System font's
// three, in its order, then round 2's drafts. A draft has a Standard only
// (its other styles are nullptr) and is never the System font.
constexpr int kDraftFamilyCount = 5;
constexpr int kShownFamilyCount = kFontFamilyCount + kDraftFamilyCount;
const Family& shownFamily(int i);
const char* shownFamilyName(int i);  // "Classic", ..., "Block (draft)"
// The names in order, for a picker's list.
const char* const* shownFamilyNames();
inline bool isDraftFamily(int i) { return i >= kFontFamilyCount; }

// Draws every screen's text in family `f` from now on.
void useFamily(FontFamily f);
// The family in use.
FontFamily familyInUse();

}  // namespace ui::fonts
