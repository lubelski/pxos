// Calc: Palm's Calculator, a display over a keypad (docs/calc.md). The
// arithmetic is in calc.h; this is the screen, its keys, Recent
// Calculations, and where Calc was left.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "palm3x_fonts.h"

namespace ui {

namespace {

constexpr AppPref kCalcStateList[] = {
    {"display-lo", nullptr, nullptr, 0, 0}, {"display-hi", nullptr, nullptr, 0, 0},
    {"first-lo", nullptr, nullptr, 0, 0},   {"first-hi", nullptr, nullptr, 0, 0},
    {"memory-lo", nullptr, nullptr, 0, 0},  {"memory-hi", nullptr, nullptr, 0, 0},
    {"flags", nullptr, nullptr, 0, 0}};
static_assert(sizeof(kCalcStateList) / sizeof(kCalcStateList[0]) == Calc::kStateWords);

// The keypad, as Palm's Calculator had it: memory along the top, the
// clears and the operations down the right. Four across and six down;
// turned (or above the keyboard), six across and four down, the digits as
// a numeric keypad with memory on its left.
constexpr CalcKey kTallKeys[6][4] = {
    {CalcKey::MemClear, CalcKey::MemRecall, CalcKey::MemSubtract, CalcKey::MemAdd},
    {CalcKey::Clear, CalcKey::ClearEntry, CalcKey::Percent, CalcKey::Divide},
    {CalcKey::D7, CalcKey::D8, CalcKey::D9, CalcKey::Multiply},
    {CalcKey::D4, CalcKey::D5, CalcKey::D6, CalcKey::Subtract},
    {CalcKey::D1, CalcKey::D2, CalcKey::D3, CalcKey::Add},
    {CalcKey::D0, CalcKey::Point, CalcKey::Negate, CalcKey::Equals},
};
constexpr CalcKey kWideKeys[4][6] = {
    {CalcKey::MemClear, CalcKey::D7, CalcKey::D8, CalcKey::D9, CalcKey::Divide, CalcKey::Clear},
    {CalcKey::MemRecall, CalcKey::D4, CalcKey::D5, CalcKey::D6, CalcKey::Multiply, CalcKey::ClearEntry},
    {CalcKey::MemSubtract, CalcKey::D1, CalcKey::D2, CalcKey::D3, CalcKey::Subtract, CalcKey::Percent},
    {CalcKey::MemAdd, CalcKey::D0, CalcKey::Point, CalcKey::Negate, CalcKey::Add, CalcKey::Equals},
};

const char* keyLabel(CalcKey k) {
  static const char* const kDigits[10] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
  switch (k) {
    case CalcKey::Point:
      return ".";
    case CalcKey::Add:
      return "+";
    case CalcKey::Subtract:
      return "−";
    case CalcKey::Multiply:
      return "×";
    case CalcKey::Divide:
      return "÷";
    case CalcKey::Equals:
      return "=";
    case CalcKey::Clear:
      return "C";
    case CalcKey::ClearEntry:
      return "CE";
    case CalcKey::Negate:
      return "+/−";
    case CalcKey::Percent:
      return "%";
    case CalcKey::MemClear:
      return "MC";
    case CalcKey::MemRecall:
      return "MR";
    case CalcKey::MemAdd:
      return "M+";
    case CalcKey::MemSubtract:
      return "M−";
    case CalcKey::Back:
      return "";
    default:
      return kDigits[static_cast<int>(k)];
  }
}

// A number for the screen: the minus sign in place of the ASCII hyphen.
std::string shown(const std::string& ascii) {
  std::string out;
  for (char c : ascii) out += c == '-' ? std::string("−") : std::string(1, c);
  return out;
}

// The display, its sign and memory marks, and the keys.
constexpr int kDisplayTop = chrome::kTitleH + 12;
constexpr int kDisplayH = 88, kDisplayShortH = 76;
constexpr int kKeyGap = 4;  // each side of a key, inside its cell

// Recent Calculations: lines 36 px apart under the title band, OK below.
constexpr int kTapeW = 464;
constexpr int kTapeFirstLine = 72, kTapePitch = 36;
constexpr int kTapeFoot = 96;  // under the last line: OK and the margins

}  // namespace

const AppPrefsSpec kCalcState = {"calc", nullptr, 1, kCalcStateList, Calc::kStateWords, AppPrefsKind::Unsaved};

Rect App::CalcLayout::key(int col, int row) const {
  const int x0 = keys.x + keys.w * col / cols, x1 = keys.x + keys.w * (col + 1) / cols;
  const int y0 = keys.y + keys.h * row / rows, y1 = keys.y + keys.h * (row + 1) / rows;
  return {x0 + kKeyGap, y0 + kKeyGap, x1 - x0 - 2 * kKeyGap, y1 - y0 - 2 * kKeyGap};
}

App::CalcLayout App::calcLayout() const {
  CalcLayout l;
  const Size a = area();
  const int bottom = contentBottom();
  // A shorter display where the area is short: turned, above the keyboard.
  const int dh = bottom - kDisplayTop >= 600 ? kDisplayH : kDisplayShortH;
  l.display = {16, kDisplayTop, a.w - 32, dh};
  const int top = kDisplayTop + dh + 8;
  l.keys = {12, top, a.w - 24, bottom - 8 - top};
  // The arrangement whose keys are bigger, by their shorter side.
  const int tall = std::min(l.keys.w / 4, l.keys.h / 6), wide = std::min(l.keys.w / 6, l.keys.h / 4);
  l.cols = wide > tall ? 6 : 4;
  l.rows = wide > tall ? 4 : 6;
  return l;
}

CalcKey App::calcKeyAt(const CalcLayout& l, int col, int row) const {
  return l.cols == 6 ? kWideKeys[row][col] : kTallKeys[row][col];
}

Refresh App::openCalc() {
  screen_ = Screen::Calc;
  if (calcState_ >= 0) {
    uint32_t v[Calc::kStateWords];
    for (int i = 0; i < Calc::kStateWords; ++i) v[i] = appPrefs_.get(calcState_, i);
    calc_.load(v);
  }
  log("ui: app state load app=calc display=\"%s\" pending=%s memory=%s", calc_.display().c_str(),
      calcOpLogName(calc_.pending()), formatCalcNumber(calc_.memory()).c_str());
  return Refresh::Fast;
}

void App::saveCalcState(const char* why) {
  uint32_t v[Calc::kStateWords];
  calc_.save(v);
  const bool changed = setAppState(calcState_, v);
  log("ui: app state save app=calc display=\"%s\" pending=%s memory=%s changed=%d why=%s", calc_.display().c_str(),
      calcOpLogName(calc_.pending()), formatCalcNumber(calc_.memory()).c_str(), changed ? 1 : 0, why);
}

Refresh App::calcKey(CalcKey k, const char* from) {
  const size_t tapeBefore = calc_.tape().size();
  const std::string lineBefore = calc_.lastTapeLine();
  const bool changed = calc_.press(k);
  log("ui: calc key=%s display=\"%s\" pending=%s memory=%s from=%s", calcKeyLogName(k), calc_.display().c_str(),
      calcOpLogName(calc_.pending()), formatCalcNumber(calc_.memory()).c_str(), from);
  if (calc_.tape().size() != tapeBefore || calc_.lastTapeLine() != lineBefore)
    log("ui: calc tape \"%s\"", calc_.lastTapeLine().c_str());
  return changed ? Refresh::Fast : Refresh::None;
}

Refresh App::tapCalc(int x, int y) {
  const CalcLayout l = calcLayout();
  if (!l.keys.contains(x, y)) return Refresh::None;
  // The whole cell is the key's: the gaps between keys too.
  const int col = std::min(l.cols - 1, (x - l.keys.x) * l.cols / l.keys.w);
  const int row = std::min(l.rows - 1, (y - l.keys.y) * l.rows / l.keys.h);
  return calcKey(calcKeyAt(l, col, row), "tap");
}

Refresh App::calcKeyboard(const keyboard::Key& k) {
  using keyboard::KeyKind;
  if (modeKey(k) != Refresh::None) return Refresh::Fast;
  if (k.kind == KeyKind::Return) return calcKey(CalcKey::Equals, "keyboard");
  if (k.kind == KeyKind::Delete) return calcKey(CalcKey::Back, "keyboard");
  if (k.kind != KeyKind::Char) {
    log("ui: kb ignored screen=calc");
    return Refresh::None;
  }
  const char c = keyboard::keyChar(k, kbShift_);
  if (c >= '0' && c <= '9') return calcKey(calcDigit(c - '0'), "keyboard");
  switch (c) {
    case '.':
    case ',':
      return calcKey(CalcKey::Point, "keyboard");
    case '+':
      return calcKey(CalcKey::Add, "keyboard");
    case '-':
      return calcKey(CalcKey::Subtract, "keyboard");
    case '*':
    case 'x':
    case 'X':
      return calcKey(CalcKey::Multiply, "keyboard");
    case '/':
      return calcKey(CalcKey::Divide, "keyboard");
    case '=':
      return calcKey(CalcKey::Equals, "keyboard");
    case '%':
      return calcKey(CalcKey::Percent, "keyboard");
    case 'c':
    case 'C':
      return calcKey(CalcKey::Clear, "keyboard");
    default:
      log("ui: kb ignored screen=calc");
      return Refresh::None;
  }
}

void App::drawCalc(Surface& s) const {
  const CalcLayout l = calcLayout();
  // The display: a framed field, the number at its right; the memory's M
  // and the operation waiting at its left.
  const Rect& d = l.display;
  s.strokeRoundRect(d.x, d.y, d.w, d.h, Corners::all(10), 3, kBlack);
  const std::string text = shown(calc_.display());
  const int signW = 44;  // the left part, kept for the marks
  const int room = d.w - 20 - signW;
  const Font* f = &fonts::kDigitsMedium;
  if (Surface::textWidth(*f, text.c_str()) > room) f = &fonts::kLargeBold;
  s.textRight(*f, d.right() - 18, d.y + (d.h - f->lineHeight) / 2, text.c_str(), kBlack);
  if (calc_.memory() != 0) s.text(fonts::kBold, d.x + 14, d.y + 6, "M", kBlack);
  if (calc_.pending() != CalcOp::None) {
    const Font& kf = fonts::kLargeBold;
    s.text(kf, d.x + 12, d.bottom() - kf.lineHeight - 2, calcOpSign(calc_.pending()), kBlack);
  }
  // The keys: outlined, = filled as the main key.
  for (int row = 0; row < l.rows; ++row)
    for (int col = 0; col < l.cols; ++col) {
      const CalcKey k = calcKeyAt(l, col, row);
      const Rect r = l.key(col, row);
      const bool main = k == CalcKey::Equals;
      if (main) {
        s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), kBlack);
      } else {
        s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), 3, kBlack);
      }
      // MC, CE, +/− on a narrow key (six across beside the keyboard's
      // strip) in the smaller cut.
      const Font& kf = Surface::textWidth(fonts::kLargeBold, keyLabel(k)) <= r.w - 16 ? fonts::kLargeBold
                                                                                     : fonts::kBold;
      s.textCentered(kf, r.x, r.w, r.y + (r.h - kf.lineHeight) / 2, keyLabel(k), main ? kWhite : kBlack);
    }
}

