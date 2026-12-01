#include "calc.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui {

namespace {

// Results this large or larger are Error: the display's exponent has two
// digits.
constexpr double kCalcLimit = 1e100;
// Scientific notation shows this many significant digits.
constexpr int kExponentDigits = 8;
// The smallest exponent shown without one: 0.00001234568 keeps seven
// significant digits of twelve places; 0.000001 is 1e-6.
constexpr int kFixedFrom = -5;

// The significant digits of |v| at `sig` digits, trailing zeros dropped,
// and its decimal exponent: 1234.5 at 12 is "12345", 3.
void digitsOf(double v, int sig, std::string& digits, int& exponent) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*e", sig - 1, std::fabs(v));
  digits.clear();
  const char* p = buf;
  for (; *p && *p != 'e'; ++p)
    if (*p >= '0' && *p <= '9') digits += *p;
  exponent = *p == 'e' ? std::atoi(p + 1) : 0;
  while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
}

bool showable(double v) { return std::isfinite(v) && std::fabs(v) < kCalcLimit; }

std::string fixed(bool negative, const std::string& d, int e) {
  std::string out = negative ? "-" : "";
  if (e >= 0) {
    for (int i = 0; i <= e; ++i) out += i < static_cast<int>(d.size()) ? d[static_cast<size_t>(i)] : '0';
    if (static_cast<int>(d.size()) > e + 1) out += "." + d.substr(static_cast<size_t>(e + 1));
  } else {
    out += "0." + std::string(static_cast<size_t>(-e - 1), '0') + d;
  }
  return out;
}

double compute(double a, CalcOp op, double b, bool& error) {
  double r = 0;
  switch (op) {
    case CalcOp::Add:
      r = a + b;
      break;
    case CalcOp::Subtract:
      r = a - b;
      break;
    case CalcOp::Multiply:
      r = a * b;
      break;
    case CalcOp::Divide:
      if (b == 0) {
        error = true;
        return 0;
      }
      r = a / b;
      break;
    case CalcOp::None:
      r = b;
      break;
  }
  r = calcRound(r);
  error = !showable(r);
  return error ? 0 : r;
}

uint64_t bitsOf(double v) {
  uint64_t b;
  std::memcpy(&b, &v, sizeof(b));
  return b;
}
double fromBits(uint32_t lo, uint32_t hi) {
  const uint64_t b = static_cast<uint64_t>(hi) << 32 | lo;
  double v;
  std::memcpy(&v, &b, sizeof(v));
  return showable(v) ? v : 0;
}

}  // namespace

const char* calcOpSign(CalcOp op) {
  switch (op) {
    case CalcOp::Add:
      return "+";
    case CalcOp::Subtract:
      return "−";
    case CalcOp::Multiply:
      return "×";
    case CalcOp::Divide:
      return "÷";
    case CalcOp::None:
      break;
  }
  return "";
}

const char* calcOpLogName(CalcOp op) {
  switch (op) {
    case CalcOp::Add:
      return "plus";
    case CalcOp::Subtract:
      return "minus";
    case CalcOp::Multiply:
      return "times";
    case CalcOp::Divide:
      return "divide";
    case CalcOp::None:
      break;
  }
  return "none";
}

const char* calcKeyLogName(CalcKey k) {
  static const char* const kNames[] = {"0",      "1",      "2",       "3",     "4",      "5",       "6",
                                       "7",      "8",      "9",       "point", "plus",   "minus",   "times",
                                       "divide", "equals", "c",       "ce",    "negate", "percent", "mc",
                                       "mr",     "m_plus", "m_minus", "back"};
  return kNames[static_cast<int>(k)];
}

double calcRound(double v) {
  if (!std::isfinite(v) || v == 0) return v == 0 ? 0 : v;
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*e", kCalcDigits - 1, v);
  return std::strtod(buf, nullptr);
}

std::string formatCalcNumber(double v) {
  if (v == 0 || !std::isfinite(v)) return "0";
  const bool negative = v < 0;
  std::string d;
  int e;
  digitsOf(v, kCalcDigits, d, e);
  if (e < kCalcDigits && e >= kFixedFrom) {
    // A number below 1 spends a digit on each zero after the point: at
    // most kCalcDigits in all, as a pocket calculator's display holds.
    // The rounding may carry into a new place (0.0999...), which fixed()
    // takes as it comes.
    if (e < 0 && static_cast<int>(d.size()) > kCalcDigits + e) digitsOf(v, kCalcDigits + e, d, e);
    return fixed(negative, d, e);
  }
  digitsOf(v, kExponentDigits, d, e);
  std::string out = negative ? "-" : "";
  out += d.substr(0, 1);
  if (d.size() > 1) out += "." + d.substr(1);
  return out + "e" + std::to_string(e);
}

