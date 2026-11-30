#include "chrome.h"

#include <algorithm>

#include "fonts.h"
#include "icons.h"

namespace ui::chrome {

namespace {

constexpr int kPickerRight = 465;  // right edge of the title row's picker text
constexpr int kItemH = 60;         // menu and popup rows

// Shadow under a dropdown or popup, the command buttons' own (v0.2 design):
// Gray4 is the tight soft shadow (0 2 4, 30%); Mono is a hard 1-pixel
// shadow right and down.
void boxShadow(Surface& s, const Rect& r) {
  if (s.gray()) {
    s.softShadow(r.x, r.y, r.w, r.h, 0, 0, 2, 4, 0.3f);
  } else {
    s.fill({r.x + 1, r.y + 1, r.w, r.h}, kBlack);
  }
}

int widestItem(const Font& f, const char* const* items, int count) {
  int w = 0;
  for (int i = 0; i < count; ++i) w = std::max(w, Surface::textWidth(f, items[i]));
  return w;
}

// Items in rows of kItemH from 6 px below `top`.
void listItems(Surface& s, const Rect& box, int top, const char* const* items, int count, int selected) {
  for (int i = 0; i < count; ++i) {
    const bool sel = i == selected;
    if (sel) s.fill({box.x + 6, top + 6 + kItemH * i, box.w - 12, kItemH}, kBlack);
    s.text(fonts::kMedium28, box.x + 24, top + 21 + kItemH * i, items[i], sel ? kWhite : kBlack);
  }
}

// A dropdown's items sit where v0.1 put them, in a box from y 54: the box
// now starts 2 px lower, under the rule, and its rows keep their places.
constexpr int kDropdownTop = kTitleH;
constexpr int kDropdownItemsTop = kTitleH - 2;

}  // namespace

int titleTabWidth(const char* title) { return 18 + Surface::textWidth(fonts::kBold30, title) + 18; }

Rect titleTab(Surface& s, const char* title) {
  const int w = titleTabWidth(title);
  s.fillRoundRect(0, 0, w, kTitleH, {0, 16, 0, 0}, kBlack);
  s.text(fonts::kBold30, 18, 11, title, kWhite);
  s.fill({0, 52, kScreenW, 4}, kBlack);
  return {0, 0, w, kTitleH};
}

void chevronDown(Surface& s, float x, float y) { s.fillTriangle(x, y, x + 16, y, x + 8, y + 9, kBlack); }

Rect titlePickerRect(const char* value) {
  const int textX = kPickerRight - Surface::textWidth(fonts::kSemiBold28, value);
  const int left = textX - 29 - 12;
  return {left, 0, kScreenW - left, 52};
}

Rect titlePicker(Surface& s, const char* value) {
  const int textX = kPickerRight - Surface::textWidth(fonts::kSemiBold28, value);
  chevronDown(s, textX - 29, 25);
  s.text(fonts::kSemiBold28, textX, 11, value, kBlack);
  return titlePickerRect(value);
}

void deviceBar(Surface& s, const ButtonAction* slots, int count, const char* time) {
  s.fill({0, kBarY, kScreenW, kScreenH - kBarY}, kBlack);
  const int w = deviceBarSlotW(count);
  for (int i = 0; i < count; ++i) {
    const int left = i * w;
    const float cx = left + w / 2.0f;
    switch (slots[i]) {
      case ButtonAction::Home:
        drawHomeIcon(s, cx);
        break;
      case ButtonAction::Menu:
        drawMenuIcon(s, cx);
        break;
      case ButtonAction::Keyboard:
        drawKeyboardIcon(s, cx);
        break;
      case ButtonAction::Time:
        s.textCentered(fonts::kSemiBold22, left, w, 748, time, kWhite);
        break;
      case ButtonAction::Up:
        drawUpIcon(s, cx);
        break;
      case ButtonAction::Down:
        drawDownIcon(s, cx);
        break;
      case ButtonAction::Scroll:
        drawScrollIcon(s, cx);
        break;
      case ButtonAction::FullRefresh:
        drawFullRefreshIcon(s, cx);
        break;
      case ButtonAction::Nothing:
        break;
    }
  }
}

int deviceBarSlotAt(int x, int y, int count) {
  if (y < kBarY || y >= kScreenH || x < 0 || x >= kScreenW) return -1;
  return std::min(x / deviceBarSlotW(count), count - 1);
}

void scrollBar(Surface& s, int page, int pages) { scrollBar(s, page, pages, kBarY); }

void scrollBar(Surface& s, int page, int pages, int bottom) {
  pages = std::max(pages, 1);
  scrollBarSpan(s, static_cast<float>(page) / pages, 1.0f / pages, bottom);
}

void scrollBarSpan(Surface& s, float start, float size, int bottom) {
  s.fillTriangle(468, 68, 474, 75, 462, 75, kBlack);
  s.fillTriangle(462, bottom - 18, 474, bottom - 18, 468, bottom - 11, kBlack);
  const int kTop = 86, kLen = bottom - 116;
  if (s.gray()) {
    s.fill({466, kTop, 4, kLen}, kLight);
  } else {
    s.checker({467, kTop, 2, kLen}, kBlack, kWhite);
  }
  s.fillRoundRect(461, kTop + kLen * start, 14, kLen * size, Corners::all(3), kBlack);
}

void dottedRule(Surface& s, int x, int y, int w) {
  // The design's rule: 2 px dashes every 6 px, 1.5 px of #999. Mono has no
  // gray, so the dashes are black and 1 px tall there.
  for (int dx = 0; dx + 2 <= w; dx += 6) {
    if (s.gray()) {
      s.fill({x + dx, y - 1, 2, 2}, kLight);
    } else {
      s.fill({x + dx, y, 2, 1}, kBlack);
    }
  }
}

void commandButton(Surface& s, const Rect& r, const char* label, bool primary) {
  constexpr float kR = 12, kBorder = 3;
  if (s.gray()) {
    s.softShadow(r.x, r.y, r.w, r.h, kR, 0, 2, 4, 0.3f);
    if (primary) {
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kLight);
    } else {
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kWhite);
      s.checkerRoundRect(r.x, r.y, r.w, r.h, kR, kLight, kWhite);
    }
  } else {
    s.fillRoundRect(r.x + 1, r.y + 1, r.w, r.h, Corners::all(kR), kBlack);
    s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kWhite);
  }
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kBorder, kBlack);
  s.textCentered(fonts::kSemiBold24, r.x, r.w, r.y + 14, label, kBlack);
}