// --- Recent Calculations -----------------------------------------------------

Refresh App::openCalcTape() {
  overlay_ = Overlay::CalcTape;
  log("ui: dialog open name=calc_tape lines=%d", static_cast<int>(calc_.tape().size()));
  return Refresh::Fast;
}

Rect App::calcTapeRect() const {
  // As tall as its lines, at least three; turned, as many as the area
  // holds. Upright
  // it stands on the area's bottom, as Palm's dialogs did; turned it is
  // centered. It covers the keyboard when that is open.
  const Size a = area();
  const int lines = std::max(3, static_cast<int>(calc_.tape().size()));
  const int full = kTapeFirstLine + kTapePitch * lines + kTapeFoot;
  const int h = std::min(full, a.h - 8);
  const int x = (a.w - kTapeW) / 2;
  if (turned(orientation())) return {x, (a.h - h) / 2, kTapeW, h};
  return {x, a.h - 8 - h, kTapeW, h};
}

Rect App::calcTapeOk() const {
  const Rect r = calcTapeRect();
  return {r.x + kOk.x - kDialog.x, r.bottom() - 80, kOk.w, kOk.h};
}

Refresh App::tapCalcTape(int x, int y) {
  if (calcTapeOk().contains(x, y)) return closeOverlay("ok");
  return Refresh::None;  // modal
}

