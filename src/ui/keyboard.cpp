#include "keyboard.h"

#include <cstdlib>

#include "fonts.h"

namespace ui::keyboard {

namespace {

constexpr int kRowY[4] = {466, 528, 590, 652};
constexpr int kKeyW = 45, kKeyH = 56, kPitch = 47;
constexpr int kMaxKeys = 40;

struct Table {
  Key keys[kMaxKeys];
  int count = 0;
  void add(int x, int row, int w, KeyKind kind, char ch = 0, const char* label = nullptr) {
    keys[count++] = {{x, kRowY[row], w, kKeyH}, kind, ch, label};
  }
  void chars(int x0, int row, const char* s, int w = kKeyW, int pitch = kPitch) {
    for (int i = 0; s[i]; ++i) add(x0 + pitch * i, row, w, KeyKind::Char, s[i]);
  }
  // The bottom row every layout shares: the layout switch, space, a full
  // stop and return.
  void bottomRow(KeyKind toLayout, const char* label) {
    add(6, 3, 90, toLayout, 0, label);
    add(98, 3, 239, KeyKind::Space, ' ', "space");
    add(339, 3, kKeyW, KeyKind::Char, '.');
    add(386, 3, 88, KeyKind::Return, '\n', "return");
  }
};

Table makeLetters() {
  Table t;
  t.chars(6, 0, "qwertyuiop");
  t.chars(30, 1, "asdfghjkl");
  t.add(7, 2, 68, KeyKind::Shift, 0, "shift");
  t.chars(77, 2, "zxcvbnm");
  t.add(406, 2, 68, KeyKind::Delete, 0, "del");
  t.bottomRow(KeyKind::ToNumbers, "123");
  return t;
}

// Numbers, and symbols "the same way" (the design draws only Numbers): the
// third row's punctuation is shared, as phones do.
Table makeNumbers(bool symbols) {
  Table t;
  t.chars(6, 0, symbols ? "[]{}#%^*+=" : "1234567890");
  t.chars(30, 1, symbols ? "_\\|~<>\"`@" : "-/:;()$&@");
  t.add(6, 2, 68, symbols ? KeyKind::ToNumbers : KeyKind::ToSymbols, 0, symbols ? "123" : "#+=");
  t.chars(76, 2, ".,?!'", 64, 66);
  t.add(406, 2, 68, KeyKind::Delete, 0, "del");
  t.bottomRow(KeyKind::ToLetters, "abc");
  return t;
}

const Table& table(Layout l) {
  static const Table kLetters = makeLetters();
  static const Table kNumbers = makeNumbers(false);
  static const Table kSymbols = makeNumbers(true);
  switch (l) {
    case Layout::Letters:
      return kLetters;
    case Layout::Numbers:
      return kNumbers;
    case Layout::Symbols:
      return kSymbols;
  }
  return kLetters;
}

bool wordKey(const Key& k) {
  return k.kind != KeyKind::Char && k.kind != KeyKind::Space;
}

}  // namespace

int keyCount(Layout l) { return table(l).count; }
const Key& keyAt(Layout l, int i) { return table(l).keys[i]; }

const Key* keyHit(Layout l, int x, int y) {
  if (y < kTop || y >= kRowY[3] + kKeyH + 12) return nullptr;
  int row = (y - (kRowY[0] - 3)) / (kRowY[1] - kRowY[0]);
  if (row < 0) row = 0;
  if (row > 3) row = 3;
  const Table& t = table(l);
  const Key* best = nullptr;
  int bestDist = 1 << 30;
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    if (k.box.y != kRowY[row]) continue;
    const int d = x < k.box.x ? k.box.x - x : (x >= k.box.right() ? x - k.box.right() + 1 : 0);
    if (d < bestDist) {
      bestDist = d;
      best = &k;
    }
  }
  return best;
}

char keyChar(const Key& k, Shift shift) {
  if (k.kind != KeyKind::Char) return k.ch;
  if (shift != Shift::Off && k.ch >= 'a' && k.ch <= 'z') return static_cast<char>(k.ch - 'a' + 'A');
  return k.ch;
}

void draw(Surface& s, Layout l, Shift shift) {
  s.fill({0, kRuleY, kScreenW, 4}, kBlack);
  const Table& t = table(l);
  constexpr float kR = 6, kBorder = 2;
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    const Rect& r = k.box;
    const bool isShift = k.kind == KeyKind::Shift;
    const bool locked = isShift && shift == Shift::Lock;
    const bool once = isShift && shift == Shift::Once;
    uint8_t ink = kBlack;
    if (locked) {
      // Caps lock: the key turns black.
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kBlack);
      ink = kWhite;
    } else {
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kWhite);
      if (once && s.gray()) {
        s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kLight);  // one capital: gray
      } else if (wordKey(k) && s.gray()) {
        s.checkerRoundRect(r.x, r.y, r.w, r.h, kR, kLight, kWhite);  // the design's #e6e6e6
      }
      // Mono has no gray: one capital shows as a heavier frame.
      s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), once && !s.gray() ? 5 : kBorder, kBlack);
    }
    if (k.label) {
      s.textCentered(fonts::kSemiBold18, r.x, r.w, r.y + 17, k.label, ink);
    } else {
      const char text[2] = {keyChar(k, shift), 0};
      s.textCentered(fonts::kMedium24, r.x, r.w, r.y + 13, text, ink);
    }
  }
}

const char* layoutName(Layout l, Shift shift) {
  switch (l) {
    case Layout::Letters:
      return shift == Shift::Off ? "letters" : shift == Shift::Once ? "letters-shift" : "letters-caps";
    case Layout::Numbers:
      return "numbers";
    case Layout::Symbols:
      return "symbols";
  }
  return "?";
}

}  // namespace ui::keyboard
