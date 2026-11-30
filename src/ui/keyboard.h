// The on-screen keyboard, docked below the text above the device bar
// (design page "Keyboard and Memos", row 1b): its three layouts, the keys'
// places, which key a tap hits, and how it draws. Pure C++.
//
// Keys are 45 x 56 px, ten across, in four rows from y 466,
// under a 4 px rule at y 456. They are drawn as one grid: 1 px gray
// dividers between rows and between neighbouring keys, and no frame per key.
// The second row is inset half a key at each end, with a divider at each
// end of it, so A and L are as wide as the other letters. Shift gives one
// capital; tapped again before that capital it is off. There is no caps
// lock. Shift, space, return and delete are drawn as icons (icons.h).
//
// The letters come in two orders (Preferences > Keyboard > Layout), on the
// same grid with the same key sizes: QWERTY, and Alphabetical, A to J, K to
// S and T to Z, as Palm OS's keyboard had them.
#pragma once

#include <cstdint>

#include "gfx.h"

namespace ui::keyboard {

constexpr int kRuleY = 456;   // the dock's top rule, 4 px
constexpr int kTop = kRuleY;  // taps from here down to the device bar are the keyboard's

// Letters is QWERTY; LettersAbc is the alphabetical order.
enum class Layout : uint8_t { Letters, Numbers, Symbols, LettersAbc };
constexpr bool isLetters(Layout l) { return l == Layout::Letters || l == Layout::LettersAbc; }
enum class Shift : uint8_t { Off, Once };

enum class KeyKind : uint8_t { Char, Shift, Delete, Space, Return, ToLetters, ToNumbers, ToSymbols };

struct Key {
  Rect box;
  KeyKind kind;
  char ch;            // for Char (the lower-case letter on Letters)
  const char* label;  // for the layout keys: "123", "#+=", "ABC"; null for the rest
};

// The keys of a layout, in rows from the top.
int keyCount(Layout l);
const Key& keyAt(Layout l, int i);

// The key a tap at (x, y) hits: the nearest key in the row under y, so a
// tap in the 2 px gap between keys still counts, and a tap in the blank half
// key at either end of the second row types A or L (or that layout's end
// key). Nullptr above the keyboard.
const Key* keyHit(Layout l, int x, int y);

// The character a Char key types under `shift`.
char keyChar(const Key& k, Shift shift);

// Draws the rule, the dividers and the keys. Letter keys show capitals,
// unless `lowercase` (Preferences > Keyboard, "Show lowercase letters"):
// then they show lower case while shift is off. Shift on draws its key
// inverted, either way.
void draw(Surface& s, Layout l, Shift shift, bool lowercase);

// "letters", "letters-shift", "abc", "abc-shift", "numbers", "symbols"
const char* layoutName(Layout l, Shift shift);

}  // namespace ui::keyboard
