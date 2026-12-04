// The font collection (docs/fonts.md): Classic, Thin, Compact and Block, each a
// reading font with a bold the interface uses. The default font,
// Preferences > Text > Default font, is the one the interface draws in;
// an app with a Font choice of its own (Memos, Tasks, the launcher's
// labels) draws its text in the font chosen there, or in the default font
// when that choice is Default. In code a font of the collection is a
// FontFamily: its Standard is the reading font, its Bold the interface's,
// and its Large and Large Bold are kept for the interface's few large
// texts (Calc's keys, an alert's question mark); they are never offered.
// Block's Large and Large Bold are Classic's.
// The display digits are one set for every font. Pure C++.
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

// The families the Fonts app shows (docs/fonts-app.md): the default font's
// three, in its order, then round 2's drafts. A draft has a Standard only
// (its other styles are nullptr) and is never the default font.
constexpr int kDraftFamilyCount = 1;
constexpr int kShownFamilyCount = kFontFamilyCount + kDraftFamilyCount;
const Family& shownFamily(int i);
const char* shownFamilyName(int i);  // "Classic", ..., "Nouveau (draft)"
// The names in order, for a picker's list.
const char* const* shownFamilyNames();
inline bool isDraftFamily(int i) { return i >= kFontFamilyCount; }

// An app's Font choice (app_prefs.h): "Default", then each font of the
// collection in FontFamily's order. Choice 0 follows the default font;
// choice k is FontFamily k - 1. Stored, so a new font goes at the end.
constexpr int kAppFontChoiceCount = kFontFamilyCount + 1;
constexpr uint32_t kAppFontDefault = 0;
extern const char* const kAppFontChoices[kAppFontChoiceCount];
// The font an app's Font choice draws in, `defaultFont` for Default (or a
// choice out of range).
FontFamily appFont(uint32_t choice, FontFamily defaultFont);

// Draws every screen's text in family `f` from now on: the default font.
void useFamily(FontFamily f);
// The family in use.
FontFamily familyInUse();

}  // namespace ui::fonts