Rect pickerRowRect(int labelRight, int top, const char* value) {
  return {labelRight + 7, top - 12, 48 + Surface::textWidth(fonts::kMedium26, value) + 12, 56};
}

Rect pickerRow(Surface& s, int labelRight, int top, const char* label, const char* value) {
  s.textRight(fonts::kSemiBold26, labelRight, top, label, kBlack);
  chevronDown(s, labelRight + 19, top + 13);
  s.text(fonts::kMedium26, labelRight + 48, top, value, kBlack);
  return pickerRowRect(labelRight, top, value);
}

void valueRow(Surface& s, int labelRight, int top, const char* label, const char* value) {
  s.textRight(fonts::kSemiBold26, labelRight, top, label, kBlack);
  s.text(fonts::kMedium26, labelRight + 16, top, value, kBlack);
}

void fieldRow(Surface& s, int labelRight, int top, const char* label, const Rect& field, const char* value) {
  s.textRight(fonts::kSemiBold26, labelRight, top, label, kBlack);
  s.strokeRoundRect(field.x, field.y, field.w, field.h, Corners::all(6), 3, s.gray() ? kDark : kBlack);
  s.text(fonts::kMedium26, field.x + 16, top, value, kBlack);
}

void dialogFrame(Surface& s, const Rect& r, const char* title) {
  s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), kWhite);
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), 4, kBlack);
  s.fillRoundRect(r.x, r.y, r.w, 56, {10, 10, 0, 0}, kBlack);
  s.textCentered(fonts::kBold28, r.x, r.w, r.y + 12, title, kWhite);
}

Rect menuTitleRect(const Menu* menus, int count, int i) {
  int x = 12;
  for (int k = 0; k < count; ++k) {
    const int w = Surface::textWidth(fonts::kSemiBold28, menus[k].title) + 40;
    if (k == i) return {x, 0, w, 52};
    x += w;
  }
  return {0, 0, 0, 0};
}

Rect dropdownRect(const Menu* menus, int count, int open) {
  const Rect t = menuTitleRect(menus, count, open);
  const Menu& m = menus[open];
  const int w = std::max(270, widestItem(fonts::kMedium28, m.items, m.count) + 68);
  const int x = std::min(t.x, kScreenW - 8 - w);
  return {x, kDropdownTop, w, kDropdownItemsTop + 12 + kItemH * m.count - kDropdownTop};
}

void menuBar(Surface& s, const Menu* menus, int count, int open) {
  s.fill({0, 0, kScreenW, kTitleH}, kWhite);
  s.fill({0, 52, kScreenW, 4}, kBlack);
  for (int i = 0; i < count; ++i) {
    const Rect t = menuTitleRect(menus, count, i);
    if (i == open) s.fill(t, kBlack);
    s.text(fonts::kSemiBold28, t.x + 20, 11, menus[i].title, i == open ? kWhite : kBlack);
  }
  if (open < 0 || open >= count) return;
  const Rect d = dropdownRect(menus, count, open);
  boxShadow(s, d);
  s.fill(d, kWhite);
  // Left, right and bottom borders; the bar's rule is the top.
  s.fill({d.x, d.y, 3, d.h}, kBlack);
  s.fill({d.right() - 3, d.y, 3, d.h}, kBlack);
  s.fill({d.x, d.bottom() - 3, d.w, 3}, kBlack);
  listItems(s, d, kDropdownItemsTop, menus[open].items, menus[open].count, -1);
}

int dropdownItemAt(const Menu* menus, int count, int open, int x, int y) {
  if (open < 0 || open >= count) return -1;
  const Rect d = dropdownRect(menus, count, open);
  if (!d.contains(x, y)) return -1;
  return popupItemAt({d.x, kDropdownItemsTop, d.w, d.bottom() - kDropdownItemsTop}, menus[open].count, x, y);
}

Rect popupRect(int left, int top, const char* const* items, int count) {
  const int w = std::max(160, widestItem(fonts::kMedium28, items, count) + 68);
  const int h = 12 + kItemH * count;
  const int x = std::max(8, std::min(left, kScreenW - 8 - w));
  const int y = std::max(4, std::min(top, kBarY - 8 - h));
  return {x, y, w, h};
}

void popupList(Surface& s, const Rect& box, const char* const* items, int count, int selected) {
  boxShadow(s, box);
  s.fill(box, kWhite);
  s.strokeRoundRect(box.x, box.y, box.w, box.h, Corners::all(0), 3, kBlack);
  listItems(s, box, box.y, items, count, selected);
}

int popupItemAt(const Rect& box, int count, int x, int y) {
  if (!box.contains(x, y)) return -1;
  const int i = (y - box.y - 6) / kItemH;
  return std::max(0, std::min(i, count - 1));
}

}  // namespace ui::chrome
