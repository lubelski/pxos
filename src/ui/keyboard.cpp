#include "keyboard.h"

#include <cstdlib>

#include "palm3x_fonts.h"
#include "icons.h"

namespace ui::keyboard {

namespace {

constexpr int kRowY[4] = {466, 528, 590, 652};
constexpr int kKeyW = 45, kKeyH = 56, kPitch = 47;
constexpr int kMaxKeys = 40;
constexpr int kBottom = 720;  // the device bar's top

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
    add(98, 3, 239, KeyKind::Space, ' ');
    add(339, 3, kKeyW, KeyKind::Char, '.');
    add(386, 3, 88, KeyKind::Return, '\n');
  }
};

// Both letter orders: ten, nine and seven letters in the same places.
Table makeLetters(const char* rows[3]) {
  Table t;
  t.chars(6, 0, rows[0]);
  t.chars(30, 1, rows[1]);
  t.add(7, 2, 68, KeyKind::Shift);
  t.chars(77, 2, rows[2]);
  t.add(406, 2, 68, KeyKind::Delete);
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
  t.add(406, 2, 68, KeyKind::Delete);
  t.bottomRow(KeyKind::ToLetters, "ABC");
  return t;
}

const Table& table(Layout l) {
  static const char* kQwerty[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
  static const char* kAbc[3] = {"abcdefghij", "klmnopqrs", "tuvwxyz"};
  static const Table kLetters = makeLetters(kQwerty);
  static const Table kLettersAbc = makeLetters(kAbc);
  static const Table kNumbers = makeNumbers(false);
  static const Table kSymbols = makeNumbers(true);
  switch (l) {
    case Layout::Letters:
      return kLetters;
    case Layout::Numbers:
      return kNumbers;
    case Layout::Symbols:
      return kSymbols;
    case Layout::LettersAbc:
      return kLettersAbc;
  }
  return kLetters;
}

bool wordKey(const Key& k) {
  return k.kind != KeyKind::Char && k.kind != KeyKind::Space;
}

// What a Char key shows: capitals, unless lower case is asked for and
// shift is off. Only letters change.
char shownChar(const Key& k, Shift shift, bool lowercase) {
  if (k.ch < 'a' || k.ch > 'z') return k.ch;
  return lowercase && shift == Shift::Off ? k.ch : static_cast<char>(k.ch - 'a' + 'A');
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

// A divider between keys: 1 px of gray. Mono has no gray, so there it is
// every other pixel black, which reads as gray at the panel's density.
void divider(Surface& s, const Rect& r) {
  if (s.gray()) {
    s.fill(r, kLight);
  } else {
    s.checker(r, kBlack, kWhite);
  }
}

void draw(Surface& s, Layout l, Shift shift, bool lowercase) {
  // The rule between the text and the keys stays black: it is the dock's
  // edge, and the Done and Details buttons sit just above it.
  s.fill({0, kRuleY, kScreenW, 4}, kBlack);
  const Table& t = table(l);
  // One grid: a divider between rows, across the screen, in the middle of
  // the 6 px between them, and one between neighbours in a row, on the
  // left key's right edge, from the line above to the line below. Keys have
  // no frames of their own. A row inset from the screen's edges (the
  // second: A to L) gets one at each end too, where a neighbour's would be,
  // so its end keys are as wide as the rest. The half key beyond is blank;
  // a tap there goes to the end key (keyHit).
  for (int row = 1; row < 4; ++row) divider(s, {0, kRowY[row] - 3, kScreenW, 1});
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    const int row = (k.box.y - kRowY[0]) / (kRowY[1] - kRowY[0]);
    const int top = row == 0 ? kRuleY + 4 : kRowY[row] - 2;
    const int bottom = row == 3 ? kBottom : kRowY[row + 1] - 3;
    const bool first = i == 0 || t.keys[i - 1].box.y != k.box.y;
    const bool last = i + 1 == t.count || t.keys[i + 1].box.y != k.box.y;
    if (first && k.box.x >= kPitch / 2) divider(s, {k.box.x - (kPitch - kKeyW), top, 1, bottom - top});
    if (!last || k.box.right() <= kScreenW - kPitch / 2) divider(s, {k.box.right(), top, 1, bottom - top});
  }
  constexpr float kR = 6;
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    const Rect& r = k.box;
    uint8_t ink = kBlack;
    if (k.kind == KeyKind::Shift && shift == Shift::Once) {
      // Shift on: the key turns black, its arrow white.
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kBlack);
      ink = kWhite;
    } else if (wordKey(k) && s.gray()) {
      s.checker(r, kLight, kWhite);  // the design's #e6e6e6
    }
    // An icon's center: the key's middle, on a pixel's center.
    const float cx = r.x + r.w / 2 + 0.5f, cy = r.y + r.h / 2 + 0.5f;
    switch (k.kind) {
      case KeyKind::Shift:
        drawShiftKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Delete:
        drawDeleteKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Space:
        drawSpaceKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Return:
        drawReturnKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Char: {
        const char text[2] = {shownChar(k, shift, lowercase), 0};
        s.textCentered(fonts::kStandard, r.x, r.w, r.y + 13, text, ink);
        break;
      }
      default:
        s.textCentered(fonts::kStandard, r.x, r.w, r.y + 17, k.label, ink);
        break;
    }
  }
}

