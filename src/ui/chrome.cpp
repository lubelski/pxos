#include "chrome.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fonts.h"
#include "icons.h"
#include "marks.h"
#include "text.h"
#include "text_fit.h"

namespace ui::chrome {

namespace {

constexpr int kPickerInset = kTitleValueInset;  // the title row's picker text ends this far in from the area's right edge

// Shadow under a dropdown or popup: Gray4 is the tight soft shadow (0 2 4,
// 30%, v0.2 design); Mono is the box's shape `listShadow()` px right and
// down, hard-edged and from the border on, in black pixels alone, so it only
// darkens what is under it. They are the checkerboard's other half from the
// icons' stipple: white under it comes out stippled and a stippled gray
// black, where in the same half the shadow would not show over the gray.
// Dark (dark()), there is no shadow: where the Mono shadow would fall is
// paper, which shows black, and covers what is under it.
void boxShadow(Surface& s, const Rect& r, const LineLayout& type) {
  if (dark()) {
    const int d = listShadow(type);
    s.fill({r.right(), r.y + d, d, r.h}, kWhite);
    s.fill({r.x + d, r.bottom(), r.w, d}, kWhite);
    return;
  }
  if (s.gray()) {
    s.softShadow(r.x, r.y, r.w, r.h, 0, 0, 2, 4, 0.3f);
    return;
  }
  const int d = listShadow(type);
  s.checkerOdd({r.right(), r.y + d, d, r.h}, kBlack);
  s.checkerOdd({r.x + d, r.bottom(), r.w - d, d}, kBlack);
}

// The box of a list or a menu: its shadow, its border (kListBorder), and
// white inside. A menu has no border at its `top`, where it hangs from the
// title row's rule.
void listFrame(Surface& s, const Rect& r, bool top, const LineLayout& type) {
  constexpr ListBorder b = kListBorder;
  boxShadow(s, r, type);
  // Outside the box: `left` px to the left, `right` to the right and below,
  // and as at the left above when the top has a border.
  const auto around = [&](int left, int right) {
    const int up = top ? left : 0;
    return Rect{r.x - left, r.y - up, left + r.w + right, up + r.h + right};
  };
  if (b.gap > 0) s.fill(around(b.gap, 0), kWhite);
  if (b.stipple > 0) s.checker(around(b.stipple, b.stipple), kBlack, kWhite);
  s.fill(r, kBlack);
  const int up = top ? b.solid : 0;
  s.fill({r.x + b.solid, r.y + up, r.w - 2 * b.solid, r.h - up - b.solid}, kWhite);
}

// A rule across a list, between the row that ends at `y` and the next.
void listRule(Surface& s, int x, int y, int w) {
  constexpr ListBorder b = kListBorder;
  const int top = y - (b.solid + 1) / 2;
  s.fill({x, top, w, b.solid}, kBlack);
  if (b.stipple > 0) s.checker({x, top + b.solid, w, b.stipple}, kBlack, kWhite);
}

int widestItem(const Font& f, const char* const* items, int count) {
  int w = 0;
  for (int i = 0; i < count; ++i) w = std::max(w, Surface::textWidth(f, items[i]));
  return w;
}

// Items in rows of `itemH` (kItemH, or a compact list's) from 6 px below
// `top`, in columns of `rows` items, each column `box.w / columns` wide.
void listItems(Surface& s, const Rect& box, int top, const char* const* items, int count, int selected,
               int rows, int itemH, const Font* const* itemFonts, const LineLayout& type,
               const PopupIcons& icons = {}) {
  const int columns = (count + rows - 1) / rows;
  const int colW = box.w / columns;
  // The text in the row's middle: 15 px into a 60 px row at Classic's line.
  const int textDown = 6 + type.popupTextTop(itemH);
  for (int i = 0; i < count; ++i) {
    const bool sel = i == selected;
    const int x = box.x + colW * (i / rows), r = i % rows;
    const int rowTop = top + 6 + itemH * r;
    if (sel) s.fill({x + 6, rowTop, colW - 12, itemH}, kBlack);
    int textX = x + type.px(24);
    if (icons.actions) {
      // The action's tile, as the bar shows it; on the chosen row, whose
      // black it shares, outlined in white.
      const Rect t = {x + 8, rowTop + (itemH - kIconTileH) / 2, kIconTileW, kIconTileH};
      s.fillRoundRect(t.x, t.y, t.w, t.h, Corners::all(3), kBlack);
      if (sel) s.strokeRoundRect(t.x + 2, t.y + 2, t.w - 4, t.h - 4, Corners::all(2), 2, kWhite);
      actionIcon(s, icons.actions[i], t, icons.state);
      textX = t.right() + 6;
    }
    // Every family's caps sit at the same height from a text's top, so an
    // item in another family's font keeps its place in the row.
    const Font& f = itemFonts ? *itemFonts[i] : fonts::kStandard;
    s.text(f, textX, top + textDown + itemH * r, items[i], sel ? kWhite : kBlack);
  }
}

// A dropdown's items sit where v0.1 put them, in a box from y 54: the box
// now starts under the rule (y 55 in Classic's row, the rule being 3 px),
// and its rows keep their places. Both follow the title row's height.
int dropdownTop(const TitleRow& row) { return row.h - 4 + kTitleRuleH; }
int dropdownItemsTop(const TitleRow& row) { return row.h - 2; }

const Font& titleBold(const TitleRow& row) { return row.bold ? *row.bold : fonts::kBold; }

}  // namespace

int titleTabWidth(const char* title, bool figures, const TitleRow& row) {
  const Font& f = titleBold(row);
  const int w = figures ? Surface::textFiguresWidth(f, title) : Surface::textWidth(f, title);
  return 18 + w + 18;
}

Rect titleTab(Surface& s, const char* title, Size area, bool figures, const TitleRow& row) {
  const Font& f = titleBold(row);
  const int w = titleTabWidth(title, figures, row);
  // Plain, black on white, as the rest of the row; the rule stops a row
  // short of the row's foot, that row paper under it (kTitleRuleH).
  if (figures) {
    s.textFigures(f, 18, row.textTop, title, kBlack);
  } else {
    s.text(f, 18, row.textTop, title, kBlack);
  }
  s.fill({0, row.h - 4, area.w, kTitleRuleH}, kBlack);
  return {0, 0, w, row.h};
}

Rect launcherBarRect(Size area) {
  return {kLauncherBarInset, kLauncherBarInset, area.w - 2 * kLauncherBarInset, kLauncherBarH};
}

namespace {

// The pill's text and its least and most widths.
constexpr int kPillPad = 20, kPillMinW = 88, kPillMaxW = 200, kPillH = 28;
const Font& pillFont() { return fonts::compact::kBold; }

}  // namespace

Rect launcherCategoryPill(const char* category, Size area) {
  const Rect bar = launcherBarRect(area);
  const int w = std::max(kPillMinW, std::min(kPillMaxW, Surface::textWidth(pillFont(), category) + 2 * kPillPad));
  return {bar.right() - 6 - w, bar.y + (kLauncherBarH - kPillH) / 2, w, kPillH};
}

Rect launcherCategoryTap(const char* category, Size area) {
  const Rect pill = launcherCategoryPill(category, area);
  return {pill.x - 8, 0, area.w - (pill.x - 8), kLauncherTop};
}

void launcherBar(Surface& s, const LauncherBar& b, Size area) {
  const Rect bar = launcherBarRect(area);
  const Corners corners = Corners::all(kLauncherBarRadius);
  // White with a 1 px border; no shadow since 2026-12-25 (owner: "let's nix
  // the shadow").
  s.fillRoundRect(bar.x, bar.y, bar.w, bar.h, corners, kWhite);
  s.strokeRoundRect(bar.x, bar.y, bar.w, bar.h, corners, 1, kBlack);
  const int mid = bar.y + kLauncherBarH / 2;
  // The time in Compact's Bold, its figures in cells so it keeps its width
  // from minute to minute; am or pm 3 px after it in Glance, on its
  // baseline, bold (owner, 2026-12-25: "let's bold the am/pm"). Glance has
  // one weight, so its bold is the text drawn twice, the second time 1 px
  // to the right: 2 px stems across, 1 px down.
  const Font& time = fonts::compact::kBold;
  const Font& half = fonts::kGlance;
  const int timeTop = mid - time.lineHeight / 2;
  int x = bar.x + 14;
  s.textFigures(time, x, timeTop, b.time, kBlack);
  x += Surface::textFiguresWidth(time, b.time);
  if (b.ampm && *b.ampm) {
    x += 3;
    const int top = timeTop + time.ascent - half.ascent;
    s.text(half, x, top, b.ampm, kBlack);
    s.text(half, x + 1, top, b.ampm, kBlack);
    x += Surface::textWidth(half, b.ampm) + 1;
  }
  // The battery 10 px on.
  x = drawBatteryTank(s, x + 10, b.batteryPercent, b.charging, mid);
  // The category's pill at the right, and the Wi-Fi fan 12 px left of it.
  const Rect pill = launcherCategoryPill(b.category, area);
  s.strokeRoundRect(pill.x, pill.y, pill.w, pill.h, Corners::all(4), 1, kBlack);
  const std::string name = fitted(pillFont(), b.category, pill.w - 2 * 8);
  s.textCentered(pillFont(), pill.x, pill.w, pill.y + (pill.h - pillFont().lineHeight) / 2, name.c_str(), kBlack);
  const int fanX = pill.x - 12 - kWifiFanW / 2;
  // The fan is 18 px tall from its outer band's top to the dot's foot:
  // centered, its foot 9 px under the middle.
  drawWifiFan(s, fanX, mid + 9, b.wifi == WifiLook::Joined ? b.wifiBands : 0, b.wifi == WifiLook::Off);
  // A note in the room between (Developer Mode's build id), cut to end
  // 12 px before the fan.
  if (b.note && *b.note) {
    const int left = x + 12, room = fanX - kWifiFanW / 2 - 12 - left;
    if (room > 0)
      s.text(half, left, mid - half.lineHeight / 2, fitted(half, b.note, room).c_str(), kBlack);
  }
}

void checkBox(Surface& s, const Rect& r, bool ticked) {
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(4), 3, kBlack);
  if (!ticked) return;
  const float k = r.w / 28.0f;
  const float pts[] = {r.x + 6 * k, r.y + 14 * k, r.x + 12 * k, r.y + 20 * k, r.x + 22 * k, r.y + 7 * k};
  s.polyline(pts, 3, 3, kBlack);
}

