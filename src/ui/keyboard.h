// The on-screen keyboard, docked below the text above the device bar
// (design page "Keyboard and Memos", row 1b): its three layouts, the keys'
// places, which key a tap hits, and how it draws. Pure C++.
//
// Keys are 45 x 56 px, ten across in QWERTY order, in four rows from y 466,
// under a 4 px rule at y 456. They are drawn as one grid: 1 px gray
// dividers between rows and between neighbouring keys, and no frame per key. Shift gives one capital; tapped again while
// waiting for that capital it locks caps, and tapped once more it is off.
#pragma once

#include <cstdint>

#include "gfx.h"

namespace ui::keyboard {

constexpr int kRuleY = 456;   // the dock's top rule, 4 px
constexpr int kTop = kRuleY;  // taps from here down to the device bar are the keyboard's

enum class Layout : uint8_t { Letters, Numbers, Symbols };
enum class Shift : uint8_t { Off, Once, Lock };

enum class KeyKind : uint8_t { Char, Shift, Delete, Space, Return, ToLetters, ToNumbers, ToSymbols };

struct Key {
  Rect box;
  KeyKind kind;
  char ch;            // for Char (the lower-case letter on Letters)
  const char* label;  // for the word keys: "shift", "del", "123"
};

// The keys of a layout, in rows from the top.
int keyCount(Layout l);
const Key& keyAt(Layout l, int i);

// The key a tap at (x, y) hits: the nearest key in the row under y, so a
// tap in the 2 px gap between keys still counts. Nullptr above the keyboard.
const Key* keyHit(Layout l, int x, int y);

// The character a Char key types under `shift`.
char keyChar(const Key& k, Shift shift);

// Draws the rule, the dividers and the keys. Letters show capitals while
// shift is on.
void draw(Surface& s, Layout l, Shift shift);

const char* layoutName(Layout l, Shift shift);  // "letters", "letters-shift", "letters-caps", "numbers", "symbols"

}  // namespace ui::keyboard