// --- The turned strip ---------------------------------------------------------

namespace {

// Built at compile time, so the tables sit in flash, not in RAM.
struct StripTable {
  Key keys[kMaxKeys]{};
  int count = 0;
  // `span` keys wide from column `col` of row `row`.
  constexpr void add(int col, int row, int span, KeyKind kind, char ch = 0, const char* label = nullptr) {
    keys[count++] = {{col * kStripKeyW, row * kStripKeyH, span * kStripKeyW, kStripKeyH}, kind, ch, label};
  }
  // Characters four to a row from row 1, in order.
  constexpr void chars(const char* s) {
    for (int i = 0; s[i]; ++i) add(i % 4, 1 + i / 4, 1, KeyKind::Char, s[i]);
  }
};

// Tab and Delete on top; the characters; the layout keys and Return; Space.
constexpr StripTable makeStrip(const char* chars, KeyKind first, const char* firstLabel, KeyKind second,
                     const char* secondLabel) {
  StripTable t;
  t.add(0, 0, 2, KeyKind::Tab);
  t.add(2, 0, 2, KeyKind::Delete);
  t.chars(chars);
  t.add(0, 8, 1, first, 0, firstLabel);
  t.add(1, 8, 1, second, 0, secondLabel);
  t.add(2, 8, 2, KeyKind::Return, '\n');
  t.add(0, 9, 4, KeyKind::Space, ' ');
  return t;
}

const StripTable& stripTable(Layout l) {
  // The letters with a comma and a full stop after Z. Numbers and symbols:
  // the upright layouts' character keys in their order, the bottom row's
  // full stop left out, since the third row has one. 24 keys: the seventh
  // row is empty.
  static constexpr StripTable kLetters =
      makeStrip("abcdefghijklmnopqrstuvwxyz,.", KeyKind::Shift, nullptr, KeyKind::ToNumbers, "123");
  static constexpr StripTable kNumbers =
      makeStrip("1234567890-/:;()$&@.,?!'", KeyKind::ToSymbols, "#+=", KeyKind::ToLetters, "ABC");
  static constexpr StripTable kSymbols =
      makeStrip("[]{}#%^*+=_\\|~<>\"`@.,?!'", KeyKind::ToNumbers, "123", KeyKind::ToLetters, "ABC");
  if (l == Layout::Numbers) return kNumbers;
  if (l == Layout::Symbols) return kSymbols;
  return kLetters;
}

}  // namespace

int stripKeyCount(Layout l) { return stripTable(l).count; }
const Key& stripKeyAt(Layout l, int i) { return stripTable(l).keys[i]; }

const Key* stripKeyHit(Layout l, int x, int y) {
  if (x < 0 || x >= kStripKeysW || y < 0 || y >= kStripRows * kStripKeyH) return nullptr;
  const int top = y / kStripKeyH * kStripKeyH;
  const StripTable& t = stripTable(l);
  const Key* best = nullptr;
  int bestDist = 1 << 30;
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    if (k.box.y != top) continue;
    const int d = x < k.box.x ? k.box.x - x : (x >= k.box.right() ? x - k.box.right() + 1 : 0);
    if (d < bestDist) {
      bestDist = d;
      best = &k;
    }
  }
  return best;
}

void drawStrip(Surface& s, Layout l, Shift shift, bool lowercase, bool ruleLeft) {
  s.fill({ruleLeft ? -kStripRuleW : kStripKeysW, 0, kStripRuleW, kStripRows * kStripKeyH}, kBlack);
  // One grid, as the upright keyboard: a divider between rows across the
  // strip, and one between neighbouring keys, 36 px of the row's 48.
  for (int row = 1; row < kStripRows; ++row) divider(s, {0, row * kStripKeyH, kStripKeysW, 1});
  const StripTable& t = stripTable(l);
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    if (k.box.right() < kStripKeysW) divider(s, {k.box.right(), k.box.y + 6, 1, kStripKeyH - 12});
  }
  constexpr float kR = 6;
  for (int i = 0; i < t.count; ++i) {
    const Key& k = t.keys[i];
    // The key's face: its box less the dividers' 1 px.
    const Rect r = {k.box.x + 1, k.box.y + 1, k.box.w - 1, k.box.h - 1};
    uint8_t ink = kBlack;
    if (k.kind == KeyKind::Shift && shift == Shift::Once) {
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(kR), kBlack);
      ink = kWhite;
    } else if (wordKey(k) && s.gray()) {
      s.checker(r, kLight, kWhite);
    }
    const float cx = k.box.x + k.box.w / 2 + 0.5f, cy = k.box.y + k.box.h / 2 + 0.5f;
    switch (k.kind) {
      case KeyKind::Shift:
        drawShiftKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Delete:
        drawDeleteKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Space:
        drawSpaceKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Return:
        drawReturnKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Tab:
        drawTabKeyIcon(s, cx, cy, ink);
        break;
      case KeyKind::Char: {
        const char text[2] = {shownChar(k, shift, lowercase), 0};
        s.textCentered(fonts::kStandard, k.box.x, k.box.w, k.box.y + 9, text, ink);
        break;
      }
      default:
        s.textCentered(fonts::kStandard, k.box.x, k.box.w, k.box.y + 13, k.label, ink);
        break;
    }
  }
}

const char* layoutName(Layout l, Shift shift) {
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
