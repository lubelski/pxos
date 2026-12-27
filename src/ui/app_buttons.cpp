// The home button, the floating bar and their Preferences
// (docs/without-the-device-bar.md, "The home button and the floating
// bar"; docs/launcher.md, "The Buttons panel" and "The Floating Bar
// panel").
//
// A hold of the home button opens the floating bar over the screen's foot;
// a tap on a slot runs its action, and a tap anywhere else, or another
// hold, closes it. Preferences > Keyboard and Buttons > Side Buttons sets the side buttons, each drawn
// as its action's icon on a tile, and says what the home button does,
// which is set nowhere. Preferences > Screen > Floating Bar sets the bar's slot
// count and each slot's action, on the bar itself as it opens. A tap on a
// control opens its action list (icons and names).

#include <algorithm>
#include <cstdio>
#include <string>

#include "app.h"
#include "fonts.h"

namespace ui {

namespace {

constexpr const char* kSlotCountNames[kMaxFloatSlots - kMinFloatSlots + 1] = {"4", "5", "6"};
// Push buttons: their name and this much either side, and the touch floor
// tall at least.
constexpr int kPushPad = 12;
// A side button's tile is 64 x 48 at the left of its row.
constexpr int kRowTileW = 64, kRowTileH = 48;
constexpr int kLeft = 16, kWidth = 448;  // the form's left edge and width
// The Floating Bar page's line under the bar: how it opens, since nothing
// else on the screen says so.
constexpr const char* kFloatingBarCaption = "Hold the home button to open it.";

}  // namespace

// --- The floating bar ---------------------------------------------------------

Rect App::floatingBarSlotAt(int i) const {
  ButtonAction more[kFloatSlotActionCount];
  const int n = floatMoreShown(more);
  if (!floatingBarOpen() || i < 0 || i > settings_.floatSlots + n) return {};
  return chrome::floatingBarSlotIn(chrome::floatingBarRect(area(), settings_.floatSlots, n), i, settings_.floatSlots);
}

int App::floatMoreShown(ButtonAction out[kFloatSlotActionCount]) const {
  return floatMore_ ? floatMoreActions(settings_, out) : 0;
}

Refresh App::openFloatingBar() {
  // Another hold closes it, as a tap outside does.
  if (overlay_ == Overlay::FloatingBar) return closeOverlay("hold");
  // Import or Restore at work: it ends with its own alert.
  if (overlay_ == Overlay::Busy) {
    log("ui: floating_bar ignored why=busy");
    return Refresh::None;
  }
  // Over a menu or a popup it takes their place, as a tap outside them
  // would close them; a dialog is modal, and keeps the screen, as does a
  // dialog's own popup.
  if ((overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) && popupDialog() == Overlay::None) {
    log("ui: close overlay=%s why=floating_bar", overlay_ == Overlay::Menu ? "menu" : "popup");
  } else if (overlay_ != Overlay::None) {
    log("ui: floating_bar ignored why=dialog");
    return Refresh::None;
  }
  overlay_ = Overlay::FloatingBar;
  floatMore_ = false;
  log("ui: floating_bar open slots=%d", settings_.floatSlots);
  return Refresh::Fast;
}

Refresh App::tapFloatingBar(int x, int y) {
  ButtonAction more[kFloatSlotActionCount];
  const int n = floatMoreShown(more), count = settings_.floatSlots;
  const int slot = chrome::floatingBarSlotAtIn(chrome::floatingBarRect(area(), count, n), x, y, count);
  if (slot < 0) return closeOverlay("tap_outside");
  if (slot == count) {
    // More: its row comes or goes, and the bar stays.
    floatMore_ = !floatMore_;
    log("ui: floating_bar more=%s actions=%d", floatMore_ ? "open" : "closed", floatMoreActions(settings_, more));
    return Refresh::Fast;
  }
  // Past More's last action: the bar's own ground.
  if (slot > count + n) return Refresh::None;
  const ButtonAction a = slot < count ? settings_.buttons[static_cast<int>(floatSlot(slot))] : more[slot - count - 1];
  if (slot < count)
    log("ui: floating_bar slot=%d action=\"%s\"", slot + 1, buttonActionName(a));
  else
    log("ui: floating_bar more action=\"%s\"", buttonActionName(a));
  // The bar goes first, so the action finds the screen as it was before
  // the hold, and what it draws is the screen without the bar. The
  // action's own refresh covers where the bar was, so it is not counted
  // with the closes (refresh.h); an action that draws nothing, such as
  // Light, or one with nothing to do here, still takes the bar away.
  overlay_ = Overlay::None;
  const Refresh r = runAction(a, true);
  return r == Refresh::None ? Refresh::Fast : r;
}

void App::drawFloatingBar(Surface& s) const {
  // In the default font, as the keyboard is, whatever the screen's.
  const UseFont use(*this, settings_.fontFamily, true);
  ButtonAction more[kFloatSlotActionCount];
  const int n = floatMoreShown(more);
  chrome::floatingBarIn(s, chrome::floatingBarRect(area(), settings_.floatSlots, n),
                        &settings_.buttons[static_cast<int>(Control::FloatSlot1)], settings_.floatSlots, barState(),
                        readerFullScreen() && readerDarkPage(), more, n);
}

// --- Preferences > Keyboard and Buttons > Side Buttons ------------------------------------------------------

App::ButtonsLayout App::buttonsLayout() const {
  const LineLayout l = layout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  ButtonsLayout b;
  int y = prefsY(72);
  const int rowH = std::max(kRowTileH + 4, l.tapH(52));
  b.sideHeading = y;
  y += bold.lineHeight + l.px(4) + 2 + l.px(4);
  for (int i = 0; i < 2; ++i) {
    b.sideRow[i] = {kLeft, y, kWidth, rowH};
    y += rowH;
  }
  y += l.px(12);
  b.homeHeading = y;
  y += bold.lineHeight + l.px(4) + 2 + l.px(4);
  // Two lines beside its tile: what a tap does, what a hold does.
  b.homeRow = {kLeft, y, kWidth, std::max(rowH, 2 * f.lineHeight + l.px(8))};
  y += b.homeRow.h + l.px(8);
  b.bottom = y;
  return b;
}

void App::drawButtonsPanel(Surface& s) const {
  const ButtonsLayout b = buttonsLayout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  const Orientation o = orientation();
  const auto heading = [&](int top, const char* text) {
    s.text(bold, kLeft, top, text, kBlack);
    s.fill({kLeft, top + bold.lineHeight + layout().px(4), kWidth, 2}, kBlack);
  };
  const chrome::BarState state = barState();
  const auto tile = [&](const Rect& r, ButtonAction a) {
    s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(4), kBlack);
    chrome::actionIcon(s, a, r, state);
  };
  const auto row = [&](const Rect& r, Control c, const char* label) {
    const ButtonAction a = settings_.buttons[static_cast<int>(c)];
    tile({r.x, r.y + (r.h - kRowTileH) / 2, kRowTileW, kRowTileH}, a);
    const std::string text = std::string(label) + ": " + controlActionName(c, a);
    s.text(f, r.x + kRowTileW + 16, r.y + (r.h - f.lineHeight) / 2, text.c_str(), kBlack);
  };
  heading(b.sideHeading, "Side buttons");
  row(b.sideRow[0], Control::LeftButton, turned(o) ? "Upper" : "Left");
  row(b.sideRow[1], Control::RightButton, turned(o) ? "Lower" : "Right");
  // The home button: always Home, so a tile and what it does, with no
  // action list behind it.
  heading(b.homeHeading, "Home button");
  const Rect& r = b.homeRow;
  tile({r.x, r.y + (r.h - kRowTileH) / 2, kRowTileW, kRowTileH}, ButtonAction::Home);
  const int textX = r.x + kRowTileW + 16, top = r.y + (r.h - 2 * f.lineHeight) / 2;
  s.text(f, textX, top, "Tap: Home", kBlack);
  s.text(f, textX, top + f.lineHeight, "Hold: Floating bar", kBlack);
}