bool Calc::press(CalcKey k) {
  if (error_ && k != CalcKey::Clear) return false;
  const std::string shownBefore = display();
  const CalcOp opBefore = op_;
  const double memoryBefore = memory_;
  switch (k) {
    case CalcKey::Point:
      typeDigit('.');
      break;
    case CalcKey::Add:
      apply(CalcOp::Add);
      break;
    case CalcKey::Subtract:
      apply(CalcOp::Subtract);
      break;
    case CalcKey::Multiply:
      apply(CalcOp::Multiply);
      break;
    case CalcKey::Divide:
      apply(CalcOp::Divide);
      break;
    case CalcKey::Equals:
      if (op_ != CalcOp::None) {
        // With no second number, the first again: 5 + = is 10.
        const double operand = operand_ ? value() : acc_;
        line_.push_back(formatCalcNumber(operand));
        lastOp_ = op_;
        lastOperand_ = operand;
        const CalcOp o = op_;
        op_ = CalcOp::None;
        line_.push_back("=");
        bool error = false;
        const double r = compute(acc_, o, operand, error);
        showResult(error ? NAN : r);
      } else if (lastOp_ != CalcOp::None) {
        // Again: the last operation, on the number shown.
        const double a = value();
        line_ = {formatCalcNumber(a), calcOpSign(lastOp_), formatCalcNumber(lastOperand_), "="};
        bool error = false;
        const double r = compute(a, lastOp_, lastOperand_, error);
        showResult(error ? NAN : r);
      } else {
        x_ = value();
        typing_ = false;
      }
      break;
    case CalcKey::Clear: {
      const double memory = memory_;
      auto tape = std::move(tape_);
      *this = Calc();
      memory_ = memory;
      tape_ = std::move(tape);
      return display() != shownBefore || opBefore != CalcOp::None;
    }
    case CalcKey::ClearEntry:
      entry_ = "0";
      typing_ = true;
      operand_ = true;
      equaled_ = false;
      break;
    case CalcKey::Negate:
      if (typing_) {
        if (entry_[0] == '-') {
          entry_.erase(0, 1);
        } else if (entry_ != "0") {
          entry_.insert(0, 1, '-');
        }
      } else if (value() != 0) {
        setOperand(-value());
      }
      break;
    case CalcKey::Percent: {
      const double v = value();
      setOperand(op_ == CalcOp::Add || op_ == CalcOp::Subtract ? acc_ * v / 100 : v / 100);
      break;
    }
    case CalcKey::MemClear:
      memory_ = 0;
      break;
    case CalcKey::MemRecall:
      setOperand(memory_);
      break;
    case CalcKey::MemAdd:
    case CalcKey::MemSubtract: {
      const double v = value();
      const double m = calcRound(k == CalcKey::MemAdd ? memory_ + v : memory_ - v);
      if (showable(m)) memory_ = m;
      // The number stays shown; the next digit starts a new one.
      x_ = v;
      typing_ = false;
      break;
    }
    case CalcKey::Back:
      if (!typing_) break;
      entry_.pop_back();
      if (entry_.empty() || entry_ == "-") entry_ = "0";
      break;
    default:
      typeDigit(static_cast<char>('0' + static_cast<int>(k)));
      break;
  }
  return display() != shownBefore || op_ != opBefore || memory_ != memoryBefore || error_;
}

void Calc::typeDigit(char c) {
  if (!typing_) {
    entry_ = "0";
    typing_ = true;
    operand_ = true;
    if (equaled_) line_.clear();
    equaled_ = false;
  }
  if (c == '.') {
    if (entry_.find('.') == std::string::npos) entry_ += '.';
    return;
  }
  int digits = 0;
  for (char ch : entry_) digits += ch >= '0' && ch <= '9' ? 1 : 0;
  if (entry_ == "0" || entry_ == "-0") {
    entry_.back() = c;
    return;
  }
  if (digits >= kCalcDigits) return;
  entry_ += c;
}

void Calc::setOperand(double v) {
  v = calcRound(v);
  if (!showable(v)) {
    error_ = true;
    return;
  }
  x_ = v == 0 ? 0 : v;
  typing_ = false;
  operand_ = true;
  if (equaled_) line_.clear();
  equaled_ = false;
}

