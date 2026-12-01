// Calc's arithmetic: a pocket calculator, as Palm's Calculator was
// (docs/calc.md). Pure C++, with no drawing: the App's Calc screen
// (app_calc.cpp) presses its keys and shows what it says.
//
//   - Operations chain left to right, as a pocket calculator does:
//     2 + 3 x 4 = is 20. An operator pressed right after another replaces
//     it.
//   - = repeats the last operation: 2 + 3 = = is 8. An operator with no
//     second number takes the first again: 5 + = is 10.
//   - % is a share of the first number: 200 + 10 % is 20, so = makes 220;
//     after x or / it is the number over 100 (50 x 10 % = is 5); alone, the
//     number over 100.
//   - Division by zero, or a result too large to show, is "Error" until C.
//   - Every result is rounded to 12 significant digits (kCalcDigits) before
//     it is kept, so 0.1 + 0.2 is 0.3, not 0.30000000000000004, and those
//     roundings do not add up along a chain.
//   - Memory: M+ and M- add the number shown to it or take it away, MR
//     brings it back as the number being entered, MC clears it. C clears
//     everything but the memory.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ui {

// The most digits a number is typed or shown with.
constexpr int kCalcDigits = 12;
// The last calculations Recent Calculations keeps, oldest first.
constexpr int kCalcTapeLines = 10;

enum class CalcOp : uint8_t { None, Add, Subtract, Multiply, Divide };
// The sign an operation is shown with: "+", "−", "×", "÷" (UTF-8), "" for
// None. And its name for the log: "plus", "minus", "times", "divide".
const char* calcOpSign(CalcOp op);
const char* calcOpLogName(CalcOp op);

enum class CalcKey : uint8_t {
  D0, D1, D2, D3, D4, D5, D6, D7, D8, D9,
  Point, Add, Subtract, Multiply, Divide, Equals,
  Clear,       // C: everything but the memory
  ClearEntry,  // CE: the number being entered
  Negate,      // +/−
  Percent,
  MemClear, MemRecall, MemAdd, MemSubtract,
  Back,        // the docked keyboard's Delete: the last digit typed
};
// The key's name for the log: "7", "point", "plus", "equals", "c", "ce",
// "negate", "percent", "mc", "mr", "m_plus", "m_minus", "back".
const char* calcKeyLogName(CalcKey k);
constexpr CalcKey calcDigit(int d) { return static_cast<CalcKey>(d); }

// `v` rounded to kCalcDigits significant digits.
double calcRound(double v);
// The number as the display shows it, in ASCII: at most kCalcDigits
// digits, "-" for minus. "0", "1234.5", "0.00001234568", "-3"; from 12
// digits before the point, or below 0.00001, with an exponent and an
// 8-digit mantissa: "1.2345679e15", "-2.5e-13", "1e-6".
std::string formatCalcNumber(double v);

class Calc {
 public:
  // A key pressed. False when it changed nothing on the display (a digit
  // past the twelfth, a second point, anything but C while in Error).
  bool press(CalcKey k);

  // What the display shows, in ASCII: the number, as typed while it is
  // typed ("12.", "0.50"), or "Error".
  std::string display() const;
  bool error() const { return error_; }
  // The operation waiting for its second number, shown beside it.
  CalcOp pending() const { return op_; }
  double memory() const { return memory_; }
  // The number on the display (0 in Error).
  double value() const;

  // Recent Calculations: each line's parts, numbers in ASCII and operation
  // signs (calcOpSign), "=" and the result, oldest line first.
  const std::vector<std::vector<std::string>>& tape() const { return tape_; }
  // The tape's last line, in ASCII, for the log: "2 + 3 * 4 = 20".
  std::string lastTapeLine() const;

  // Where Calc was left (as-calc, app_calc.cpp): seven 32-bit words.
  static constexpr int kStateWords = 7;
  void save(uint32_t out[kStateWords]) const;
  // Back to a saved state. The tape is left as it is: it is kept in
  // memory only, until a restart or a deep sleep.
  void load(const uint32_t in[kStateWords]);

 private:
  void typeDigit(char c);
  // `v` becomes the second number (or the first, with no operation): a
  // percentage, the memory, a number made negative.
  void setOperand(double v);
  // The result of an operation, or Error when it is not a number that
  // can be shown.
  void showResult(double v);
  void apply(CalcOp o);

  double acc_ = 0;           // the first number, while an operation waits
  CalcOp op_ = CalcOp::None;
  double x_ = 0;             // the number shown, when not being typed
  std::string entry_ = "0";  // the number being typed
  bool typing_ = false;      // digits go into entry_
  bool operand_ = false;     // the number shown is a new second number
  bool equaled_ = false;     // the last key was =: a digit starts afresh
  bool error_ = false;
  CalcOp lastOp_ = CalcOp::None;  // what = repeats
  double lastOperand_ = 0;
  double memory_ = 0;
  std::vector<std::string> line_;  // the calculation so far, for the tape
  std::vector<std::vector<std::string>> tape_;
};

}  // namespace ui