Refresh App::tapButtonsPanel(int x, int y) {
  const ButtonsLayout b = buttonsLayout();
  // A side button: its action list, its chosen action's name over the tile.
  const auto open = [&](Control c, const Rect& r) {
    const Rect anchor = {r.x + prefsDx(), r.y + (r.h - layout().px(30)) / 2 - prefsShift(), 0, 0};
    return openPopup(PopupKind::Button, static_cast<int>(c), anchor);
  };
  if (b.sideRow[0].contains(x, y)) return open(Control::LeftButton, b.sideRow[0]);
  if (b.sideRow[1].contains(x, y)) return open(Control::RightButton, b.sideRow[1]);
  return Refresh::None;
}

// --- Preferences > Screen > Floating Bar -------------------------------------------------

App::FloatingBarLayout App::floatingBarLayout() const {
  const LineLayout l = layout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  FloatingBarLayout b;
  const int pushH = l.tapH(44);
  b.labelRight = kLeft + Surface::textWidth(bold, "Slots:");
  const int pushX = b.labelRight + 12;
  int y = prefsY(72);
  const int w = std::max(pushH, Surface::textWidth(f, "6") + 2 * kPushPad);
  for (int i = 0; i <= kMaxFloatSlots - kMinFloatSlots; ++i) b.slotsButton[i] = {pushX + i * w, y, w, pushH};
  y += pushH + l.px(20);
  // The bar as it opens, the form's width, its height whatever the font.
  b.bar = {kLeft, y, kWidth, chrome::kFloatingBarH};
  y += chrome::kFloatingBarH + l.px(12);
  b.caption = y;
  b.bottom = y + f.lineHeight + l.px(8);
  return b;
}

