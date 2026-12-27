// Preferences > Screen > Black Border: a black border along each of the panel's edges,
// Off, 4, 8 or 12 px wide, the interface laid out inside it. Included at
// the end of test_ui.cpp.
#pragma once

namespace {

// 8 px on every edge: the frame format 9's switch drew.
Settings withBorder(Settings s = testDefaults()) {
  s.border = Border::all(8);
  return s;
}
// The owner's example (2026-12-05): top 8, bottom 12, the sides 4.
constexpr Border kUneven = {{8, 12, 4, 4}};
// Every edge different, to tell them apart turned.
constexpr Border kEachOwn = {{8, 12, 0, 4}};
Settings withBorder(const Border& b, Settings s = testDefaults()) {
  s.border = b;
  return s;
}

// A rect in the app area, on the screen as it is held.
Rect onScreen(const App& app, const Rect& r) {
  const Point p = app.screenPoint({r.x, r.y, 0, 0});
  return {p.x, p.y, r.w, r.h};
}

// The screen inside the border, as held.
Rect insideBorder(const Surface& s, const chrome::Insets& in) {
  return {in.left, in.top, s.width() - in.left - in.right, s.height() - in.top - in.bottom};
}
bool inside(const Rect& outer, const Rect& r) {
  return r.w > 0 && r.h > 0 && r.x >= outer.x && r.y >= outer.y && r.right() <= outer.right() &&
         r.bottom() <= outer.bottom();
}

// Every pixel of the border black, in both render modes.
// `sides` false: but for the left and right as held, which a book's page
// has none of.
bool borderBlack(const App& app, uint32_t t, bool sides = true) {
  bool all = true;
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface f = sc.surface(mode);
    app.draw(f, t);
    chrome::Insets b = chrome::heldBorder(app.settings().border, app.orientation());
    if (!sides) b.left = b.right = 0;
    const Rect in = insideBorder(f, b);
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

bool sameRect(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

void test_black_border() {
  using O = Orientation;
  const Border eight = Border::all(8);
  // The area inside the border: each side in by its width. No border is
  // the whole area.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown})
    CHECK(sameRect(chrome::borderedAreaRect(o, Border::all(0)), chrome::areaRect(o)));
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, eight), {8, 8, 464, 784}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, eight), {8, 8, 784, 464}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, eight), {8, 8, 784, 464}));
  // Each edge is the panel's and keeps its width when the screen turns.
  // Right edge up, the device's right edge is the reader's top, its left
  // the bottom, its top the left, and its bottom (the bar's) the right;
  // right edge down, the opposite.
  CHECK((chrome::heldBorder(kEachOwn, O::Upright) == chrome::Insets{8, 12, 0, 4}));
  CHECK((chrome::heldBorder(kEachOwn, O::RightEdgeUp) == chrome::Insets{4, 0, 8, 12}));
  CHECK((chrome::heldBorder(kEachOwn, O::RightEdgeDown) == chrome::Insets{0, 4, 12, 8}));
  for (O o : {O::RightEdgeUp, O::RightEdgeDown}) {
    // The held top's middle is on the panel edge whose width it takes.
    const Point top = screenToPortrait(o, 400, 0), left = screenToPortrait(o, 0, 240);
    CHECK(top.x == (o == O::RightEdgeUp ? kPortraitW - 1 : 0));
    CHECK(left.y == (o == O::RightEdgeUp ? 0 : kPortraitH - 1));
  }
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, kUneven), {4, 8, 472, 780}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, kUneven), {8, 4, 780, 472}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, kUneven), {12, 4, 780, 472}));
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, kEachOwn), {0, 8, 476, 780}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, kEachOwn), {8, 4, 780, 476}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, kEachOwn), {12, 0, 780, 476}));

  // The rule under the title row goes to the area's edge in each app, held
  // each way: what an app clips its list to, it puts back.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown})
    for (const char* name : {"memos", "tasks", "datebook", "prefs"}) {
      Rig r(withBorder(heldAs(o)));
      bool found = false;
      r.app.devOpenApp(name, r.t, found);
      const Rect a = r.app.screenAreaRect();
      CHECK(found && toneAt(r.app, r.t, a.right() - 1, a.y + chrome::titleRow(lay(), nullptr).h - 2) == kBlack);
    }

  // Screen > Black Border: a row for each edge, Top, Bottom, Left, Right, each
  // Off by default. A new width closes the popup and lays the screen out
  // again with one full refresh, and is stored.
  {
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    CHECK(r.panel("Black Border") == Refresh::Fast);
    CHECK(r.at("screen=prefs:black_border page=1/1 overlay=none"));
    CHECK(logged("ui: prefs panel=black_border from=row"));
    renderBoth(r.app, r.t, "prefs-black-border");
    // A row's picker, where it is drawn, the border counted.
    const auto picker = [&](int e) { return r.app.tapPoint(r.app.prefsControlAt(e)); };
    const auto choose = [&](int e, int choice) {
      const Point p = picker(e);
      CHECK(r.tap(p.x, p.y) == Refresh::Fast);
      CHECK(r.where().find("overlay=popup") != std::string::npos);
      const int sel = borderChoice(r.app.settings().border.px[e]);
      return r.tap(kPopupX(), kPopupItem(0, sel, choice, kBorderChoiceCount));
    };
    {
      const Point p = picker(0);
      CHECK(r.tap(p.x, p.y) == Refresh::Fast);
      CHECK(logged("ui: popup open kind=black_border control=0"));
      renderBoth(r.app, r.t, "prefs-black-border-popup");
      CHECK(r.tap(kPopupX(), kPopupItem(0, 0, 2, kBorderChoiceCount)) == Refresh::Full);
    }
    CHECK(logged("ui: black_border top=8 bottom=0 left=0 right=0 why=preferences"));
    CHECK((r.app.settings().border == Border{{8, 0, 0, 0}}) && r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:black_border page=1/1 overlay=none"));
    CHECK(borderBlack(r.app, r.t));
    CHECK(toneAt(r.app, r.t, 0, 300) == kWhite);  // the left edge: no border
    // The one already set closes the popup as any choice does.
    CHECK(choose(0, 2) != Refresh::Full);
    CHECK(r.where().find("overlay=none") != std::string::npos && !r.app.takeSettingsChanged());
    // Bottom 12, left and right 4: the owner's example.
    CHECK(choose(1, 3) == Refresh::Full);
    CHECK(logged("ui: black_border top=8 bottom=12 left=0 right=0 why=preferences"));
    CHECK(choose(2, 1) == Refresh::Full);
    CHECK(choose(3, 1) == Refresh::Full);
    CHECK(logged("ui: black_border top=8 bottom=12 left=4 right=4 why=preferences"));
    CHECK(r.app.settings().border == kUneven && r.app.takeSettingsChanged());
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-prefs-display");
    // The rows moved in with the area: still where they are drawn.
    const Point done = r.app.tapPoint(r.app.lowerLeftButtonAt(0));
    CHECK(done.x > 4 && done.y < 800);
    // Back to Off on every edge.
    for (int e = 0; e < kEdgeCount; ++e) CHECK(choose(e, 0) == Refresh::Full);
    CHECK(logged("ui: black_border top=0 bottom=0 left=0 right=0 why=preferences"));
    CHECK(!r.app.settings().border.any() && r.app.takeSettingsChanged());
    CHECK(toneAt(r.app, r.t, 0, 300) == kWhite && toneAt(r.app, r.t, 240, 0) == kWhite);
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
    // The launcher's bar floats inside the frame, 8 px in from the area's
    // edges: its top edge runs from near its left to near its right, with
    // paper between it and the border.
    const int top = 8 + chrome::kLauncherBarInset;
    CHECK(toneAt(r.app, r.t, 8 + 16, top) == kBlack && toneAt(r.app, r.t, 471 - 16, top) == kBlack);
    CHECK(toneAt(r.app, r.t, 8 + 2, top + 10) == kWhite && toneAt(r.app, r.t, 471 - 2, top + 10) == kWhite);
    CHECK(toneAt(r.app, r.t, 471, 8 + chrome::kLauncherTop - 4) == kWhite);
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
    CHECK(r.tap(2, firstRow) == Refresh::Fast);  // on the frame: Books, the first app
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=reader"));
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
    // The dialog keeps its margin and its top inside the frame: its
    // buttons, right-aligned, 8 px further down (the top's) than without
    // it and as tall; OK's right 8 px further left (the right side's); the
    // row no wider, as the dialog is 16 px narrower.
    for (int i = 0; i < 3; ++i) {
      const Rect box = onScreen(r.app, r.app.overlayButtonAt(i));
      const Rect was = onScreen(plain.app, plain.app.overlayButtonAt(i));
      CHECK(box.y == was.y + 8 && box.w <= was.w && box.h == was.h);
      if (i == 0) CHECK(box.right() == was.right() - 8);
      CHECK(inside({8, 8, 464, 784}, box));
    }
    // Its frame's left edge is the margin in from the area's: 16 px inside
    // the frame, 16 px from the screen's edge without it.
    const Rect cancel = onScreen(r.app, r.app.overlayButtonAt(1));
    const int m = chrome::dialogMargin(lay());
    CHECK(toneAt(r.app, r.t, 8 + m, cancel.y) == kBlack && toneAt(r.app, r.t, 8 + m - 1, cancel.y) == kWhite);
    CHECK(toneAt(plain.app, plain.t, m, cancel.y) == kBlack && toneAt(plain.app, plain.t, m - 1, cancel.y) == kWhite);
    // Its buttons take taps where they are drawn: Cancel.
    CHECK(tapButton(r, 1) != Refresh::None);
    CHECK(r.at("screen=tasks page=1/1 overlay=none"));
  }

  // The keyboard: across, where it is without the frame, the blank outer
  // sides of its edge keys under it; up by the bottom side, on it. A tap
  // just inside the frame, or on it, types the edge key.
  {
    TestStore st;
    MemoRig r(withBorder(), &st, nullptr);
    r.showEach = false;
    r.openMemos();
    r.tap(200, 8 + listRowY(0));  // Grocery list
    CHECK(r.at("screen=memo:1/9"));
    CHECK(r.keyboardTap() == Refresh::Fast);
    CHECK(r.where().find("kb=letters") != std::string::npos);
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-memo-keyboard");
    const KeyAt q = keyOf('q'), p = keyOf('p');
    CHECK(q.x - 45 / 2 < 9 && p.x + 45 / 2 > 471);  // the edge keys reach the frame
    logLines.clear();
    r.tap(9, q.y + kKbShift - 8);  // just inside the frame: Q
    CHECK(typed(r, "q") || typed(r, "Q"));
    logLines.clear();
    r.tap(479, p.y + kKbShift - 8);  // on the frame, beside P
    CHECK(typed(r, "p") || typed(r, "P"));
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
    const Rect a = chrome::borderedAreaRect(o, eight);
    // The last of the six on the first line opens from just inside the
    // frame's edge: Drive, sixth A to Z.
    const int y = a.y + lay().titleH() + 40;
    const int x = o == O::RightEdgeUp ? a.x + 6 * 115 - 4 : a.x + 6 * 115 - 4;
    CHECK(tapSeen(r, x, y) == Refresh::Fast);
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=drive"));
  }

  // Uneven: top 8, bottom 12, the sides 4. The area is inside each edge's
  // width, and a tap on the border takes what is drawn along the area's
  // edge.
  {
    Rig r(withBorder(kUneven)), plain;
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-uneven-launcher");
    const Point corner = r.app.screenPoint({0, 0, 0, 0});
    CHECK(corner.x == 4 && corner.y == 8);
    const int top = 8 + chrome::kLauncherBarInset;
    CHECK(toneAt(r.app, r.t, 4 + 16, top) == kBlack && toneAt(r.app, r.t, 475 - 16, top) == kBlack);
    const int firstRow = 8 + chrome::kLauncherTop + 40;
    CHECK(r.tap(0, firstRow) == Refresh::Fast);  // on the border: Books, the first app
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=reader"));
  }
  // Uneven sides: the keyboard keeps its place on the screen (it is not
  // centered across the area), and its edge keys take taps on the border.
  {
    TestStore st;
    MemoRig r(withBorder(Border{{8, 0, 0, 12}}), &st, nullptr);
    r.openMemos();
    r.tap(200, 8 + listRowY(0));  // Grocery list
    CHECK(r.at("screen=memo:1/9"));
    CHECK(r.keyboardTap() == Refresh::Fast);
    CHECK(r.where().find("kb=letters") != std::string::npos);
    CHECK(borderBlack(r.app, r.t));
    for (char c : {'q', 'g', 'p'}) {
      logLines.clear();
      const KeyAt k = keyOf(c);
      r.tap(k.x, k.y + kKbShift);
      CHECK(typed(r, std::string(1, c)) || typed(r, std::string(1, char(c - 'a' + 'A'))));
    }
    logLines.clear();
    r.tap(479, keyOf('p').y + kKbShift);  // on the 12 px border, beside P
    CHECK(typed(r, "p") || typed(r, "P"));
  }
  // A dialog upright is centered across the area, so with uneven sides it
  // keeps the same space to the border on each: Task Details.
  {
    TestStore st;
    TaskRig r(&st, nullptr, withBorder(Border{{0, 0, 0, 12}}, onMonday()));
    seedTasks(st, {makeTask("Write thank-you cards", 3, dayOf(2026, 12, 5), false, "")});
    r.openTasks();
    CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
    CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
    CHECK(borderBlack(r.app, r.t));
    for (int i = 0; i < 3; ++i) CHECK(inside({0, 0, 468, 800}, onScreen(r.app, r.app.overlayButtonAt(i))));
    CHECK(tapButton(r, 1) != Refresh::None);  // Cancel, where it is drawn
    CHECK(r.at("screen=tasks page=1/1 overlay=none"));
  }
  // Turned, each edge keeps its width: right edge up the device's top (8)
  // is the reader's left and its sides (4) the reader's top and bottom;
  // the bar's edge (12) is drawn over the bar's outer pixels.
  for (O o : {O::RightEdgeUp, O::RightEdgeDown}) {
    Rig r(withBorder(kUneven, heldAs(o)));
    CHECK(borderBlack(r.app, r.t));
    if (o == O::RightEdgeUp) renderBoth(r.app, r.t, "border-uneven-turned-launcher");
    const Rect a = chrome::borderedAreaRect(o, kUneven);
    const Point corner = r.app.screenPoint({0, 0, 0, 0});
    CHECK(corner.x == a.x && corner.y == a.y && a.y == 4 && a.h == 472);
    CHECK(o == O::RightEdgeUp ? a.x == 8 : a.right() == 800 - 8);
    // The last of the six on the first line opens: Drive.
    const int y = a.y + lay().titleH() + 40;
    const int x = a.x + 6 * 115 - 4;
    CHECK(tapSeen(r, x, y) == Refresh::Fast);
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=drive"));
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