void App::drawCalcTape(Surface& s) const {
  const Rect r = calcTapeRect();
  chrome::dialogFrame(s, r, "Recent Calculations");
  const Font& f = fonts::kStandard;
  const auto& tape = calc_.tape();
  const int fit = std::max(1, (r.h - kTapeFirstLine - kTapeFoot) / kTapePitch);
  if (tape.empty()) {
    s.textCentered(f, r.x, r.w, r.y + kTapeFirstLine + kTapePitch, "No calculations yet.", kBlack);
  }
  // The newest at the bottom; a line too long for the dialog loses its
  // start.
  const int n = std::min(fit, static_cast<int>(tape.size()));
  const int first = static_cast<int>(tape.size()) - n;
  const int room = r.w - 48;
  for (int i = 0; i < n; ++i) {
    std::string line;
    for (const std::string& t : tape[static_cast<size_t>(first + i)]) line += (line.empty() ? "" : " ") + shown(t);
    if (Surface::textWidth(f, line.c_str()) > room) {
      // Drops whole characters from the start (UTF-8: not inside one).
      while (!line.empty() && Surface::textWidth(f, ("…" + line).c_str()) > room) {
        size_t cut = 1;
        while (cut < line.size() && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) ++cut;
        line.erase(0, cut);
      }
      line = "…" + line;
    }
    s.textRight(f, r.right() - 24, r.y + kTapeFirstLine + i * kTapePitch, line.c_str(), kBlack);
  }
  chrome::commandButton(s, calcTapeOk(), "OK", true);
}

}  // namespace ui