void App::drawFloatingBarPanel(Surface& s) const {
  const FloatingBarLayout b = floatingBarLayout();
  const Font& bold = fonts::kBold;
  const Font& f = fonts::kStandard;
  const Rect& first = b.slotsButton[0];
  s.textRight(bold, b.labelRight, first.y + (first.h - bold.lineHeight) / 2, "Slots:", kBlack);
  chrome::pushButtons(s, b.slotsButton, kSlotCountNames, kMaxFloatSlots - kMinFloatSlots + 1,
                      settings_.floatSlots - kMinFloatSlots, f);
  {
    // In the default font, as it opens.
    const UseFont use(*this, settings_.fontFamily, true);
    chrome::floatingBarIn(s, b.bar, &settings_.buttons[static_cast<int>(Control::FloatSlot1)], settings_.floatSlots,
                          barState());
  }
  s.text(f, kLeft, b.caption, kFloatingBarCaption, kBlack);
}

Refresh App::tapFloatingBarPanel(int x, int y) {
  const FloatingBarLayout b = floatingBarLayout();
  for (int i = 0; i <= kMaxFloatSlots - kMinFloatSlots; ++i)
    if (b.slotsButton[i].contains(x, y)) return chooseFloatSlots(kMinFloatSlots + i);
  const int slot = chrome::floatingBarSlotAtIn(b.bar, x, y, settings_.floatSlots);
  // More is always there, and holds what the slots do not.
  if (slot < 0 || slot >= settings_.floatSlots) return Refresh::None;
  // The slot's action list, its chosen action's name over the slot's label.
  const Rect r = chrome::floatingBarSlotIn(b.bar, slot, settings_.floatSlots);
  const Rect anchor = {r.x + prefsDx(), r.y + chrome::kFloatingBarLabelY - 4 - prefsShift(), 0, 0};
  return openPopup(PopupKind::Button, static_cast<int>(floatSlot(slot)), anchor);
}

Refresh App::chooseFloatSlots(int count) {
  // Fewer slots hide the last ones' actions and keep them.
  if (setFloatSlots(settings_, count) == SetResult::Unchanged) return Refresh::None;
  settingsChanged_ = true;
  log("ui: floating_bar slots=%d", count);
  return Refresh::Fast;
}

Rect App::floatSlotsButtonAt(int i) const {
  if (!onPanel(PrefsPanel::FloatingBar) || i < 0 || i > kMaxFloatSlots - kMinFloatSlots) return {};
  const Rect r = floatingBarLayout().slotsButton[i];
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

Rect App::buttonsControlAt(Control c) const {
  Rect r = {};
  if (onPanel(PrefsPanel::Buttons)) {
    const ButtonsLayout b = buttonsLayout();
    if (c == Control::LeftButton) r = b.sideRow[0];
    if (c == Control::RightButton) r = b.sideRow[1];
    if (c == Control::BottomButton) r = b.homeRow;  // shown, and set nowhere
  } else if (onPanel(PrefsPanel::FloatingBar) && isFloatSlot(c) && floatSlotIndex(c) < settings_.floatSlots) {
    r = chrome::floatingBarSlotIn(floatingBarLayout().bar, floatSlotIndex(c), settings_.floatSlots);
  }
  if (r.w == 0) return {};
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

}  // namespace ui
