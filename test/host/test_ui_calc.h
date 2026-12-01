// Calc's host tests (src/ui/calc.h, src/ui/app_calc.cpp), a part of
// test_ui.cpp kept in a file of its own: included there, after the helpers
// it uses (Rig, keyOf, heldAs, takeStateWrites, renderBoth).
#pragma once

namespace {

// Presses the keys a string names, on a Calc: digits, ".", "+-*/=%", and
// C (c), CE (e), +/- (n), MC (k), MR (r), M+ (p), M- (m), Back (b).
void pressAll(Calc& c, const char* keys) {
  for (const char* p = keys; *p; ++p) {
    if (*p == ' ') continue;
    CalcKey k = CalcKey::Equals;
    if (*p >= '0' && *p <= '9') k = calcDigit(*p - '0');
    switch (*p) {
      case '.': k = CalcKey::Point; break;
      case '+': k = CalcKey::Add; break;
      case '-': k = CalcKey::Subtract; break;
      case '*': k = CalcKey::Multiply; break;
      case '/': k = CalcKey::Divide; break;
      case '=': k = CalcKey::Equals; break;
      case '%': k = CalcKey::Percent; break;
      case 'c': k = CalcKey::Clear; break;
      case 'e': k = CalcKey::ClearEntry; break;
      case 'n': k = CalcKey::Negate; break;
      case 'k': k = CalcKey::MemClear; break;
      case 'r': k = CalcKey::MemRecall; break;
      case 'p': k = CalcKey::MemAdd; break;
      case 'm': k = CalcKey::MemSubtract; break;
      case 'b': k = CalcKey::Back; break;
      default: break;
    }
    c.press(k);
  }
}

std::string calcAfter(const char* keys) {
  Calc c;
  pressAll(c, keys);
  return c.display();
}

void test_calc_arithmetic() {
  // Chained left to right, as a pocket calculator does.
  CHECK(calcAfter("2+3*4=") == "20");
  CHECK(calcAfter("2+3*") == "5");  // the first part, worked out at the second sign
  CHECK(calcAfter("10-4-3=") == "3");
  // = again repeats the last operation; a sign with no second number
  // takes the first again.
  CHECK(calcAfter("2+3==") == "8");
  CHECK(calcAfter("2+3===") == "11");
  CHECK(calcAfter("5+=") == "10");
  CHECK(calcAfter("2*==") == "8");
  // A new number then = repeats the operation on it.
  CHECK(calcAfter("2+3=7=") == "10");
  // A sign right after another replaces it.
  CHECK(calcAfter("2+*3=") == "6");
  // A digit after = starts afresh.
  CHECK(calcAfter("2+3=4*2=") == "8");
  // %: a share of the first number with + and -, the number over 100 with
  // x and /, and alone.
  CHECK(calcAfter("200+10%") == "20");
  CHECK(calcAfter("200+10%=") == "220");
  CHECK(calcAfter("200-10%=") == "180");
  CHECK(calcAfter("50*10%=") == "5");
  CHECK(calcAfter("50/10%=") == "500");
  CHECK(calcAfter("8%") == "0.08");
  // Memory: M+ and M- on the number shown, MR as the number entered, MC.
  {
    Calc c;
    pressAll(c, "5p3p");
    CHECK(c.memory() == 8 && c.display() == "3");
    pressAll(c, "2m");
    CHECK(c.memory() == 6);
    pressAll(c, "10+r=");
    CHECK(c.display() == "16");
    pressAll(c, "c");  // C keeps the memory
    CHECK(c.memory() == 6 && c.display() == "0");
    pressAll(c, "k");
    CHECK(c.memory() == 0);
    // A digit after M+ starts a new number.
    pressAll(c, "4p7");
    CHECK(c.display() == "7" && c.memory() == 4);
  }
  // Division by zero is Error until C: every other key does nothing.
  {
    Calc c;
    pressAll(c, "5p5/0=");
    CHECK(c.error() && c.display() == "Error");
    CHECK(!c.press(calcDigit(7)) && !c.press(CalcKey::ClearEntry) && !c.press(CalcKey::Add) &&
          !c.press(CalcKey::MemRecall));
    CHECK(c.display() == "Error");
    CHECK(c.press(CalcKey::Clear));
    CHECK(!c.error() && c.display() == "0" && c.memory() == 5);
    // Also in the middle of a chain.
    pressAll(c, "c6/0+");
    CHECK(c.error());
    CHECK(c.lastTapeLine() == "6 / 0 = Error");
  }
  // No binary-float artefacts: each result is kept to 12 digits.
  CHECK(calcAfter(".1+.2=") == "0.3");
  CHECK(calcAfter(".1+.2-.3=") == "0");
  CHECK(calcAfter(".1*3=") == "0.3");
  CHECK(calcAfter("1/3*3=") == "1");
  CHECK(calcAfter("1/3=") == "0.33333333333");  // 12 places of a 12-digit display
  CHECK(calcAfter("2/3=") == "0.66666666667");
  CHECK(calcAfter("1/8=") == "0.125");
  CHECK(calcAfter("1.1*1.1=") == "1.21");
  CHECK(calcAfter("3-5=") == "-2");
  CHECK(calcAfter("5n") == "-5");
  CHECK(calcAfter("5nn") == "5");
  CHECK(calcAfter("5+n") == "-5");
  CHECK(calcAfter("5+n=") == "0");
  CHECK(calcAfter("0n") == "0");
  CHECK(calcAfter("2+3=n") == "-5");
  // Typing: twelve digits at most, one point, Back, CE.
  CHECK(calcAfter("1234567890123") == "123456789012");
  CHECK(calcAfter("0.12345678901234") == "0.12345678901");
  CHECK(calcAfter("1..2") == "1.2");
  CHECK(calcAfter(".") == "0.");
  CHECK(calcAfter("007") == "7");
  CHECK(calcAfter("123b") == "12");
  CHECK(calcAfter("1bb") == "0");
  CHECK(calcAfter("5+3e4=") == "9");
  CHECK(calcAfter("5+3=b") == "8");  // Back does nothing to a result
  // Long numbers: twelve digits, then an exponent with eight.
  CHECK(calcAfter("999999999999+1=") == "1e12");
  CHECK(calcAfter("123456789012*10=") == "1.2345679e12");
  CHECK(calcAfter("999999999999*999999999999=") == "1e24");
  CHECK(calcAfter("1/1000000=") == "1e-6");
  CHECK(calcAfter("1/100000=") == "0.00001");
  CHECK(calcAfter("2.5/100000000=") == "2.5e-8");
  CHECK(calcAfter("1/100000000000=") == "1e-11");
  CHECK(calcAfter("1/7/1000=") == "0.00014285714");
  {
    // A result of 1e100 or more is Error.
    Calc c;
    pressAll(c, "10000000*=");
    for (int i = 0; i < 12; ++i) c.press(CalcKey::Equals);
    CHECK(c.display() == "1e98" && !c.error());
    c.press(CalcKey::Equals);
    CHECK(c.error());
  }
  CHECK(formatCalcNumber(0) == "0" && formatCalcNumber(-0.0) == "0");
  CHECK(formatCalcNumber(1234.5) == "1234.5");
  CHECK(formatCalcNumber(123456789012.0) == "123456789012");
  CHECK(formatCalcNumber(0.000012345678) == "0.00001234568");
  CHECK(formatCalcNumber(0.0000099999999999999) == "0.00001");
  CHECK(formatCalcNumber(0.0999999999999) == "0.1");
  CHECK(formatCalcNumber(-2.5e-13) == "-2.5e-13");
  CHECK(formatCalcNumber(1e15) == "1e15");
  CHECK(calcRound(0.1 + 0.2) == 0.3);

  // The tape: a line per =, as typed, the last ten.
  {
    Calc c;
    pressAll(c, "2+3*4=");
    CHECK(c.tape().size() == 1 && c.lastTapeLine() == "2 + 3 * 4 = 20");
    const std::vector<std::string> want = {"2", "+", "3", "×", "4", "=", "20"};
    CHECK(c.tape().back() == want);
    pressAll(c, "=");
    CHECK(c.lastTapeLine() == "20 * 4 = 80");
    pressAll(c, "c5-8=");
    CHECK(c.lastTapeLine() == "5 - 8 = -3");
    pressAll(c, "200+10%=");
    CHECK(c.lastTapeLine() == "200 + 20 = 220");
    for (int i = 0; i < 12; ++i) pressAll(c, "1+1=");
    CHECK(static_cast<int>(c.tape().size()) == kCalcTapeLines);
  }

  // Where it was left: seven words, mid-calculation and typing.
  {
    Calc c;
    pressAll(c, "4p12+7");
    uint32_t w[Calc::kStateWords];
    c.save(w);
    Calc back;
    back.load(w);
    CHECK(back.display() == "7" && back.pending() == CalcOp::Add && back.memory() == 4);
    pressAll(back, "5=");  // still being typed: 75
    CHECK(back.display() == "87");
    // After =, = repeats from the saved state.
    back.save(w);
    Calc again;
    again.load(w);
    pressAll(again, "=");
    CHECK(again.display() == "162");
    // Error comes back as Error; a bad operation as none.
    Calc err;
    pressAll(err, "1/0=");
    err.save(w);
    Calc e2;
    e2.load(w);
    CHECK(e2.error());
    w[6] = 7;  // an operation number there is not
    Calc e3;
    e3.load(w);
    CHECK(e3.pending() == CalcOp::None && !e3.error());
    // Nothing saved yet: zeros, a fresh Calc.
    const uint32_t zeros[Calc::kStateWords] = {};
    Calc z;
    z.load(zeros);
    CHECK(z.display() == "0" && z.pending() == CalcOp::None && z.memory() == 0);
  }
}

// The middle of key (col, row), upright with the keyboard closed: the
// display from y 68, 88 px; the keys from y 164 to 712, 12 px in, four
// across and six down.
Point calcKeyAt(int col, int row) {
  const int x0 = 12 + 456 * col / 4, x1 = 12 + 456 * (col + 1) / 4;
  const int y0 = 164 + 548 * row / 6, y1 = 164 + 548 * (row + 1) / 6;
  return {(x0 + x1) / 2, (y0 + y1) / 2};
}
// The upright keypad, as the keys' labels: "M" is M-, "P" M+, "R" MR,
// "K" MC, "C" C, "E" CE, "N" +/-.
const char* const kCalcRows[6] = {"KRmP", "CE%/", "789*", "456-", "123+", "0.N="};
Point calcKey(char k) {
  for (int row = 0; row < 6; ++row)
    for (int col = 0; col < 4; ++col)
      if (kCalcRows[row][col] == k) return calcKeyAt(col, row);
  CHECK(false);
  return {0, 0};
}
void tapKeys(Rig& r, const char* keys) {
  for (const char* p = keys; *p; ++p) {
    const Point at = calcKey(*p);
    r.tap(at.x, at.y);
  }
}

void test_calc_screen() {
  TestStore store;
  Rig r(&store);
  // Calc is a real app now: its icon opens it, where it was left (nothing
  // yet: 0).
  r.tap(kCell(0), kRow(0));
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=calc page=1/1 overlay=none"));
  CHECK(logged("ui: app state load app=calc display=\"0\" pending=none memory=0"));
  renderBoth(r.app, r.t, "calc");

  // Each key is one fast refresh; a key that changes nothing, none.
  const Point seven = calcKey('7');
  CHECK(r.tap(seven.x, seven.y) == Refresh::Fast);
  CHECK(logged("ui: calc key=7 display=\"7\" pending=none memory=0 from=tap"));
  CHECK(r.tap(calcKey('C').x, calcKey('C').y) == Refresh::Fast);
  CHECK(r.tap(calcKey('C').x, calcKey('C').y) == Refresh::None);
  // A tap in the gap between two keys is the key whose cell it is in.
  CHECK(r.tap(12 + 114, 164 + 91 * 2 + 45) == Refresh::Fast);  // 8's left edge
  CHECK(logged("ui: calc key=8 "));
  // The display takes no tap.
  CHECK(r.tap(240, 110) == Refresh::None);
  tapKeys(r, "C");
  // Mid-calculation: 5 in the memory, 12 + 7 x waiting.
  tapKeys(r, "5P12+7*");
  CHECK(logged("ui: calc key=times display=\"19\" pending=times memory=5 from=tap"));
  renderBoth(r.app, r.t, "calc-mid");
  tapKeys(r, "3=");
  CHECK(logged("ui: calc tape \"12 + 7 * 3 = 57\""));
  // Error, until C.
  tapKeys(r, "8/0=");
  CHECK(logged("ui: calc key=equals display=\"Error\" pending=none memory=5 from=tap"));
  renderBoth(r.app, r.t, "calc-error");
  CHECK(r.tap(seven.x, seven.y) == Refresh::None);
  tapKeys(r, "C");
  tapKeys(r, ".1+.2=");
  CHECK(logged("ui: calc key=equals display=\"0.3\" pending=none memory=5 from=tap"));

  // Options: Recent Calculations… and About, no Preferences and no Edit.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  renderBoth(r.app, r.t, "calc-menu");
  CHECK(r.tap(150, 54 + 6 + 30) == Refresh::Fast);
  CHECK(logged("ui: menu item=\"Recent Calculations…\""));
  CHECK(r.at("screen=calc page=1/1 overlay=calc_tape"));
  CHECK(logged("ui: dialog open name=calc_tape lines=3"));
  renderBoth(r.app, r.t, "calc-tape");
  CHECK(r.tap(240, 400) == Refresh::None);  // modal
  // OK: 40 px in, 80 px above the dialog's foot (712).
  CHECK(r.tap(8 + 32 + 70, 712 - 80 + 28) != Refresh::None);
  CHECK(r.at("screen=calc page=1/1 overlay=none"));

  // Leaving it writes where it was, once; it opens there again.
  takeStateWrites(r);
  tapKeys(r, "C4+");
  r.key(Key::BottomButton);
  const uint32_t calcBit = 1u << r.app.appPrefs().find("calc", AppPrefsKind::Unsaved);
  CHECK(takeStateWrites(r) == calcBit);
  CHECK(logged("ui: app state save app=calc display=\"4\" pending=plus memory=5 changed=1 why=home"));
  r.tap(kCell(0), kRow(0));
  r.after();
  CHECK(logged("ui: app state load app=calc display=\"4\" pending=plus memory=5"));
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == 0);  // left as it was
  // Across a restart: the record as NVS holds it.
  {
    AppPrefs nvs = organizerAppPrefs();
    std::vector<uint8_t> bytes;
    const int a = r.app.appPrefs().find("calc", AppPrefsKind::Unsaved);
    r.app.appPrefs().encode(a, bytes);
    CHECK(bytes.size() == kAppPrefsHeaderBytes + 4 * 7 + 4);
    CHECK(nvs.decode(a, bytes.data(), bytes.size()) == AppPrefsLoad::Loaded);
    Rig q(&store);
    q.app.setAppPrefs(nvs);
    q.tap(kCell(0), kRow(0));
    q.after();
    tapKeys(q, "6=");
    CHECK(logged("ui: calc key=equals display=\"10\" pending=none memory=5 from=tap"));
  }

