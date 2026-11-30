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
//
// Turned (docs/orientation.md), the keyboard is a strip beside the text
// instead (design page "Rotation", row 4e): 4 keys across and 10 rows of
// 62 x 48 px, 248 x 480, with a 4 px rule on the text's side. Tab and
// Delete, two keys wide, are the top row; then the letters A to Z, a comma
// and a full stop; then Shift, the layout key and a two-key Return; Space,
// four keys wide, is the bottom row. The letters are always alphabetical
// there. Numbers and symbols use the same grid: Tab, Delete, Return and
// Space where they are, the layout keys where Shift and 123 are, and the
// upright layouts' other keys in their upright order.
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

// Tab, on the turned strip, types four spaces: Memos has no tab character.
enum class KeyKind : uint8_t { Char, Shift, Delete, Space, Return, ToLetters, ToNumbers, ToSymbols, Tab };
constexpr const char* kTabSpaces = "    ";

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

// --- The turned strip ---------------------------------------------------------

constexpr int kStripKeyW = 62, kStripKeyH = 48;
constexpr int kStripKeysW = 4 * kStripKeyW;     // 248
constexpr int kStripRuleW = 4;                  // between the text and the keys
constexpr int kStripW = kStripKeysW + kStripRuleW;  // 252
constexpr int kStripRows = 10;

// The strip's keys for a layout (any letters layout is the alphabetical
// strip), boxes in the strip's own coordinates: the keys' left edge at x 0,
// the top at y 0.
int stripKeyCount(Layout l);
const Key& stripKeyAt(Layout l, int i);
// The key a tap at (x, y), in the strip's coordinates, hits: the nearest
// key in the row under y. Nullptr off the keys or in a row with none.
const Key* stripKeyHit(Layout l, int x, int y);
// Draws the keys at x 0..248 and the rule beside them: at x -4 when
// `ruleLeft` (the text on the left: right edge up), else at x 248.
void drawStrip(Surface& s, Layout l, Shift shift, bool lowercase, bool ruleLeft);

}  // namespace ui::keyboard
