// Preferences > Display > Black border: an 8 px black frame around the
// whole screen, the interface laid out inside it. Included at the end of
// test_ui.cpp.
#pragma once

namespace {

Settings withBorder(Settings s = testDefaults()) {
  s.blackBorder = true;
  return s;
}

// A rect in the app area, on the screen as it is held.
Rect onScreen(const App& app, const Rect& r) {
  const Point p = app.screenPoint({r.x, r.y, 0, 0});
  return {p.x, p.y, r.w, r.h};
}

// The screen inside the frame.
Rect insideBorder(const Surface& s) {
  return {chrome::kBorderW, chrome::kBorderW, s.width() - 2 * chrome::kBorderW, s.height() - 2 * chrome::kBorderW};
}
bool inside(const Rect& outer, const Rect& r) {
  return r.w > 0 && r.h > 0 && r.x >= outer.x && r.y >= outer.y && r.right() <= outer.right() &&
         r.bottom() <= outer.bottom();
}

// Every pixel of the outer kBorderW px black, in both render modes.
bool borderBlack(const App& app, uint32_t t) {
  bool all = true;
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface f = sc.surface(mode);
    app.draw(f, t);
    const Rect in = insideBorder(f);
    for (int y = 0; y < f.height(); ++y)
      for (int x = 0; x < f.width(); ++x)
        if (!in.contains(x, y)) all = all && f.at(x, y) == kBlack;
  }
  return all;
}

// The tone at (x, y) of what `app` draws (Gray4).
uint8_t toneAt(const App& app, uint32_t t, int x, int y) {
  Screen sc;
  Surface f = sc.surface(RenderMode::Gray4);
  app.draw(f, t);
  return f.at(x, y);
}

}  // namespace