  // Asleep in Calc: the sleep record says so, and a deep sleep's wake
  // opens it where it was.
  r.tap(kCell(0), kRow(0));
  r.after();
  tapKeys(r, "9");
  r.app.sleep(r.t, 80);
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 8);
  {
    Rig w(&store);
    w.app.setAppPrefs(r.app.appPrefs());
    w.app.restore(rs, w.t, rs.clockMs);
    CHECK(w.at("screen=calc page=1/1 overlay=none"));
    CHECK(logged("ui: app state load app=calc display=\"9\" pending=plus memory=5"));
  }
  r.app.wake(r.t + 1000, r.app.clockMs(r.t));

  // The docked keyboard types into it, on its numbers.
  tapKeys(r, "C");
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=calc page=1/1 overlay=none kb=numbers"));
  const KeyAt one = keyOf('1'), two = keyOf('2'), slash = keyOf('/');
  r.tap(one.x, one.y);
  r.tap(two.x, two.y);
  r.tap(slash.x, slash.y);
  CHECK(logged("ui: calc key=divide display=\"12\" pending=divide memory=5 from=keyboard"));
  r.tap(kReturn.x, kReturn.y);  // = (Return)
  CHECK(logged("ui: calc key=equals display=\"1\" pending=none memory=5 from=keyboard"));
  r.tap(one.x, one.y);
  r.tap(kDel.x, kDel.y);  // Back
  CHECK(logged("ui: calc key=back display=\"0\" pending=none memory=5 from=keyboard"));
  renderBoth(r.app, r.t, "calc-keyboard");
  r.tap(kBarKeyboard, kBarY);
  CHECK(r.at("screen=calc page=1/1 overlay=none"));

  // Turned: six across and four down, beside the bar, and beside the
  // keyboard's strip.
  {
    Rig t(heldAs(Orientation::RightEdgeUp), &store, nullptr);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=calc page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-calc");
    // The keyboard: its Keyboard slot, the bar's second from the bottom.
    const Rect slot = chrome::deviceBarSlot(1, 5, Orientation::RightEdgeUp);
    const Point kb = screenToPortrait(Orientation::RightEdgeUp, slot.x + slot.w / 2, slot.y + slot.h / 2);
    t.tap(kb.x, kb.y);
    CHECK(t.at("screen=calc page=1/1 overlay=none kb=numbers held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-calc-keyboard");
  }
}

}  // namespace