void chevronDown(Surface& s, float x, float y) { s.fillTriangle(x, y, x + 16, y, x + 8, y + 9, kBlack); }

Rect titlePickerRect(const char* value, Size area, const TitleRow& row) {
  const int textX = area.w - kPickerInset - Surface::textWidth(titleBold(row), value);
  const int left = textX - 29 - 12;
  return {left, 0, area.w - left, row.h - 4};
}

Rect titlePicker(Surface& s, const char* value, Size area, const TitleRow& row) {
  const Font& f = titleBold(row);
  const int textX = area.w - kPickerInset - Surface::textWidth(f, value);
  // The chevron 3 px below the band's middle: y 25 in Classic's row.
  chevronDown(s, textX - 29, row.mid - 3);
  s.text(f, textX, row.textTop, value, kBlack);
  return titlePickerRect(value, area, row);
}

void titleValue(Surface& s, const char* value, Size area, const TitleRow& row) {
  const Font& f = titleBold(row);
  s.text(f, area.w - kPickerInset - Surface::textWidth(f, value), row.textTop, value, kBlack);
}

Rect floatingBarRect(Size area, int count, int more) {
  const int w = std::min(kFloatingBarMaxW, area.w - 2 * kFloatingBarMargin);
  const int cols = count + 1, h = kFloatingBarH * (1 + (more + cols - 1) / cols);
  return {(area.w - w) / 2, area.h - kFloatingBarMargin - h, w, h};
}

