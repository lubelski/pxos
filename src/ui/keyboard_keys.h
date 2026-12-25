// What both shells' on-screen keyboards share (docs/memos.md, "The
// keyboard"; docs/wxos.md, "The keyboard"): the layouts, the keys' kinds,
// which characters each layout's rows hold, what a key types and shows,
// and which key a tap in a row hits. Where the keys sit is each
// keyboard's own: PxOS's in keyboard.h, WxOS's in src/wx/keyboard.h.
// Header only, pure C++, no drawing.
#pragma once

#include <cstdint>

#include "gfx.h"

namespace ui::keyboard {

// Letters is QWERTY; LettersAbc is the alphabetical order.
enum class Layout : uint8_t { Letters, Numbers, Symbols, LettersAbc };
constexpr bool isLetters(Layout l) { return l == Layout::Letters || l == Layout::LettersAbc; }
enum class Shift : uint8_t { Off, Once };

// Tab, on the turned strip, types four spaces: Memos has no tab character.
// Hide puts the keyboard away: WxOS's, and PxOS's bottom row.
enum class KeyKind : uint8_t { Char, Shift, Delete, Space, Return, ToLetters, ToNumbers, ToSymbols, Tab, Hide };
constexpr const char* kTabSpaces = "    ";

struct Key {
  Rect box;
  KeyKind kind;
  char ch;            // for Char (the lower-case letter on Letters)
  const char* label;  // for the layout keys: "123", "#+=", "ABC"; null for the rest
};

// The characters of a layout's three upper rows, left to right: ten, nine
// and seven letters; or the numbers' and symbols' ten, nine and five, their
// third row's punctuation shared, as phones do.
constexpr const char* charRow(Layout l, int row) {
  constexpr const char* kQwerty[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
  constexpr const char* kAbc[3] = {"abcdefghij", "klmnopqrs", "tuvwxyz"};
  constexpr const char* kNumbers[3] = {"1234567890", "-/:;()$&@", ".,?!'"};
  constexpr const char* kSymbols[3] = {"[]{}#%^*+=", "_\\|~<>\"`@", ".,?!'"};
  switch (l) {
    case Layout::Letters:
      return kQwerty[row];
    case Layout::LettersAbc:
      return kAbc[row];
    case Layout::Numbers:
      return kNumbers[row];
    case Layout::Symbols:
      return kSymbols[row];
  }
  return "";
}

// The character a Char key types under `shift`.
constexpr char keyChar(const Key& k, Shift shift) {
  if (k.kind != KeyKind::Char) return k.ch;
  if (shift != Shift::Off && k.ch >= 'a' && k.ch <= 'z') return static_cast<char>(k.ch - 'a' + 'A');
  return k.ch;
}

// What a Char key shows: capitals, unless lower case is asked for and
// shift is off. Only letters change.
constexpr char shownChar(const Key& k, Shift shift, bool lowercase) {
  if (k.ch < 'a' || k.ch > 'z') return k.ch;
  return lowercase && shift == Shift::Off ? k.ch : static_cast<char>(k.ch - 'a' + 'A');
}

// A key that types no character of its own: shift, delete, return, the
// layout keys, Tab and Hide. These are the ones marked as not letters.
constexpr bool wordKey(const Key& k) { return k.kind != KeyKind::Char && k.kind != KeyKind::Space; }

// The key of `keys` in the row whose top is `rowY` nearest to x, so a tap
// in the gap between keys still counts, and one in a blank half key at a
// row's end goes to its end key. Null when the row has none.
inline const Key* nearestKeyInRow(const Key* keys, int count, int rowY, int x) {
  const Key* best = nullptr;
  int bestDist = 1 << 30;
  for (int i = 0; i < count; ++i) {
    const Key& k = keys[i];
    if (k.box.y != rowY) continue;
    const int d = x < k.box.x ? k.box.x - x : (x >= k.box.right() ? x - k.box.right() + 1 : 0);
    if (d < bestDist) {
      bestDist = d;
      best = &k;
    }
  }
  return best;
}

// "letters", "letters-shift", "abc", "abc-shift", "numbers", "symbols"
constexpr const char* layoutName(Layout l, Shift shift) {
  switch (l) {
    case Layout::Letters:
      return shift == Shift::Off ? "letters" : "letters-shift";
    case Layout::Numbers:
      return "numbers";
    case Layout::Symbols:
      return "symbols";
    case Layout::LettersAbc:
      return shift == Shift::Off ? "abc" : "abc-shift";
  }
  return "?";
}

}  // namespace ui::keyboard
