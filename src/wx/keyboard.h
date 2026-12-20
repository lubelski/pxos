// WxOS's on-screen keyboard (docs/wxos.md, "The keyboard"), a part any
// screen may dock: PxOS's layouts (QWERTY, 123, symbols; shift for one
// capital, delete, return) on ten keys across and four rows 64 px tall,
// docked at the foot of the area under a 2 px rule. 1 px lines between the
// keys, no frame per key; the keys that type no letter (shift, delete,
// return, the layout key and the key that puts the keyboard away) are
// marked with the light stipple. The key at the lower left puts the
// keyboard away.
//
// The keys' kinds, the layouts' characters, what a key types and the hit
// test within a row are PxOS's (ui/keyboard_keys.h); only where the keys
// sit is WxOS's. Places are in hundredths of the area's width, so with no
// border a key is 48 px:
//
//   row 1  Q W E R T Y U I O P              ten keys of 10
//   row 2   A S D F G H J K L               nine of 10, inset 5 at each end
//   row 3  shift 15, Z to M seven of 10, delete 15
//   row 4  hide 15, 123 15, space 45, full stop 10, return 15
//
// Numbers and symbols keep rows 1, 2 and 4, and in row 3 put the other
// layout's key where shift is and their five punctuation keys across the
// 70 between it and delete, 14 each. Pure C++.
#pragma once

#include <vector>

#include "../ui/gfx.h"
#include "../ui/keyboard_keys.h"

namespace wx {

class Keyboard {
 public:
  using Key = ui::keyboard::Key;
  using KeyKind = ui::keyboard::KeyKind;
  using Layout = ui::keyboard::Layout;
  using Shift = ui::keyboard::Shift;

  static constexpr int kRuleH = 2;
  static constexpr int kRowH = 64;
  static constexpr int kRows = 4;
  static constexpr int kHeight = kRuleH + kRows * kRowH;  // 258

  Keyboard() { layOut(ui::kScreenW, ui::kScreenH); }

  // Lays the keys out across `width`, docked at the foot of an area
  // `height` tall: its rule's top at height - 258 (542 with no border).
  void layOut(int width, int height);
  int top() const { return top_; }
  ui::Rect rect() const { return {0, top_, width_, kHeight}; }

  Layout layout() const { return layout_; }
  Shift shift() const { return shift_; }
  // Letters, shift off: as it comes up.
  void reset();

  // What a tap did.
  enum class Did : uint8_t { Nothing, Typed, Delete, Return, Hide, Changed };
  struct Result {
    Did did = Did::Nothing;
    char ch = 0;  // Typed: the character
  };
  // A tap at (x, y), y at or below top(): the nearest key in the row under
  // it. Shift turns off after the capital it gave; a layout key changes
  // the layout (Changed), as does shift.
  Result tap(int x, int y);

  // The keys of the layout shown, for a test or a scenario to tap.
  const std::vector<Key>& keys() const { return keys_; }
  // The first key of `kind` (and `ch`, for Char), its box; empty if none.
  ui::Rect keyRect(KeyKind kind, char ch = 0) const;

  void draw(ui::Surface& s) const;

 private:
  void build();
  int x(int hundredths) const { return hundredths * width_ / 100; }
  int rowY(int row) const { return top_ + kRuleH + row * kRowH; }

  int width_ = ui::kScreenW;
  int top_ = ui::kScreenH - kHeight;
  Layout layout_ = Layout::Letters;
  Shift shift_ = Shift::Off;
  std::vector<Key> keys_;
};

// The mark of the key that puts the keyboard away: a small keyboard with a
// chevron pointing down under it, centred on (cx, cy).
void hideKeyboardMark(ui::Surface& s, float cx, float cy, uint8_t tone);

}  // namespace wx
