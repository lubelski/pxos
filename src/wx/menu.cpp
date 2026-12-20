#include "menu.h"

#include <algorithm>

#include "../ui/dark.h"
#include "../ui/marks.h"
#include "type.h"

namespace wx {

using ui::kBlack;
using ui::kWhite;
using ui::Rect;
using ui::Surface;

namespace {
constexpr int kInset = 14;       // text and the stippled lines from the box's sides
constexpr int kValueRight = 40;  // a value's right edge from the box's
constexpr int kChevronIn = 26;   // the chevron's left from the box's right
constexpr int kScreenBottomGap = 8;
}  // namespace

void stippleLine(Surface& s, int x, int y, int w) {
  for (int i = 0; i < w; i += 2) s.fill({x + i, y, 1, 1}, kBlack);
}

void chevronRight(Surface& s, int x, int y) {
  const float xy[6] = {x + 2.0f, y + 2.0f, x + 8.0f, y + 9.0f, x + 2.0f, y + 16.0f};
  s.polyline(xy, 3, 2.0f, kBlack);
}

int Menu::firstRowTop(const MenuLayer& l) const { return l.box.y + (l.title.empty() ? 3 : kTitleH); }

Rect Menu::rowRect(int layer, int row) const {
  const MenuLayer& l = layers_[static_cast<size_t>(layer)];
  const int top = firstRowTop(l) + row * kRowH;
  return {l.box.x + kBorder, top + 1, l.box.w - 2 * kBorder, kRowH - 1};
}

static int boxHeight(int firstRowOffset, int rows) { return firstRowOffset + rows * Menu::kRowH + 5; }

void Menu::popover(std::vector<MenuItem> items, int caretX, int caretTipY, int width, int right) {
  layers_.clear();
  MenuLayer l;
  l.items = std::move(items);
  l.caretX = caretX;
  l.caretTipY = caretTipY;
  const int top = caretTipY + kCaretH;
  l.box = {right - width, top, width, boxHeight(3, static_cast<int>(l.items.size()))};
  layers_.push_back(std::move(l));
}

void Menu::push(const std::string& title, std::vector<MenuItem> items, int marked, int row) {
  if (layers_.empty() || depth() >= kMaxLayers) return;
  MenuLayer& below = layers_.back();
  below.opened = row;
  const Rect from = rowRect(depth() - 1, row);
  MenuLayer l;
  l.title = title;
  l.items = std::move(items);
  l.marked = marked;
  const int w = below.box.w;
  // Toward the screen's middle: left from a box on the right half.
  const bool rightHalf = below.box.x + below.box.w / 2 >= boundsW_ / 2;
  const int x = std::clamp(below.box.x + (rightHalf ? -kStep : kStep), 0, boundsW_ - w - kShadow);
  const int h = boxHeight(kTitleH, static_cast<int>(l.items.size()));
  int y = from.y + kRowH / 2;
  y = std::min(y, boundsH_ - kScreenBottomGap - kShadow - h);
  l.box = {x, y, w, h};
  layers_.push_back(std::move(l));
}

void Menu::pop() {
  if (layers_.empty()) return;
  layers_.pop_back();
  if (!layers_.empty()) layers_.back().opened = -1;
}

Menu::Hit Menu::at(int x, int y) const {
  for (int i = depth() - 1; i >= 0; --i) {
    const MenuLayer& l = layers_[static_cast<size_t>(i)];
    if (!l.box.contains(x, y)) continue;
    Hit h;
    h.layer = i;
    const int top = firstRowTop(l);
    if (y >= top) {
      const int r = (y - top) / kRowH;
      if (r < static_cast<int>(l.items.size())) h.row = r;
    }
    return h;
  }
  return {};
}

void menuBox(Surface& s, const Rect& b) {
  constexpr int kShadow = Menu::kShadow, kBorder = Menu::kBorder;
  // Dark, paper: black once the screen is turned over, covering what is
  // under it.
  s.fill({b.x + kShadow, b.y + kShadow, b.w, b.h}, ui::dark() ? kWhite : kBlack);
  s.fill(b, kWhite);
  s.fill({b.x, b.y, b.w, kBorder}, kBlack);
  s.fill({b.x, b.bottom() - kBorder, b.w, kBorder}, kBlack);
  s.fill({b.x, b.y, kBorder, b.h}, kBlack);
  s.fill({b.right() - kBorder, b.y, kBorder, b.h}, kBlack);
}

void boxTitle(Surface& s, const Rect& b, const char* title) {
  constexpr int kTitleH = Menu::kTitleH, kBorder = Menu::kBorder;
  s.textCentered(type::smallBold(), b.x, b.w, type::capsTop(type::smallBold(), b.y + kBorder, kTitleH - 2 - kBorder),
                 title, kBlack);
  s.fill({b.x, b.y + kTitleH - 2, b.w, 2}, kBlack);
}

void Menu::drawLayer(Surface& s, const MenuLayer& l, bool first) const {
  const Rect& b = l.box;
  menuBox(s, b);
  if (first) {
    // The caret: a 2 px outline whose inside runs into the box's, so the
    // box's border is open under it.
    const float cx = static_cast<float>(l.caretX), tip = static_cast<float>(l.caretTipY);
    const float base = static_cast<float>(b.y + kBorder);
    const float slope = (kCaretW / 2.0f) / kCaretH;
    const float outerHalf = slope * (base - tip);
    s.fillTriangle(cx, tip, cx + outerHalf, base, cx - outerHalf, base, kBlack);
    const float innerTip = tip + 2.7f, innerHalf = slope * (base - innerTip);
    s.fillTriangle(cx, innerTip, cx + innerHalf, base + 0.5f, cx - innerHalf, base + 0.5f, kWhite);
  } else {
    boxTitle(s, b, l.title.c_str());
  }
  const int top = firstRowTop(l);
  for (int i = 0; i < static_cast<int>(l.items.size()); ++i) {
    const MenuItem& it = l.items[static_cast<size_t>(i)];
    const int y = top + i * kRowH;
    if (i > 0) {
      if (it.ruleBefore) {
        s.fill({b.x, y, b.w, 2}, kBlack);
      } else {
        stippleLine(s, b.x + kInset, y, b.w - 2 * kInset);
      }
    }
    s.text(type::main(), b.x + kInset, type::capsTop(type::main(), y, kRowH), it.label.c_str(), kBlack);
    if (!it.value.empty())
      s.textRight(type::small(), b.right() - kValueRight, type::capsTop(type::small(), y, kRowH), it.value.c_str(),
                  kBlack);
    if (it.leadsOn) chevronRight(s, b.right() - kChevronIn, y + (kRowH - 18) / 2);
  }
  // The marked rows' stipple, around their text, last.
  for (int r : {l.marked, l.opened}) {
    if (r < 0) continue;
    const int y = top + r * kRowH + (r > 0 && l.items[static_cast<size_t>(r)].ruleBefore ? 2 : 1);
    ui::marks::lightStipple(s, {b.x + kBorder, y, b.w - 2 * kBorder, top + (r + 1) * kRowH - y});
  }
}

void Menu::draw(Surface& s) const {
  for (int i = 0; i < depth(); ++i) drawLayer(s, layers_[static_cast<size_t>(i)], i == 0);
}

}  // namespace wx
