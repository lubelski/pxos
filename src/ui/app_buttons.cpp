// Preferences > Buttons (docs/launcher.md, "The Buttons panel"): the bar's
// layout and the Button Bar's slot count as push buttons, then the
// controls in three groups under headings, Bar, Side buttons and Bottom
// button, each control drawn as its action's icon on a tile as the bar
// shows it, and one line that says where Home is. A tap on a control opens
// the action list (icons and names). Nothing here is refused: a change
// that would leave no Home shown moves Home, and the line says where
// (owner, 2026-12-07, design page "Buttons panel").

#include <algorithm>
#include <cstdio>
#include <string>

#include "app.h"
#include "fonts.h"

namespace ui {

namespace {

// The layouts' names on screen. The settings file and the log keep the
// words they had, "Slots" and "Navigator" (barLayoutName()), so files
// already written still read; the panel says "Button Bar" and "5-way
// Nav" (owner, 2026-12-07: "slots was always a wonky way to say this").
constexpr const char* kLayoutLabels[kBarLayoutCount] = {"Button Bar", "5-way Nav"};
constexpr const char* kSlotCountNames[kMaxBarSlots - kMinBarSlots + 1] = {"4", "5", "6"};
// Push buttons: their name and this much either side, and the touch floor
// tall at least.
constexpr int kPushPad = 12;
// The groups' tiles: the bar's icons are drawn at the bar's size (about
// 50 x 44 px at most), so a tile is 60 px tall whatever the font's line;
// a side or bottom button's tile is 64 x 48 at the left of its row.
constexpr int kTileH = 60, kTileGap = 8;
constexpr int kRowTileW = 64, kRowTileH = 48;
constexpr int kLeft = 16, kWidth = 448;  // the form's left edge and width

const Font& tileLabelFont() { return *fonts::family(FontFamily::Compact).standard; }

// `text` cut with an ellipsis to fit `width` in `f`.
std::string fitText(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) text.pop_back();
  return text + "…";
}

// The control's name in the Home line: "the bottom button", "bar slot 2".
std::string controlPhrase(Control c, Orientation o) {
  switch (c) {
    case Control::LeftButton:
      return turned(o) ? "the upper button" : "the left button";
    case Control::RightButton:
      return turned(o) ? "the lower button" : "the right button";
    case Control::BottomButton:
      return "the bottom button";
    default: {
      const int i = isNavSlot(c) ? static_cast<int>(c) - static_cast<int>(Control::NavSlot1)
                                 : static_cast<int>(c) - static_cast<int>(Control::BarSlot1);
      return "bar slot " + std::to_string(i + 1);
    }
  }
}

// The log's word for a control: "bottom_button", "bar_slot_1", "nav_slot_1".
std::string controlKey(Control c) {
  switch (c) {
    case Control::LeftButton:
      return "left_button";
    case Control::RightButton:
      return "right_button";
    case Control::BottomButton:
      return "bottom_button";
    default:
      return isNavSlot(c) ? "nav_slot_" + std::to_string(static_cast<int>(c) - static_cast<int>(Control::NavSlot1) + 1)
                          : "bar_slot_" + std::to_string(static_cast<int>(c) - static_cast<int>(Control::BarSlot1) + 1);
  }
}

}  // namespace

App::ButtonsLayout App::buttonsLayout() const {
  const LineLayout l = layout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  ButtonsLayout b;
  const int pushH = l.tapH(44);
  b.labelRight = kLeft + std::max(Surface::textWidth(bold, "Bar:"), Surface::textWidth(bold, "Slots:"));
  const int pushX = b.labelRight + 12;
  int y = prefsY(72);
  // The bar's layout, the first choice: it decides what follows.
  int x = pushX;
  for (int i = 0; i < kBarLayoutCount; ++i) {
    const int w = Surface::textWidth(f, kLayoutLabels[i]) + 2 * kPushPad;
    b.layoutButton[i] = {x, y, w, pushH};
    x += w;
  }
  y += pushH + l.px(8);
  // The Button Bar's count; the 5-way Nav always has four.
  b.slotsRow = settings_.barLayout == BarLayout::Slots;
  if (b.slotsRow) {
    const int w = std::max(pushH, Surface::textWidth(f, "6") + 2 * kPushPad);
    for (int i = 0; i <= kMaxBarSlots - kMinBarSlots; ++i) b.slotsButton[i] = {pushX + i * w, y, w, pushH};
    y += pushH + l.px(8);
  }
  // Bar: its slots in order, as tiles; the 5-way Nav's control between
  // its second and third.
  y += l.px(8);
  b.barHeading = y;
  y += bold.lineHeight + l.px(4) + 2 + l.px(8);
  const chrome::BarShape bar = barShape();
  b.tiles = bar.count();
  const int cells = b.tiles + (bar.navigator() ? 1 : 0);
  const int tileW = (kWidth - kTileGap * (cells - 1)) / cells;
  int cell = 0;
  for (int i = 0; i < b.tiles; ++i, ++cell) {
    if (bar.navigator() && i == 2) {
      b.navTile = {kLeft + cell * (tileW + kTileGap), y, tileW, kTileH};
      ++cell;
    }
    b.tile[i] = {kLeft + cell * (tileW + kTileGap), y, tileW, kTileH};
    b.tileControl[i] = layoutSlot(bar.layout, i);
  }
  y += kTileH + 4 + tileLabelFont().lineHeight + l.px(12);
  // Side buttons and the bottom button: a row each, its tile at the left.
  const int rowH = std::max(kRowTileH + 4, l.tapH(52));
  b.sideHeading = y;
  y += bold.lineHeight + l.px(4) + 2 + l.px(4);
  for (int i = 0; i < 2; ++i) {
    b.sideRow[i] = {kLeft, y, kWidth, rowH};
    y += rowH;
  }
  y += l.px(12);
  b.bottomHeading = y;
  y += bold.lineHeight + l.px(4) + 2 + l.px(4);
  b.bottomRow = {kLeft, y, kWidth, rowH};
  y += rowH + l.px(8);
  b.homeLine = y;
  b.bottom = y + f.lineHeight + l.px(4);
  return b;
}