void test_black_border() {
  using O = Orientation;
  const int b = chrome::kBorderW;
  CHECK(b == 8);
  // The area inside the frame: kBorderW less on each side that meets the
  // screen's edge, the side against the device bar kept.
  CHECK(chrome::borderedAreaRect(O::Upright).x == 8 && chrome::borderedAreaRect(O::Upright).y == 8 &&
        chrome::borderedAreaRect(O::Upright).w == 464 && chrome::borderedAreaRect(O::Upright).h == 712);
  CHECK(chrome::borderedAreaRect(O::RightEdgeUp).x == 8 && chrome::borderedAreaRect(O::RightEdgeUp).w == 712 &&
        chrome::borderedAreaRect(O::RightEdgeUp).h == 464);
  CHECK(chrome::borderedAreaRect(O::RightEdgeDown).x == 80 && chrome::borderedAreaRect(O::RightEdgeDown).w == 712);

  // The Display panel: Black border, off by default. On closes the popup
  // and lays the screen out again with one full refresh, and is stored.
  {
    Rig r;
    r.tap(kCell(0), kRow(1));
    r.after();
    CHECK(r.panel("Display") == Refresh::Fast);
    CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
    CHECK(logged("ui: prefs panel=display from=index"));
    renderBoth(r.app, r.t, "prefs-display");
    // Its label ends where the Buttons panel's do, and starts 8 px or more
    // inside the frame in every font.
    CHECK(Surface::textWidth(fonts::kBold, "Black border:") <= 252 - 16);
    // The picker, where it is drawn: upright the panel keeps its place
    // across (centered in the narrower area), 8 px lower with the frame.
    const Rect pick = chrome::pickerRowRect(252, prefsY(96), "Off", lay());
    const int x = pick.x + pick.w / 2, row = pick.y + pick.h / 2;
    CHECK(r.tap(x, row) == Refresh::Fast);
    CHECK(logged("ui: popup open kind=black_border"));
    renderBoth(r.app, r.t, "prefs-display-popup");
    CHECK(r.tap(x, kPopupItem(prefsY(96), 0, 1, 2)) == Refresh::Full);
    CHECK(logged("ui: black_border=on why=preferences"));
    CHECK(r.app.settings().blackBorder && r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-prefs-display");
    // The row moved in with the area: still where it is drawn. The one
    // already set closes the popup as any choice does; Off goes back,
    // with a full refresh.
    const Point p = r.app.tapPoint(r.app.lowerLeftButtonAt(0));
    CHECK(p.x > 8 && p.y < 720);
    CHECK(r.tap(x, row + 8) == Refresh::Fast);
    CHECK(r.tap(x, kPopupItem(prefsY(96), 1, 1, 2)) != Refresh::Full);
    CHECK(r.app.settings().blackBorder && !r.app.takeSettingsChanged());
    CHECK(r.tap(x, row + 8) == Refresh::Fast);
    CHECK(r.tap(x, kPopupItem(prefsY(96), 1, 0, 2)) == Refresh::Full);
    CHECK(logged("ui: black_border=off why=preferences"));
    CHECK(!r.app.settings().blackBorder && r.app.takeSettingsChanged());
    CHECK(toneAt(r.app, r.t, 0, 300) == kWhite);
  }

  // The launcher: the frame all round, the title row inside it, and a tap
  // just inside the frame's inner edge, or on the frame, takes what is
  // drawn there: the category picker at the top right, the first app at
  // the left.
  {
    Rig r(withBorder());
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-launcher");
    // The title row's rule runs inside the frame, from its left to its
    // right edge (its 4 px rule at y 52 of the area).
    const int rule = 8 + lay().titleH() - 2;
    CHECK(toneAt(r.app, r.t, 8, rule) == kBlack && toneAt(r.app, r.t, 471, rule) == kBlack);
    CHECK(toneAt(r.app, r.t, 471, rule + 6) == kWhite);
    CHECK(r.tap(480 - 9, 8 + 10) == Refresh::Fast);
    CHECK(r.at("screen=launcher page=1/1 overlay=popup"));
    renderBoth(r.app, r.t, "border-launcher-picker");
    // Its list keeps 8 px to the frame, as it keeps to the screen's edge
    // without one.
    const Rect item = onScreen(r.app, r.app.popupItemRect(0));
    CHECK(item.y - 6 == 8 + 8);
    r.tap(240, 600);  // outside: closes
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    const int firstRow = 8 + lay().titleH() + 40;
    CHECK(r.tap(2, firstRow) == Refresh::Fast);  // on the frame: Calc, the first app
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=calc"));
  }

  // Memos with the category picker's list open at the top right: inside
  // the frame, 8 px from it, as without the frame from the screen's edge.
  {
    TestStore st;
    MemoRig r(withBorder(), &st, nullptr);
    r.openMemos();
    CHECK(r.at("screen=memos page=1/1 overlay=none"));
    CHECK(r.tap(480 - 20, 8 + 20) == Refresh::Fast);  // the picker, "All"
    CHECK(r.at("screen=memos page=1/1 overlay=popup"));
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-memos-picker");
    const Rect first = onScreen(r.app, r.app.popupItemRect(0));
    const Rect box = {first.x, first.y - 6, first.w, 0};
    CHECK(box.y == 16 && box.right() == 480 - 16);
    // The gap between the list and the frame is white.
    CHECK(toneAt(r.app, r.t, box.right() + 4, box.y + 20) == kWhite);
    CHECK(toneAt(r.app, r.t, box.x + 40, box.y - 4) == kWhite);
  }

  // Task Details: where it is without the frame, inside it.
  {
    TestStore st;
    TaskRig r(&st, nullptr, withBorder(onMonday()));
    seedTasks(st, {makeTask("Write thank-you cards", 3, dayOf(2026, 12, 5), false, "")});
    r.openTasks();
    CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
    CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-tasks-details");
    TestStore st2;
    TaskRig plain(&st2);
    seedTasks(st2, {makeTask("Write thank-you cards", 3, dayOf(2026, 12, 5), false, "")});
    plain.openTasks();
    tapLowerLeft(plain, 1);
    for (int i = 0; i < 3; ++i) {
      const Rect box = onScreen(r.app, r.app.overlayButtonAt(i));
      const Rect was = onScreen(plain.app, plain.app.overlayButtonAt(i));
      CHECK(box.x == was.x && box.y == was.y && box.w == was.w && box.h == was.h);
      CHECK(inside({8, 8, 464, 712}, box));
    }
    // Its frame's left and right edges are drawn just inside the frame:
    // as without the frame, 8 px from the screen's edges.
    const Rect cancel = onScreen(r.app, r.app.overlayButtonAt(1));
    if (lay().px(464) == 464) CHECK(toneAt(r.app, r.t, 8, cancel.y) == kBlack && toneAt(r.app, r.t, 471, cancel.y) == kBlack);
    if (lay().px(464) == 464) CHECK(toneAt(plain.app, plain.t, 8, cancel.y) == kBlack && toneAt(plain.app, plain.t, 471, cancel.y) == kBlack);
    // Its buttons take taps where they are drawn: Cancel.
    CHECK(tapButton(r, 1) != Refresh::None);
    CHECK(r.at("screen=tasks page=1/1 overlay=none"));
  }

  // The keyboard: where it is without the frame, the blank outer sides of
  // its edge keys under it. A tap just inside the frame, or on it, types
  // the edge key.
  {
    TestStore st;
    MemoRig r(withBorder(), &st, nullptr);
    r.showEach = false;
    r.openMemos();
    r.tap(200, 8 + listRowY(0));  // Grocery list
    CHECK(r.at("screen=memo:1/9"));
    CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
    CHECK(r.where().find("kb=letters") != std::string::npos);
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-memo-keyboard");
    const KeyAt q = keyOf('q'), p = keyOf('p');
    CHECK(q.x - 45 / 2 < 9 && p.x + 45 / 2 > 471);  // the edge keys reach the frame
    logLines.clear();
    r.tap(9, q.y);  // just inside the frame: Q
    CHECK(logged("ui: kb key=q") || logged("ui: kb key=Q"));
    logLines.clear();
    r.tap(479, p.y);  // on the frame, beside P
    CHECK(logged("ui: kb key=p") || logged("ui: kb key=P"));
    // A letter redraws only the cursor's line, its band still on whole
    // bytes of the panel, and leaves what a whole draw would (show()).
    {
      Surface k = r.kept.surface(r.mode);
      r.app.draw(k, r.t);  // what the panel shows now, drawn whole
      presentMono(k, r.keptFrame.data(), kWidthBytes);
    }
    r.showEach = true;
    CHECK(r.press(keyOf('a')) == Refresh::CursorLine);
    CHECK(r.press(keyOf('b')) == Refresh::CursorLine);
    r.show();
    CHECK(r.app.cursorLineBand().y % 8 == 0);
  }

  // Turned: the frame on the three sides away from the bar, the launcher
  // inside it, six to a line.
  for (O o : {O::RightEdgeUp, O::RightEdgeDown}) {
    Rig r(withBorder(heldAs(o)));
    CHECK(borderBlack(r.app, r.t));
    if (o == O::RightEdgeUp) renderBoth(r.app, r.t, "border-turned-launcher");
    const Rect a = chrome::borderedAreaRect(o);
    // The last of the six on the first line opens from just inside the
    // frame's edge: Reader, sixth A to Z.
    const int y = a.y + lay().titleH() + 40;
    const int x = o == O::RightEdgeUp ? a.x + 6 * 115 - 4 : a.x + 6 * 115 - 4;
    CHECK(tapSeen(r, x, y) == Refresh::Fast);
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=reader"));
  }

  // The sleep screen is black to its edges already: the frame changes
  // nothing there.
  {
    Rig on(withBorder()), off;
    on.app.sleep(on.t, 87);
    off.app.sleep(off.t, 87);
    Screen a, c;
    Surface fa = a.surface(RenderMode::Gray4), fc = c.surface(RenderMode::Gray4);
    on.app.draw(fa, on.t);
    off.app.draw(fc, off.t);
    CHECK(a.px == c.px);
  }
}
