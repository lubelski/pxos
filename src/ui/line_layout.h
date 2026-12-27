// Layout that follows a font's line (docs/layout.md). Each font of the
// collection has a line for layout (fonts::Family::layoutLine, its own line
// height to start with): Classic, Thin and Block 33 px, Compact 22. The
// screens that follow it (Memos, Tasks, Preferences and the launcher) take
// their sizes from it through LineLayout, in the font they draw in: an
// app's own Font, or the default font where the app has none.
//
// The rules, all here:
//   - A size is Classic's, scaled by the line: px(c) is c * line / 33,
//     rounded. Classic's sizes are the design, so at a 33 px line every size
//     is what it was before the line set it.
//   - Anything tapped keeps kTouchMin, whatever the font: tapH(c) is px(c)
//     raised to the floor, and what the floor adds is shared above and below
//     what the row holds (tapPad(c)), so the row's text stays in its middle.
//   - The title row: its tapped band (52 px at Classic), its 3 px rule and a
//     row of paper under it.
//   - A place under the title row keeps Classic's distance from it, scaled:
//     below(y).
//   - A list's rows start at listTop(), each rowH() tall; prose lines are
//     pitch() apart.
//   - A command button is buttonH() tall (56 at Classic, never under the
//     floor), its label buttonTextTop() down; it is its Classic width
//     scaled, widened where its label needs it to keep buttonPad() each
//     side; buttons in a row are buttonGap() apart (buttonW()).
//   - A dialog's title row and every place in it from its top are
//     Classic's scaled; its width is the area's less a margin
//     (chrome::dialogPlace()); its buttons are buttons as above, along its
//     foot under a rule, so its height is Classic's above them scaled, then
//     the row of buttons (dialogH()).
//   - A popup's or a menu's items are popupItemH() apart (60 px at
//     Classic, never under the floor), each one's text in its middle.
// Pure C++.
#pragma once

namespace ui {

// The least height of anything tapped: a row, a picker, a field. There is no
// stylus, and today's rows were 56 px (about 6.5 mm at 219 ppi); 44 px is
// about 5.1 mm.
inline constexpr int kTouchMin = 44;

// Classic's line: the line every size in the code was drawn for.
inline constexpr int kClassicLine = 33;

struct LineLayout {
  int line = kClassicLine;  // the font's line, for layout

  // Classic's size `c` at this line, rounded.
  constexpr int px(int c) const { return (c * line + kClassicLine / 2) / kClassicLine; }
  // A tapped height: Classic's `c` at this line, at least kTouchMin.
  constexpr int tapH(int c) const { return px(c) > kTouchMin ? px(c) : kTouchMin; }
  // What the touch floor adds above a tapped row's contents.
  constexpr int tapPad(int c) const { return (tapH(c) - px(c)) / 2; }

  // The title row: a tapped band (the tab opens the menus, the picker its
  // list), the 3 px rule under it and a row of paper. 56 at Classic.
  constexpr int titleBandH() const { return tapH(52); }
  constexpr int titleH() const { return titleBandH() + 4; }
  // The title's text top, 11 px down at Classic.
  constexpr int titleTextTop() const { return px(11) + tapPad(52); }
  // The band's middle, for what sits on it (the battery, the chevron).
  constexpr int titleMid() const { return titleBandH() / 2 + 2; }

  // A place under the title row: Classic's `y` (from the area's top), its
  // distance from the title row scaled.
  constexpr int below(int y) const { return titleH() + px(y - 56); }

  // A list's first row (64 at Classic), and its rows (62).
  constexpr int listTop() const { return below(64); }
  constexpr int rowH() const { return tapH(62); }
  // A row's text: a pixel above its middle.
  constexpr int rowTextTop() const { return (rowH() - line) / 2 - 1; }

  // Prose (a memo's text, a task's note): lines pitch() apart (52 at
  // Classic), each on a dotted rule ruleBelow() under its top.
  constexpr int pitch() const { return px(52); }
  constexpr int ruleBelow() const { return px(38); }

  // A command button (chrome::commandButton): 56 px tall at Classic's
  // line, 52 over the keyboard, each at least kTouchMin; its label 14 px
  // down at Classic, and in the middle of what the floor adds.
  constexpr int buttonH() const { return tapH(56); }
  constexpr int buttonKeyboardH() const { return tapH(52); }
  constexpr int buttonTextTop() const { return px(14) + tapPad(56); }
  // The least room either side of a button's label (4 px at Classic's
  // line: Edit Categories' Rename and Delete… leave less than 8), and the
  // gap between buttons side by side (Classic's `c`, 16 px for most).
  constexpr int buttonPad() const { return px(4); }
  constexpr int buttonGap(int c = 16) const { return px(c); }
  // A button whose Classic width is `c` and whose label is `labelW` wide:
  // `c` scaled, widened to keep buttonPad() either side of the label.
  constexpr int buttonW(int c, int labelW) const {
    return px(c) > labelW + 2 * buttonPad() ? px(c) : labelW + 2 * buttonPad();
  }

  // A dialog (chrome::dialogFrame, chrome::DialogBox): its title row, 56
  // px at Classic's line with the rule under it, the title 12 px down in it.
  constexpr int dialogTitleH() const { return px(56); }
  constexpr int dialogTitleTop() const { return px(12); }
  // Its row of buttons along its foot: a 2 px rule (chrome::kDialogRuleH),
  // dialogButtonGap(), the buttons, and dialogButtonGap() again.
  constexpr int dialogButtonGap() const { return px(16); }
  constexpr int dialogButtonBand() const { return 2 + 2 * dialogButtonGap() + buttonH(); }
  // A dialog drawn at Classic's line `c` tall, its buttons `below` px above
  // its foot (24 for most, 16 for the category dialogs): what is above the
  // buttons scaled, then the row of buttons as above.
  constexpr int dialogH(int c, int below = 24) const { return px(c - below - 56) + dialogButtonBand(); }

  // A popup's and a menu's items (chrome::popupList, menuBar): 60 px
  // apart at Classic's line, or 48 where a list must be compact to fit;
  // both at least kTouchMin. An item's text sits in its middle, 15 px down
  // in a 60 px item.
  constexpr int popupItemH() const { return tapH(60); }
  constexpr int popupCompactItemH() const { return tapH(48); }
  constexpr int popupTextTop(int itemH) const { return (itemH - line + 3) / 2; }
};

inline constexpr LineLayout kClassicLayout = {};

}  // namespace ui