std::string App::homeLine() const {
  const Orientation o = orientation();
  if (homeMovedTo_ >= 0) return "Home moved to " + controlPhrase(static_cast<Control>(homeMovedTo_), o) + ".";
  // The controls shown with Home, in the panel's order: the bar's slots,
  // the side buttons, the bottom button.
  std::vector<Control> with;
  const chrome::BarShape bar = barShape();
  for (int i = 0; i < bar.count(); ++i)
    if (settings_.buttons[static_cast<int>(layoutSlot(bar.layout, i))] == ButtonAction::Home)
      with.push_back(layoutSlot(bar.layout, i));
  for (Control c : {Control::LeftButton, Control::RightButton, Control::BottomButton})
    if (settings_.buttons[static_cast<int>(c)] == ButtonAction::Home) with.push_back(c);
  std::string line = "Home is on ";
  for (size_t i = 0; i < with.size(); ++i) {
    if (i > 0) line += i + 1 == with.size() ? " and " : ", ";
    line += controlPhrase(with[i], o);
  }
  line += ".";
  // Too long for the line: the count instead.
  if (Surface::textWidth(fonts::kStandard, line.c_str()) > kWidth)
    line = "Home is on " + std::to_string(with.size()) + " controls.";
  return line;
}

void App::drawButtonsPanel(Surface& s) const {
  const ButtonsLayout b = buttonsLayout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  const Orientation o = orientation();
  const auto labelAt = [&](const Rect& r, const char* text) {
    s.textRight(bold, b.labelRight, r.y + (r.h - bold.lineHeight) / 2, text, kBlack);
  };
  labelAt(b.layoutButton[0], "Bar:");
  chrome::pushButtons(s, b.layoutButton, kLayoutLabels, kBarLayoutCount, static_cast<int>(settings_.barLayout), f);
  if (b.slotsRow) {
    labelAt(b.slotsButton[0], "Slots:");
    chrome::pushButtons(s, b.slotsButton, kSlotCountNames, kMaxBarSlots - kMinBarSlots + 1,
                        settings_.barSlots - kMinBarSlots, f);
  }
  const auto heading = [&](int top, const char* text) {
    s.text(bold, kLeft, top, text, kBlack);
    s.fill({kLeft, top + bold.lineHeight + layout().px(4), kWidth, 2}, kBlack);
  };
  char time[8];
  shownTime(now(nowMs_), time, sizeof(time));
  const chrome::BarState state = barState();
  const auto tile = [&](const Rect& r, ButtonAction a) {
    s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(4), kBlack);
    chrome::actionIcon(s, a, r, time, state);
  };
  heading(b.barHeading, "Bar");
  const Font& small = tileLabelFont();
  for (int i = 0; i < b.tiles; ++i) {
    const ButtonAction a = settings_.buttons[static_cast<int>(b.tileControl[i])];
    tile(b.tile[i], a);
    const std::string name = fitText(small, buttonActionName(a), b.tile[i].w);
    s.textCentered(small, b.tile[i].x, b.tile[i].w, b.tile[i].bottom() + 4, name.c_str(), kBlack);
  }
  if (b.navTile.w > 0) {
    // The 5-way control, where it sits in the bar; it takes no action.
    const Rect& r = b.navTile;
    s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(4), kBlack);
    chrome::navigatorControl(s, r);
    s.textCentered(small, r.x, r.w, r.bottom() + 4, "5-way", kBlack);
  }
  const auto row = [&](const Rect& r, Control c, const char* label) {
    const ButtonAction a = settings_.buttons[static_cast<int>(c)];
    tile({r.x, r.y + (r.h - kRowTileH) / 2, kRowTileW, kRowTileH}, a);
    std::string text = label ? std::string(label) + ": " : std::string();
    text += controlActionName(c, a);
    s.text(f, r.x + kRowTileW + 16, r.y + (r.h - f.lineHeight) / 2, text.c_str(), kBlack);
  };
  heading(b.sideHeading, "Side buttons");
  row(b.sideRow[0], Control::LeftButton, turned(o) ? "Upper" : "Left");
  row(b.sideRow[1], Control::RightButton, turned(o) ? "Lower" : "Right");
  heading(b.bottomHeading, "Bottom button");
  row(b.bottomRow, Control::BottomButton, nullptr);
  // Where Home is: always somewhere, so the line never warns.
  s.text(f, kLeft, b.homeLine, homeLine().c_str(), kBlack);
}

