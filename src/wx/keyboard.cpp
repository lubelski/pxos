#include "keyboard.h"

#include <algorithm>

#include "../ui/icons.h"
#include "../ui/marks.h"
#include "type.h"

namespace wx {

using ui::kBlack;
using ui::kWhite;
using ui::Rect;
using ui::Surface;
using ui::keyboard::charRow;
using ui::keyboard::wordKey;

void Keyboard::layOut(int width, int height) {
  width_ = width;
  top_ = height - kHeight;
  build();
}

void Keyboard::reset() {
  layout_ = Layout::Letters;
  shift_ = Shift::Off;
  build();
}

void Keyboard::build() {
  keys_.clear();
  // `u0` to `u1` hundredths of the width, in row `row`.
  auto add = [&](int u0, int u1, int row, KeyKind kind, char ch = 0, const char* label = nullptr) {
    keys_.push_back({{x(u0), rowY(row), x(u1) - x(u0), kRowH}, kind, ch, label});
  };
  auto chars = [&](int u0, int row, const char* s, int pitch) {
    for (int i = 0; s[i]; ++i) add(u0 + pitch * i, u0 + pitch * (i + 1), row, KeyKind::Char, s[i]);
  };
  const bool letters = ui::keyboard::isLetters(layout_);
  chars(0, 0, charRow(layout_, 0), 10);
  chars(5, 1, charRow(layout_, 1), 10);
  if (letters) {
    add(0, 15, 2, KeyKind::Shift);
    chars(15, 2, charRow(layout_, 2), 10);
  } else {
    const bool symbols = layout_ == Layout::Symbols;
    add(0, 15, 2, symbols ? KeyKind::ToNumbers : KeyKind::ToSymbols, 0, symbols ? "123" : "#+=");
    chars(15, 2, charRow(layout_, 2), 14);
  }
  add(85, 100, 2, KeyKind::Delete);
  add(0, 15, 3, KeyKind::Hide);
  add(15, 30, 3, letters ? KeyKind::ToNumbers : KeyKind::ToLetters, 0, letters ? "123" : "ABC");
  add(30, 75, 3, KeyKind::Space, ' ');
  add(75, 85, 3, KeyKind::Char, '.');
  add(85, 100, 3, KeyKind::Return, '\n');
}

Keyboard::Result Keyboard::tap(int px, int py) {
  Result r;
  const int row = std::clamp((py - rowY(0)) / kRowH, 0, kRows - 1);
  const Key* k = ui::keyboard::nearestKeyInRow(keys_.data(), static_cast<int>(keys_.size()), rowY(row), px);
  if (!k) return r;
  switch (k->kind) {
    case KeyKind::Char:
    case KeyKind::Space:
      r.did = Did::Typed;
      r.ch = ui::keyboard::keyChar(*k, shift_);
      shift_ = Shift::Off;
      return r;
    case KeyKind::Shift:
      // One capital, or off again: there is no caps lock, as in PxOS.
      shift_ = shift_ == Shift::Off ? Shift::Once : Shift::Off;
      r.did = Did::Changed;
      return r;
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
      layout_ = k->kind == KeyKind::ToLetters   ? Layout::Letters
                : k->kind == KeyKind::ToNumbers ? Layout::Numbers
                                                : Layout::Symbols;
      shift_ = Shift::Off;
      build();
      r.did = Did::Changed;
      return r;
    case KeyKind::Delete:
      r.did = Did::Delete;
      return r;
    case KeyKind::Return:
      r.did = Did::Return;
      return r;
    case KeyKind::Hide:
      r.did = Did::Hide;
      return r;
    case KeyKind::Tab:
      return r;
  }
  return r;
}

Rect Keyboard::keyRect(KeyKind kind, char ch) const {
  for (const Key& k : keys_)
    if (k.kind == kind && (kind != KeyKind::Char || k.ch == ch)) return k.box;
  return {};
}

void hideKeyboardMark(Surface& s, float cx, float cy, uint8_t tone) {
  // The keyboard: a 26 x 16 outline, two rows of four keys and a space bar.
  const int l = static_cast<int>(cx) - 13, t = static_cast<int>(cy) - 13;
  s.fill({l, t, 26, 2}, tone);
  s.fill({l, t + 14, 26, 2}, tone);
  s.fill({l, t, 2, 16}, tone);
  s.fill({l + 24, t, 2, 16}, tone);
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 4; ++c) s.fill({l + 5 + c * 5, t + 4 + r * 4, 2, 2}, tone);
  s.fill({l + 8, t + 11, 10, 1}, tone);
  // The chevron, pointing down, under it.
  const float v[6] = {cx - 6, cy + 7, cx, cy + 12, cx + 6, cy + 7};
  s.polyline(v, 3, 2.0f, tone);
}

void Keyboard::draw(Surface& s) const {
  s.fill(rect(), kWhite);
  // The dock's edge: a 2 px rule along its top.
  s.fill({0, top_, width_, kRuleH}, kBlack);
  // One grid, as PxOS's: a 1 px line along the top of each row below the
  // first, across the width, and one on each key's right edge, but at the
  // area's; a row inset from the edges (the second) gets one at its left
  // end too, so its end keys are as wide as the rest.
  for (int row = 1; row < kRows; ++row) s.fill({0, rowY(row), width_, 1}, kBlack);
  for (size_t i = 0; i < keys_.size(); ++i) {
    const Rect& b = keys_[i].box;
    const bool first = i == 0 || keys_[i - 1].box.y != b.y;
    if (first && b.x > 0) s.fill({b.x, b.y, 1, kRowH}, kBlack);
    if (b.right() < width_) s.fill({b.right() - 1, b.y, 1, kRowH}, kBlack);
  }
  for (const Key& k : keys_) {
    // The key's face: its box less the lines.
    const Rect& b = k.box;
    const int top = b.y + (b.y == rowY(0) ? 0 : 1);
    const Rect face = {b.x + 1, top, b.w - 2, b.bottom() - top};
    uint8_t ink = kBlack;
    if (k.kind == KeyKind::Shift && shift_ == Shift::Once) {
      // Shift on: the key black, its arrow white.
      s.fill(face, kBlack);
      ink = kWhite;
    }
    // An icon's centre: the key's middle, on a pixel's centre.
    const float cx = b.x + b.w / 2 + 0.5f, cy = b.y + kRowH / 2 + 0.5f;
    switch (k.kind) {
      case KeyKind::Shift:
        ui::drawShiftKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Delete:
        ui::drawDeleteKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Space:
        ui::drawSpaceKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Return:
        ui::drawReturnKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Hide:
        hideKeyboardMark(s, cx, cy, ink);
        break;
      case KeyKind::Char: {
        const char text[2] = {ui::keyboard::shownChar(k, shift_, false), 0};
        s.textCentered(type::main(), b.x, b.w, type::capsTop(type::main(), b.y, kRowH), text, ink);
        break;
      }
      default:
        s.textCentered(type::small(), b.x, b.w, type::capsTop(type::small(), b.y, kRowH), k.label, ink);
        break;
    }
    // The keys that type no letter, marked around their marks, last.
    if (wordKey(k) && ink == kBlack) ui::marks::lightStipple(s, face);
  }
}

}  // namespace wx