Rect floatingBarSlotIn(const Rect& b, int i, int count) {
  // Equal columns across the bar, the last taking what the division leaves;
  // rows from the foot up.
  const int cols = count + 1, w = b.w / cols, c = i % cols;
  return {b.x + c * w, b.bottom() - (i / cols + 1) * kFloatingBarH, c == cols - 1 ? b.w - c * w : w, kFloatingBarH};
}

int floatingBarSlotAtIn(const Rect& b, int x, int y, int count) {
  if (!b.contains(x, y)) return -1;
  const int cols = count + 1;
  return (b.bottom() - 1 - y) / kFloatingBarH * cols + std::min((x - b.x) / (b.w / cols), cols - 1);
}

void pushButtons(Surface& s, const Rect* r, const char* const* names, int count, int selected, const Font& f) {
  for (int i = 0; i < count; ++i) {
    const Rect& b = r[i];
    const bool sel = i == selected;
    if (sel) {
      s.fill(b, kBlack);
    } else {
      // Neighbours share their 2 px edge, as Task Details' priorities do.
      s.strokeRoundRect(b.x, b.y, b.w + (i < count - 1 ? 2 : 0), b.h, Corners::all(0), 2, kBlack);
    }
    s.textCentered(f, b.x, b.w, b.y + (b.h - f.lineHeight) / 2, names[i], sel ? kWhite : kBlack);
  }
}

void floatingBarIn(Surface& s, const Rect& b, const ButtonAction* slots, int count, const BarState& state,
                   bool onBlack, const ButtonAction* more, int moreCount) {
  s.fillRoundRect(b.x, b.y, b.w, b.h, Corners::all(kFloatingBarRadius), kBlack);
  if (dark() || onBlack) s.strokeRoundRect(b.x, b.y, b.w, b.h, Corners::all(kFloatingBarRadius), 1, kWhite);
  // Seven columns are 65 px, and Compact's "Keyboard" is 64: Glance there.
  const bool narrow = count >= kMaxFloatSlots;
  const Font& compact = *fonts::family(FontFamily::Compact).standard;
  const Font& label = narrow ? fonts::kGlance : compact;
  const int labelY = kFloatingBarLabelY + (compact.lineHeight - label.lineHeight) / 2;
  // The keyboard's chevron points down, toward the keyboard's place, held
  // either way: the bar lies along the foot as the reader holds it.
  BarState upright = state;
  upright.held = Orientation::Upright;
  for (int i = 0; i <= count + moreCount; ++i) {
    const Rect r = floatingBarSlotIn(b, i, count);
    if (i == count) {
      const Rect icon = floatingBarIconIn(r);
      drawMoreIcon(s, icon.x + icon.w / 2.0f, icon.y + icon.h / 2.0f);
      s.textCentered(label, r.x, r.w, r.y + labelY, "More", kWhite);
      continue;
    }
    const ButtonAction a = i < count ? slots[i] : more[i - count - 1];
    // The icon in the slot's upper part, with the 68 px every icon keeps
    // inside (icons.h), its label under it.
    actionIcon(s, a, floatingBarIconIn(r), a == ButtonAction::Keyboard ? upright : state);
    s.textCentered(label, r.x, r.w, r.y + labelY, controlActionName(Control::FloatSlot1, a), kWhite);
  }
  // invertRoundRect() takes the surface's own coordinates, not shifted ones.
  if (dark()) s.invertRoundRect(b.x + s.shiftX(), b.y + s.shiftY(), b.w, b.h, kFloatingBarRadius);
}