Refresh App::tapButtonsPanel(int x, int y) {
  const ButtonsLayout b = buttonsLayout();
  for (int i = 0; i < kBarLayoutCount; ++i)
    if (b.layoutButton[i].contains(x, y)) return chooseBarLayout(static_cast<BarLayout>(i));
  if (b.slotsRow)
    for (int i = 0; i <= kMaxBarSlots - kMinBarSlots; ++i)
      if (b.slotsButton[i].contains(x, y)) return chooseBarSlots(kMinBarSlots + i);
  // A control: its action list, its chosen action's name over the tile.
  const auto open = [&](Control c, const Rect& r) {
    const Rect anchor = {r.x + prefsDx(), r.y + (r.h - layout().px(30)) / 2 - prefsShift(), 0, 0};
    return openPopup(PopupKind::Button, static_cast<int>(c), anchor);
  };
  for (int i = 0; i < b.tiles; ++i)
    if (b.tile[i].contains(x, y)) return open(b.tileControl[i], b.tile[i]);
  if (b.sideRow[0].contains(x, y)) return open(Control::LeftButton, b.sideRow[0]);
  if (b.sideRow[1].contains(x, y)) return open(Control::RightButton, b.sideRow[1]);
  if (b.bottomRow.contains(x, y)) return open(Control::BottomButton, b.bottomRow);
  return Refresh::None;
}

void App::homeGiven(Control c, const char* why) {
  homeMovedTo_ = static_cast<int>(c);
  log("ui: buttons home_given control=%s why=%s", controlKey(c).c_str(), why);
}

Refresh App::chooseBarLayout(BarLayout l) {
  // The bar changes thickness, so the area changes size: each list keeps
  // its first item, as for the black border, with one full refresh. Never
  // refused: when the controls it shows would have no Home, the bottom
  // button takes it. The other layout's slots keep their actions.
  const Places p = places();
  const SetResult r = setBarLayout(settings_, l);
  if (r == SetResult::Unchanged) return Refresh::None;
  settingsChanged_ = true;
  homeMovedTo_ = -1;
  keepPlaces(p);
  log("ui: bar layout=%s", barLayoutName(l));
  if (r == SetResult::HomeGiven) homeGiven(Control::BottomButton, "bar_layout");
  return fullRefresh();
}

Refresh App::chooseBarSlots(int count) {
  // Fewer slots hide the last ones' actions and keep them. Never refused:
  // when the slots hidden held the only Home, the bottom button takes it.
  const SetResult r = setBarSlots(settings_, count);
  if (r == SetResult::Unchanged) return Refresh::None;
  settingsChanged_ = true;
  homeMovedTo_ = -1;
  log("ui: bar slots=%d", count);
  if (r == SetResult::HomeGiven) homeGiven(Control::BottomButton, "bar_slots");
  return Refresh::Fast;
}

Rect App::buttonsLayoutButtonAt(int i) const {
  if (i < 0 || i >= kBarLayoutCount) return {};
  const Rect r = buttonsLayout().layoutButton[i];
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

Rect App::buttonsSlotsButtonAt(int i) const {
  const ButtonsLayout b = buttonsLayout();
  if (!b.slotsRow || i < 0 || i > kMaxBarSlots - kMinBarSlots) return {};
  const Rect r = b.slotsButton[i];
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

Rect App::buttonsControlAt(Control c) const {
  const ButtonsLayout b = buttonsLayout();
  Rect r = {};
  for (int i = 0; i < b.tiles; ++i)
    if (b.tileControl[i] == c) r = b.tile[i];
  if (c == Control::LeftButton) r = b.sideRow[0];
  if (c == Control::RightButton) r = b.sideRow[1];
  if (c == Control::BottomButton) r = b.bottomRow;
  if (r.w == 0) return {};
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

}  // namespace ui