void Calc::showResult(double v) {
  typing_ = false;
  operand_ = false;
  if (std::isnan(v)) {
    error_ = true;
    line_.push_back("Error");
  } else {
    acc_ = x_ = v;
    line_.push_back(formatCalcNumber(v));
    equaled_ = true;
  }
  tape_.push_back(line_);
  if (static_cast<int>(tape_.size()) > kCalcTapeLines) tape_.erase(tape_.begin());
  line_.clear();
}

void Calc::apply(CalcOp o) {
  const double v = value();
  if (op_ != CalcOp::None && operand_) {
    // Left to right: what waits is worked out first.
    line_.push_back(formatCalcNumber(v));
    bool error = false;
    const double r = compute(acc_, op_, v, error);
    if (error) {
      op_ = CalcOp::None;
      line_.push_back("=");
      showResult(NAN);
      return;
    }
    acc_ = r;
  } else if (op_ == CalcOp::None) {
    acc_ = v;
    line_ = {formatCalcNumber(v)};
  } else if (!line_.empty()) {
    line_.pop_back();  // another operation in place of the one waiting
  }
  line_.push_back(calcOpSign(o));
  op_ = o;
  x_ = acc_;
  typing_ = false;
  operand_ = false;
  equaled_ = false;
}

std::string Calc::display() const {
  if (error_) return "Error";
  return typing_ ? entry_ : formatCalcNumber(x_);
}

double Calc::value() const {
  if (error_) return 0;
  if (!typing_) return x_;
  const double v = calcRound(std::strtod(entry_.c_str(), nullptr));
  return v == 0 ? 0 : v;
}

std::string Calc::lastTapeLine() const {
  if (tape_.empty()) return "";
  std::string out;
  for (const std::string& t : tape_.back()) {
    if (!out.empty()) out += ' ';
    out += t == calcOpSign(CalcOp::Subtract) ? "-" : t == calcOpSign(CalcOp::Multiply) ? "*"
           : t == calcOpSign(CalcOp::Divide) ? "/" : t;
  }
  return out;
}

void Calc::save(uint32_t out[kStateWords]) const {
  const uint64_t x = bitsOf(value());
  // The first number while an operation waits; else what = repeats.
  const uint64_t a = bitsOf(op_ != CalcOp::None ? acc_ : lastOperand_);
  const uint64_t m = bitsOf(memory_);
  out[0] = static_cast<uint32_t>(x);
  out[1] = static_cast<uint32_t>(x >> 32);
  out[2] = static_cast<uint32_t>(a);
  out[3] = static_cast<uint32_t>(a >> 32);
  out[4] = static_cast<uint32_t>(m);
  out[5] = static_cast<uint32_t>(m >> 32);
  out[6] = static_cast<uint32_t>(op_) | static_cast<uint32_t>(lastOp_) << 3 | (typing_ ? 1u : 0u) << 6 |
           (operand_ ? 1u : 0u) << 7 | (equaled_ ? 1u : 0u) << 8 | (error_ ? 1u : 0u) << 9;
}

void Calc::load(const uint32_t in[kStateWords]) {
  auto tape = std::move(tape_);
  *this = Calc();
  tape_ = std::move(tape);
  const auto op = [](uint32_t v) { return v <= static_cast<uint32_t>(CalcOp::Divide) ? static_cast<CalcOp>(v) : CalcOp::None; };
  x_ = fromBits(in[0], in[1]);
  const double a = fromBits(in[2], in[3]);
  memory_ = fromBits(in[4], in[5]);
  op_ = op(in[6] & 7);
  lastOp_ = op(in[6] >> 3 & 7);
  (op_ != CalcOp::None ? acc_ : lastOperand_) = a;
  if (op_ == CalcOp::None) acc_ = x_;
  operand_ = (in[6] >> 7 & 1) != 0;
  equaled_ = (in[6] >> 8 & 1) != 0;
  error_ = (in[6] >> 9 & 1) != 0;
  // A number being typed goes on being typed, from its digits.
  if ((in[6] >> 6 & 1) != 0 && !error_) {
    typing_ = true;
    entry_ = formatCalcNumber(x_);
    if (entry_.find('e') != std::string::npos) {
      typing_ = false;
    }
  }
  if (op_ != CalcOp::None) line_ = {formatCalcNumber(acc_), calcOpSign(op_)};
}

}  // namespace ui