void actionIcon(Surface& s, ButtonAction a, const Rect& r, const BarState& state) {
  const Orientation o = state.held;
  const float cx = r.x + r.w / 2.0f, cy = r.y + r.h / 2.0f;
  switch (a) {
    case ButtonAction::Home:
      drawHomeIcon(s, cx, cy);
      break;
    case ButtonAction::Menu:
      drawMenuIcon(s, cx, cy);
      break;
    case ButtonAction::Keyboard:
      drawKeyboardIcon(s, cx, cy, o, state.keyboardOpen);
      break;
    case ButtonAction::Up:
      drawUpIcon(s, cx, cy);
      break;
    case ButtonAction::Down:
      drawDownIcon(s, cx, cy);
      break;
    case ButtonAction::FullRefresh:
      drawFullRefreshIcon(s, cx, cy);
      break;
    case ButtonAction::Rotation:
      drawRotationIcon(s, cx, cy, o, state.rotatesTo);
      break;
    case ButtonAction::Light:
      drawLightIcon(s, cx, cy);
      break;
    case ButtonAction::DarkMode:
      drawDarkModeIcon(s, cx, cy);
      break;
    case ButtonAction::Time:  // no longer offered (settings.h)
    case ButtonAction::Scroll:
    case ButtonAction::Esc:
    case ButtonAction::Nothing:
      break;
  }
}

void scrollBar(Surface& s, int page, int pages, int bottom, int areaW, int top) {
  pages = std::max(pages, 1);
  scrollBarSpan(s, static_cast<float>(page) / pages, 1.0f / pages, bottom, areaW, top);
}

namespace {
// PxOS's thin bar: arrowheads 12 px across and 7 tall, their tips 12 px in
// from the bar's top and 11 from its bottom; the rail 30 px in; a 4 px
// thumb (marks.h draws it). Until
// 2026-12-01: a 4 px light track (Mono, 2 px dotted) and a 14 px black
// thumb.
constexpr marks::ScrollBarShape kThinBar = {6, 12, 11, 7, 0, 30, 4, kScrollThumbMinH};
void scrollBarAt(Surface& s, float start, float size, int top, int bottom, int ci) {
  marks::scrollBar(s, start, size, top, bottom, ci, kThinBar);
}
}  // namespace

void scrollBarSpan(Surface& s, float start, float size, int bottom, int areaW, int top) {
  // Upright the bar's middle is x 468, 12 px in from the area's edge.
  scrollBarAt(s, start, size, top, bottom, areaW - 12);
}

void scrollBarIn(Surface& s, int page, int pages, int top, int bottom, int cx) {
  pages = std::max(pages, 1);
  scrollBarAt(s, static_cast<float>(page) / pages, 1.0f / pages, top, bottom, cx);
}

