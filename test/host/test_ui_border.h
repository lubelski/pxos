// Preferences > Display: a black border along each of the panel's edges,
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
bool borderBlack(const App& app, uint32_t t) {
  bool all = true;
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface f = sc.surface(mode);
    app.draw(f, t);
    const Rect in = insideBorder(f, chrome::heldBorder(app.settings().border, app.orientation()));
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
  // The area inside the border: each side that meets the screen's edge in
  // by its width, the side against the device bar kept. No border is the
  // whole area.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown})
    CHECK(sameRect(chrome::borderedAreaRect(o, Border::all(0)), chrome::areaRect(o)));
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, eight), {8, 8, 464, 712}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, eight), {8, 8, 712, 464}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, eight), {80, 8, 712, 464}));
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
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, kUneven), {4, 8, 472, 712}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, kUneven), {8, 4, 712, 472}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, kUneven), {80, 4, 712, 472}));
  CHECK(sameRect(chrome::borderedAreaRect(O::Upright, kEachOwn), {0, 8, 476, 712}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeUp, kEachOwn), {8, 4, 712, 476}));
  CHECK(sameRect(chrome::borderedAreaRect(O::RightEdgeDown, kEachOwn), {80, 0, 712, 476}));

  // The Display panel: a row for each edge, Top, Bottom, Left, Right, each
  // Off by default. A new width closes the popup and lays the screen out
  // again with one full refresh, and is stored.
  {
    Rig r;
    r.tap(kCell(0), kRow(1));
    r.after();
    CHECK(r.panel("Display") == Refresh::Fast);
    CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
    CHECK(logged("ui: prefs panel=display from=index"));
    renderBoth(r.app, r.t, "prefs-display");
    // "Black border:" on its own line, then the four rows, their labels
    // ending where the other panels' do and starting clear of a 12 px
    // border on both sides (the panel centered in the narrower area).
    CHECK(Surface::textWidth(fonts::kBold, "Black border:") <= 480 - 32);
    for (const char* label : {"Top:", "Bottom:", "Left:", "Right:"})
      CHECK(Surface::textWidth(fonts::kBold, label) <= 228 - 16);
    constexpr int kRowTop[kEdgeCount] = {120, 202, 284, 366};
    // A row's picker, where it is drawn: the panel keeps its 480 px layout,
    // centered across the area, so it moves by half the sides' difference,
    // and down by the top's width.
    const auto picker = [&](int e) {
      const Border& b = r.app.settings().border;
      const Rect pick = chrome::pickerRowRect(228, prefsY(kRowTop[e]), kBorderWidthNames[borderChoice(b.px[e])], lay());
      return Point{pick.x + pick.w / 2 + (b.width(Edge::Left) - b.width(Edge::Right)) / 2,
                   pick.y + pick.h / 2 + b.width(Edge::Top)};
    };
    const auto choose = [&](int e, int choice) {
      const Point p = picker(e);
      CHECK(r.tap(p.x, p.y) == Refresh::Fast);
      CHECK(r.where().find("overlay=popup") != std::string::npos);
      const int sel = borderChoice(r.app.settings().border.px[e]);
      return r.tap(p.x, kPopupItem(prefsY(kRowTop[e]), sel, choice, kBorderChoiceCount));
    };
    {
      const Point p = picker(0);
      CHECK(r.tap(p.x, p.y) == Refresh::Fast);
      CHECK(logged("ui: popup open kind=black_border control=0"));
      renderBoth(r.app, r.t, "prefs-display-popup");
      CHECK(r.tap(p.x, kPopupItem(prefsY(120), 0, 2, kBorderChoiceCount)) == Refresh::Full);
    }
    CHECK(logged("ui: black_border top=8 bottom=0 left=0 right=0 why=preferences"));
    CHECK((r.app.settings().border == Border{{8, 0, 0, 0}}) && r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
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
    CHECK(done.x > 4 && done.y < 720);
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
    const Rect a = chrome::borderedAreaRect(o, eight);
    // The last of the six on the first line opens from just inside the
    // frame's edge: Reader, sixth A to Z.
    const int y = a.y + lay().titleH() + 40;
    const int x = o == O::RightEdgeUp ? a.x + 6 * 115 - 4 : a.x + 6 * 115 - 4;
    CHECK(tapSeen(r, x, y) == Refresh::Fast);
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=reader"));
  }

  // Uneven: top 8, bottom 12, the sides 4. The area is inside each edge's
  // width, the device bar keeps its place and looks as it does without a
  // border (the bottom 12 px over its outer pixels, black already), and a
  // tap on the border takes what is drawn along the area's edge.
  {
    Rig r(withBorder(kUneven)), plain;
    CHECK(borderBlack(r.app, r.t));
    renderBoth(r.app, r.t, "border-uneven-launcher");
    const Point corner = r.app.screenPoint({0, 0, 0, 0});
    CHECK(corner.x == 4 && corner.y == 8);
    const int rule = 8 + lay().titleH() - 2;
    CHECK(toneAt(r.app, r.t, 4, rule) == kBlack && toneAt(r.app, r.t, 475, rule) == kBlack);
    for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
      Screen a, c;
      Surface fa = a.surface(mode), fc = c.surface(mode);
      r.app.draw(fa, r.t);
      plain.app.draw(fc, plain.t);
      bool same = true;
      for (int y = chrome::kBarY; y < 800; ++y)
        for (int x = 4; x < 476; ++x) same = same && fa.at(x, y) == fc.at(x, y);
      CHECK(same);
    }
    const int firstRow = 8 + lay().titleH() + 40;
    CHECK(r.tap(0, firstRow) == Refresh::Fast);  // on the border: Calc, the first app
    CHECK(r.after() == Refresh::Fast);
    CHECK(r.at("screen=calc"));
  }
  // Uneven sides: the keyboard keeps its place on the screen (it is not
  // centered across the area), and its edge keys take taps on the border.
  {
    TestStore st;
    MemoRig r(withBorder(Border{{8, 0, 0, 12}}), &st, nullptr);
    r.openMemos();
    r.tap(200, 8 + listRowY(0));  // Grocery list
    CHECK(r.at("screen=memo:1/9"));
    CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
    CHECK(r.where().find("kb=letters") != std::string::npos);
    CHECK(borderBlack(r.app, r.t));
    for (char c : {'q', 'g', 'p'}) {
      logLines.clear();
      const KeyAt k = keyOf(c);
      r.tap(k.x, k.y);
      CHECK(logged((std::string("ui: kb key=") + c).c_str()) ||
            logged((std::string("ui: kb key=") + char(c - 'a' + 'A')).c_str()));
    }
    logLines.clear();
    r.tap(479, keyOf('p').y);  // on the 12 px border, beside P
    CHECK(logged("ui: kb key=p") || logged("ui: kb key=P"));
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
    for (int i = 0; i < 3; ++i) CHECK(inside({0, 0, 468, 720}, onScreen(r.app, r.app.overlayButtonAt(i))));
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
    // The last of the six on the first line opens: Reader.
    const int y = a.y + lay().titleH() + 40;
    const int x = a.x + 6 * 115 - 4;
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