void wideScrollBar(Surface& s, const WideBar& b) {
  s.fill(b.all, kWhite);
  s.fill(b.line, kBlack);
  // Behind the handle, what the thin bar has behind its thumb.
  marks::scrollTrack(s, b.all.y, b.all.bottom(), b.middle, kThinBar);
  // The handle and its caret, black, then white inside both: one outline,
  // open where the caret leaves the handle. The caret's sides are at 45
  // degrees, so each row of it is a pixel longer than the last.
  const Rect &h = b.handle, &c = b.caret;
  constexpr int w = kScrollOutlineW;
  constexpr int wAcross = (w * 141 + 50) / 100;  // the outline's width along a row of the caret
  const auto rowLength = [&](int i) { return std::min(i + 1, c.h - i); };
  s.fillRoundRect(h.x, h.y, h.w, h.h, Corners::all(kScrollHandleRadius), kBlack);
  for (int i = 0; i < c.h; ++i) s.fill({c.x, c.y + i, rowLength(i), 1}, kBlack);
  s.fillRoundRect(h.x + w, h.y + w, h.w - 2 * w, h.h - 2 * w, Corners::all(kScrollHandleRadius - w), kWhite);
  for (int i = 0; i < c.h; ++i) s.fill({c.x - w, c.y + i, rowLength(i) - wAcross + w, 1}, kWhite);
  for (int i = -1; i <= 1; ++i)
    s.fill({h.x + (h.w - kScrollGripW) / 2, h.y + h.h / 2 + i * kScrollGripPitch - kScrollGripLineH / 2, kScrollGripW,
            kScrollGripLineH},
           kBlack);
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

void emptyState(Surface& s, const Rect& room, const char* what, const char* then, const LineLayout& type) {
  const std::string more = then ? then : "";
  std::vector<TextLine> lines;
  if (!more.empty()) {
    int w = room.w - 2 * type.px(24);
    wrapText(fonts::kStandard, more, w, lines);
    // On as many lines as it takes, and those of a length: no word or two
    // left over on the last.
    for (std::vector<TextLine> even; lines.size() > 1 && w > 4; std::swap(lines, even)) {
      wrapText(fonts::kStandard, more, w -= 4, even);
      if (even.size() > lines.size()) break;
    }
  }
  const int pitch = type.line + type.px(3), gap = lines.empty() ? 0 : type.px(9);
  int y = room.y + (room.h - pitch * (1 + static_cast<int>(lines.size())) - gap) / 2;
  s.textCentered(fonts::kBold, room.x, room.w, y, what, kBlack);
  y += pitch + gap;
  for (const TextLine& l : lines) {
    std::string line = more.substr(static_cast<size_t>(l.start), static_cast<size_t>(l.end - l.start));
    while (!line.empty() && line.back() == ' ') line.pop_back();
    s.textCentered(fonts::kStandard, room.x, room.w, y, line.c_str(), kBlack);
    y += pitch;
  }
}

void lightRule(Surface& s, int x, int y, int w, int every) {
  if (s.gray()) every /= 2;
  for (int dx = 0; dx < w; ++dx) {
    const int col = x + dx + s.shiftX();
    if ((col % every + every) % every == 0) s.fill({x + dx, y, 1, 1}, s.gray() ? kLight : kBlack);
  }
}

void divider(Surface& s, const Rect& r) {
  if (s.gray()) {
    s.fill(r, kLight);
  } else {
    s.checker(r, kBlack, kWhite);
  }
}

namespace {

// How far a chamfer cuts into row `j` of a corner, counted from the edge
// it sits on: `c` at the edge, nothing from that far in.
int chamferInset(int j, int c = kButtonChamfer) { return j < c ? c - j : 0; }

// The chamfered shape filled with `tone`, row by row.
void fillChamfered(Surface& s, const Rect& r, uint8_t tone, int c = kButtonChamfer) {
  for (int j = 0; j < r.h; ++j) {
    const int in = chamferInset(std::min(j, r.h - 1 - j), c);
    s.fill({r.x + in, r.y + j, r.w - 2 * in, 1}, tone);
  }
}

// The 2 px border: the top and bottom two rows whole between the cuts;
// down the sides, from the cut's edge to kButtonBorder past where the cut
// would be, so each row of a cut holds two pixels, as the sides do.
void strokeChamfered(Surface& s, const Rect& r, uint8_t tone) {
  constexpr int t = kButtonBorder, c = kButtonChamfer;
  for (int j = 0; j < r.h; ++j) {
    const int k = std::min(j, r.h - 1 - j);
    const int in = chamferInset(k);
    if (k < t) {
      s.fill({r.x + in, r.y + j, r.w - 2 * in, 1}, tone);
      continue;
    }
    const int w = std::max(t, c + t - k) - in;
    s.fill({r.x + in, r.y + j, w, 1}, tone);
    s.fill({r.right() - in - w, r.y + j, w, 1}, tone);
  }
}

}  // namespace

void buttonBorder(Surface& s, const Rect& r) { strokeChamfered(s, r, kBlack); }

void commandButton(Surface& s, const Rect& r, const char* label, bool primary, const LineLayout& type) {
  // No shadow: the border is the same weight on every side (owner,
  // 2026-12-05). Until then Mono drew a hard 1 px shadow below and to the
  // right, and Gray4 a soft one, which read as a heavier bottom and right
  // edge.
  // Every button white, primary or not, with the one 1 px border pickers
  // and fields share (owner, 2026-12-08: "pickers and buttons should all
  // use the same 1px border"; fills punted). So a primary button looks as
  // the others do for now. Until then the primary was stippled (round 2) or
  // light gray in Gray4 with the others checkered.
  (void)primary;
  const int textTop = r.y + type.buttonTextTop();
  fillChamfered(s, r, kWhite);
  buttonBorder(s, r);
  s.textCentered(fonts::kStandard, r.x, r.w, textTop, label, kBlack);
}

const Font& actionLabelFont() { return fonts::kGlance; }

std::string actionLabel(const char* label) {
  std::string out;
  for (const char* p = label; *p; ++p) {
    if (std::strncmp(p, "\xE2\x80\xA6", 3) == 0) {
      out += "...";
      p += 2;
    } else {
      out += *p;
    }
  }
  return out;
}

int actionLabelTop(int top, int h) {
  const Font& f = actionLabelFont();
  return top + (h - f.caps + 1) / 2 - (f.ascent - f.caps);
}

void actionButton(Surface& s, const Rect& r, const char* label) {
  fillChamfered(s, r, kWhite);
  buttonBorder(s, r);
  s.textCentered(actionLabelFont(), r.x, r.w, actionLabelTop(r.y, r.h), actionLabel(label).c_str(), kBlack);
}

namespace {

// The toggle's white ring, between its border and the black block: wide
// enough to read on the panel as space, not as a border's thickness.
constexpr int kToggleRing = 5;
// The block's cut corners: smaller than the frame's, as it sits inside it.
constexpr int kToggleChamfer = 3;
constexpr int kToggleH = 48, kToggleMinH = 36;  // Classic's height; the least at any line
constexpr int kTogglePad = 16;                  // Classic's, each side of the wider word

}  // namespace

Size toggleSize(const LineLayout& type, const char* const* words) {
  int w = 0;
  for (int i = 0; i < 2; ++i) w = std::max(w, Surface::textWidth(fonts::kStandard, words[i]));
  const int edge = kButtonBorder + kToggleRing;
  return {2 * (edge + w + 2 * type.px(kTogglePad)), std::max(type.px(kToggleH), kToggleMinH)};
}

Rect toggleBlock(const Rect& frame, int word) {
  const int edge = kButtonBorder + kToggleRing, w = (frame.w - 2 * edge) / 2;
  return {frame.x + edge + word * w, frame.y + edge, w, frame.h - 2 * edge};
}

void toggle(Surface& s, const Rect& frame, int selected, const char* const* words) {
  fillChamfered(s, frame, kWhite);
  buttonBorder(s, frame);
  fillChamfered(s, toggleBlock(frame, selected), kBlack, kToggleChamfer);
  // The words' capitals in the frame's middle.
  const Font& f = fonts::kStandard;
  const Glyph* cap = findGlyph(f, 'H');
  const int top = cap ? frame.y + (frame.h - cap->h) / 2 - f.ascent - cap->top : frame.y + (frame.h - f.lineHeight) / 2;
  for (int i = 0; i < 2; ++i) {
    const Rect half = toggleBlock(frame, i);
    s.textCentered(f, half.x, half.w, top, words[i], i == selected ? kWhite : kBlack);
  }
}

Rect rowButton(const LineLayout& type, int x, int top, int h, const int* widths, const char* const* labels, int i,
               int gap) {
  int left = x;
  for (int k = 0;; ++k) {
    const int w = type.buttonW(widths[k], Surface::textWidth(fonts::kStandard, labels[k]));
    if (k == i) return {left, top, w, h};
    left += w + type.buttonGap(gap);
  }
}

Rect pickerRowRect(int labelRight, int top, const char* value, const LineLayout& type) {
  return fieldRect(labelRight + 7, top, 48 + Surface::textWidth(fonts::kStandard, value) + 12, type);
}

Rect pickerRow(Surface& s, int labelRight, int top, const char* label, const char* value, const LineLayout& type) {
  s.textRight(fonts::kBold, labelRight, top, label, kBlack);
  chevronDown(s, labelRight + 19, top + type.px(13));
  s.text(fonts::kStandard, labelRight + 48, top, value, kBlack);
  return pickerRowRect(labelRight, top, value, type);
}

void formPickerRow(Surface& s, int top, const Rect& box, const char* value, const LineLayout& type) {
  s.text(fonts::kStandard, box.x + 16, top, value, kBlack);
  // The one 1 px border buttons and fields share, the chevron at its
  // right end.
  buttonBorder(s, box);
  chevronDown(s, box.right() - type.px(16) - 16, top + type.px(13));
}

void opensMark(Surface& s, int right, int cy) {
  const float xy[] = {right - 8.0f, cy - 8.0f, right - 1.0f, static_cast<float>(cy), right - 8.0f, cy + 8.0f};
  s.polyline(xy, 3, 3, kBlack);
}

void opensRow(Surface& s, int left, int right, int top, const Font& nameFont, const char* name, const char* value) {
  const Font& f = fonts::kStandard;
  // The chevron's middle on the name's capitals'.
  const Glyph* cap = findGlyph(nameFont, 'H');
  const int cy = top + (cap ? nameFont.ascent + cap->top + cap->h / 2 : nameFont.lineHeight / 2);
  opensMark(s, right, cy);
  const int nameEnd = s.text(nameFont, left, top, fitted(nameFont, name, right - kOpensMarkRoom - left).c_str(), kBlack);
  if (!value || !*value) return;
  const int valueRight = right - kOpensMarkRoom;
  // Whole or not at all: a value cut short ("QW…") says less than none.
  if (Surface::textWidth(f, value) > valueRight - nameEnd - 24) return;
  s.textRight(f, valueRight, top, value, kBlack);
}

void valueRow(Surface& s, int labelRight, int top, const char* label, const char* value) {
  s.textRight(fonts::kBold, labelRight, top, label, kBlack);
  s.text(fonts::kStandard, labelRight + 16, top, value, kBlack);
}

void fieldRow(Surface& s, int labelRight, int top, const char* label, const Rect& field, const char* value) {
  s.textRight(fonts::kBold, labelRight, top, label, kBlack);
  // The buttons' border, so a field that opens a picker or a page reads as
  // the same weight as the buttons beside it (owner, 2026-12-08). Until
  // then it was a 3 px rounded frame, dark gray in Gray4.
  buttonBorder(s, field);
  s.text(fonts::kStandard, field.x + 16, top, value, kBlack);
}

void alertMark(Surface& s, int x, int y, int d, bool question) {
  s.strokeEllipse(x, y, d, d, 4, kBlack);
  // A 20 x 32 mark, its stem and dot on the circle's middle.
  const int gx = x + d / 2 - 10, gy = y + (d - 32) / 2;
  if (question) {
    s.fill({gx + 3, gy, 14, 6}, kBlack);       // the top
    s.fill({gx, gy + 3, 6, 6}, kBlack);        // its left end
    s.fill({gx + 14, gy + 3, 6, 10}, kBlack);  // the right side
    s.fill({gx + 7, gy + 11, 10, 6}, kBlack);  // turning in
    s.fill({gx + 7, gy + 14, 6, 8}, kBlack);   // the stem
  } else {
    s.fill({gx + 7, gy, 6, 22}, kBlack);
  }
  s.fill({gx + 7, gy + 26, 6, 6}, kBlack);  // the dot
}

Rect dialogPlace(Size area, int h, const LineLayout& type, int kbTop, int w) {
  if (w <= 0) w = dialogWidth(area, type);
  const int m = dialogMargin(type);
  // The box and its shadow centered across the area: the margin at each
  // side when the dialog is as wide as it may be.
  const int x = (area.w - w - dialogShadow(type)) / 2;
  int foot = area.h - m;
  if (kbTop >= 0 && kbTop - m - h >= kDialogMinTop) foot = kbTop - m;
  else if (foot - h < kDialogMinTop) foot = std::min(area.h - kDialogMinTop, kDialogMinTop + h);
  const int y = std::max(kDialogMinTop, std::min(dialogTop(type), foot - h));
  return {x, y, w, h};
}

int dialogRoom(Size area, const LineLayout& type, int kbTop) {
  const int foot = (kbTop >= 0 ? kbTop : area.h) - dialogMargin(type);
  return foot - dialogTop(type);
}

int dialogMostH(Size area, const LineLayout& type, int kbTop) {
  const int foot = kbTop >= 0 ? kbTop - dialogMargin(type) : area.h - kDialogMinTop;
  return foot - kDialogMinTop;
}

// The title on a black band, centered, white, as dialogs were until
// 2026-12-27; false, the title on paper at the left with a rule under it,
// as an app's title row is. The owner chose between the two from the
// mockup's round without a word on this one, so it is kept one switch away.
constexpr bool kDialogTitleBand = false;

void dialogFrame(Surface& s, const Rect& r, const char* title, const LineLayout& type, bool buttons) {
  const int d = dialogShadow(type);
  constexpr int b = kDialogBorder;
  if (dark()) {
    // Black on black would not show: a margin of paper all round instead.
    s.fill({r.x - d, r.y - d, r.w + 2 * d, r.h + 2 * d}, kWhite);
  } else {
    s.fill({r.x + d, r.y + d, r.w, r.h}, kBlack);
  }
  s.fill(r, kBlack);
  s.fill({r.x + b, r.y + b, r.w - 2 * b, r.h - 2 * b}, kWhite);
  const int titleH = type.dialogTitleH();
  if (kDialogTitleBand && !dark()) {
    s.fill({r.x, r.y, r.w, titleH}, kBlack);
    s.textCentered(fonts::kBold, r.x, r.w, r.y + type.dialogTitleTop(), title, kWhite);
  } else {
    s.text(fonts::kBold, r.x + type.px(16), r.y + type.dialogTitleTop(), title, kBlack);
    s.fill({r.x, r.y + titleH - kDialogRuleH, r.w, kDialogRuleH}, kBlack);
  }
  if (buttons) s.fill({r.x, DialogBox{r, type}.buttonRuleTop(), r.w, kDialogRuleH}, kBlack);
}

void dialogButton(Surface& s, const Rect& r, const char* label, bool isDefault, const LineLayout& type) {
  if (!isDefault) return commandButton(s, r, label, false, type);
  fillChamfered(s, r, kBlack);
  s.textCentered(fonts::kStandard, r.x, r.w, r.y + type.buttonTextTop(), label, kWhite);
}

Rect DialogBox::buttonOf(const int* widths, const char* const* labels, int n, int i, int gap) const {
  if (i < 0 || i >= n) return {};
  // Each button's width, Classic's scaled and widened for its label, and
  // the least it can take: its label with buttonPad() either side.
  int w[kDialogMaxButtons], least[kDialogMaxButtons], sum = 0, sumLeast = 0;
  for (int k = 0; k < n; ++k) {
    const int label = Surface::textWidth(fonts::kStandard, labels[k]);
    w[k] = type.buttonW(widths[k], label);
    least[k] = label + 2 * type.buttonPad();
    sum += w[k], sumLeast += least[k];
  }
  // A row too wide for the dialog less its margins closes its gaps to no
  // less than 8 px (Classic's), then narrows its buttons, the widest
  // first, to no less than their labels need.
  const int room = r.w - 2 * type.px(16);
  int g = type.buttonGap(gap);
  if (n > 1 && sum + (n - 1) * g > room) g = std::max(type.px(8), (room - sum) / (n - 1));
  for (int over = sum + (n - 1) * g - room; over > 0 && sum > sumLeast; --over) {
    int widest = 0;
    for (int k = 1; k < n; ++k)
      if (w[k] - least[k] > w[widest] - least[widest]) widest = k;
    if (w[widest] == least[widest]) break;
    --w[widest], --sum;
  }
  int right = r.right() - type.px(16);
  for (int k = 0; k < i; ++k) right -= w[k] + g;
  return {right - w[i], buttonTop(), w[i], type.buttonH()};
}

Rect menuTitleRect(const Menu* menus, int count, int i, const TitleRow& row) {
  int x = 12;
  for (int k = 0; k < count; ++k) {
    const int w = Surface::textWidth(titleBold(row), menus[k].title) + 40;
    if (k == i) return {x, 0, w, row.h - 4};
    x += w;
  }
  return {0, 0, 0, 0};
}

Rect dropdownRect(const Menu* menus, int count, int open, Size area, const TitleRow& row) {
  const Rect t = menuTitleRect(menus, count, open, row);
  const Menu& m = menus[open];
  const int w = std::max(row.type.px(270), widestItem(fonts::kStandard, m.items, m.count) + row.type.px(68));
  const int x = std::min(t.x, area.w - 8 - w);
  return {x, dropdownTop(row), w, dropdownItemsTop(row) + 12 + row.type.popupItemH() * m.count - dropdownTop(row)};
}

void menuBar(Surface& s, const Menu* menus, int count, int open, Size area, const TitleRow& row) {
  s.fill({0, 0, area.w, row.h}, kWhite);
  s.fill({0, row.h - 4, area.w, kTitleRuleH}, kBlack);
  for (int i = 0; i < count; ++i) {
    const Rect t = menuTitleRect(menus, count, i, row);
    if (i == open) s.fill(t, kBlack);
    s.text(titleBold(row), t.x + 20, row.textTop, menus[i].title, i == open ? kWhite : kBlack);
  }
  if (open < 0 || open >= count) return;
  const Rect d = dropdownRect(menus, count, open, area, row);
  listFrame(s, d, false, row.type);
  listItems(s, d, dropdownItemsTop(row), menus[open].items, menus[open].count, -1, menus[open].count,
            row.type.popupItemH(), nullptr, row.type);
}

int dropdownItemAt(const Menu* menus, int count, int open, int x, int y, Size area, const TitleRow& row) {
  if (open < 0 || open >= count) return -1;
  const Rect d = dropdownRect(menus, count, open, area, row);
  if (!d.contains(x, y)) return -1;
  return popupItemAt({d.x, dropdownItemsTop(row), d.w, d.bottom() - dropdownItemsTop(row)}, menus[open].count, x, y,
                     row.type.popupItemH());
}

int popupColumnRows(int count, Size area, int itemH) {
  // The most rows that fit between 4 px from the top and 8 px from the bottom.
  const int fit = (area.h - 12 - 12) / itemH;
  return count <= fit ? count : (count + 1) / 2;
}

int popupItemHeight(int count, Size area, const LineLayout& type) {
  const int itemH = type.popupItemH();
  return 12 + itemH * popupColumnRows(count, area, itemH) <= area.h - 12 ? itemH : type.popupCompactItemH();
}

Rect popupRect(int left, int top, const char* const* items, int count, Size area, int itemH,
               const Font* const* itemFonts, const LineLayout& type, bool icons) {
  const int rows = popupColumnRows(count, area, itemH);
  const int columns = (count + rows - 1) / rows;
  int widest = widestItem(fonts::kStandard, items, count);
  if (itemFonts)
    for (int i = 0; i < count; ++i) widest = std::max(widest, Surface::textWidth(*itemFonts[i], items[i]));
  // With icons, a column is the tile 8 px in, the name 6 px after it,
  // and 6 px to spare, so Preferences > Keyboard and Buttons > Side Buttons' twelve fit two columns
  // across the upright screen at Classic's line.
  const int colW = icons ? 8 + kIconTileW + 6 + widest + 6 : std::max(type.px(160), widest + type.px(68));
  const int w = colW * columns;
  const int h = 12 + itemH * rows;
  // The same 8 px margin to the border on every side, so a popup opened
  // in a corner sits as far from the top as from the side.
  const int x = std::max(8, std::min(left, area.w - 8 - w));
  // A list too tall for both margins keeps the one at the foot, where its
  // shadow falls.
  const int foot = area.h - 8 - h;
  const int y = std::max(std::min(8, foot), std::min(top, foot));
  return {x, y, w, h};
}

void popupList(Surface& s, const Rect& box, const char* const* items, int count, int selected, int ruleBefore,
               int itemH, const Font* const* itemFonts, const LineLayout& type, const PopupIcons& icons) {
  listFrame(s, box, true, type);
  const int rows = (box.h - 12) / itemH;
  listItems(s, box, box.y, items, count, selected, rows, itemH, itemFonts, type, icons);
  if (ruleBefore > 0 && ruleBefore < count) {
    // On the line between the rows, in the item's column, clear of a
    // highlighted row on either side.
    const int columns = (count + rows - 1) / rows;
    const int colW = box.w / columns;
    const int x = box.x + colW * (ruleBefore / rows), r = ruleBefore % rows;
    if (r > 0) listRule(s, x + 12, box.y + 6 + itemH * r, colW - 24);
  }
}

int popupItemAt(const Rect& box, int count, int x, int y, int itemH) {
  if (!box.contains(x, y)) return -1;
  const int rows = (box.h - 12) / itemH;
  const int columns = (count + rows - 1) / rows;
  const int col = std::min((x - box.x) * columns / box.w, columns - 1);
  const int r = std::max(0, std::min((y - box.y - 6) / itemH, rows - 1));
  const int i = col * rows + r;
  return i < count ? i : -1;  // the blank place at the foot of a short second column
}

}  // namespace ui::chrome
