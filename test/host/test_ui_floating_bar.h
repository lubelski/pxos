// The floating bar and the title row's menu (docs/without-the-device-bar.md),
// a part of test_ui.cpp kept in a file of its own: included there, after
// the helpers it uses (Rig, MemoRig, heldAs, renderBoth).
#pragma once

namespace {

// The floating bar (docs/without-the-device-bar.md): a hold of the home
// button opens it over the foot of the screen; a tap on a slot runs its
// action and closes it; a tap anywhere else, or another hold, closes it
// and does nothing else.
void test_floating_bar() {
  using A = ButtonAction;
  using O = Orientation;
  MemoRig r;
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(r.holdHome() == Refresh::Fast);
  CHECK(logged("ui: key bottom hold") && logged("ui: floating_bar open slots=5"));
  CHECK(r.at("screen=memos page=1/1 overlay=floating_bar"));
  renderBoth(r.app, r.t, "memos-floating-bar");
  // Margins at the sides and the foot; its slots share its width.
  {
    const Rect first = r.app.floatingBarSlotAt(0), last = r.app.floatingBarSlotAt(5);
    CHECK(first.x >= chrome::kFloatingBarMargin && last.right() <= 480 - chrome::kFloatingBarMargin);
    CHECK(first.bottom() <= 800 - chrome::kFloatingBarMargin && first.h >= kTouchMin && first.w >= kTouchMin);
    CHECK(r.app.floatingBarSlotAt(6).w == 0);
  }
  // Another hold closes it.
  CHECK(r.holdHome() == Refresh::Fast);
  CHECK(logged("ui: close overlay=floating_bar why=hold"));
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // A tap elsewhere closes it, and is not taken by the list under it.
  r.holdHome();
  CHECK(r.tap(200, listRowY(1)) == Refresh::Fast);
  CHECK(logged("ui: close overlay=floating_bar why=tap_outside"));
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // Menu: the bar closes and the menu bar opens.
  CHECK(r.bar(A::Menu) == Refresh::Fast);
  CHECK(logged("ui: floating_bar slot=1 action=\"Menu\""));
  CHECK(r.menuOpen());
  // A hold over the menu closes it and opens the bar.
  CHECK(r.holdHome() == Refresh::Fast);
  CHECK(logged("ui: close overlay=menu why=floating_bar"));
  CHECK(r.at("screen=memos page=1/1 overlay=floating_bar"));
  CHECK(r.holdHome() == Refresh::Fast);
  // Light: only the light changes, and the bar goes.
  CHECK(r.bar(A::Light) == Refresh::Fast);
  CHECK(logged("ui: floating_bar slot=3 action=\"Light\""));
  CHECK(r.app.settings().lightOn);
  CHECK(r.bar(A::Light) == Refresh::Fast && !r.app.settings().lightOn);
  // Refresh: a full refresh of the screen without the bar.
  CHECK(r.bar(A::FullRefresh) == Refresh::Full);
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // The home button's tap with the bar open goes home.
  r.holdHome();
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  // Rotate: turned, the bar sits at the foot of the turned screen, wider.
  CHECK(r.bar(A::Rotation) == Refresh::Full);
  CHECK(r.app.orientation() == O::RightEdgeUp);
  CHECK(r.holdHome() == Refresh::Fast);
  {
    const Rect first = r.app.floatingBarSlotAt(0), last = r.app.floatingBarSlotAt(5);
    CHECK(first.bottom() <= 480 - chrome::kFloatingBarMargin && first.bottom() > 480 - chrome::kFloatingBarH);
    CHECK((first.x + last.right()) / 2 == 400);
  }
  renderBoth(r.app, r.t, "launcher-floating-bar-turned");
  CHECK(r.holdHome() == Refresh::Fast);
  CHECK(r.bar(A::Rotation) == Refresh::Full && r.app.orientation() == O::Upright);
  // Six slots, the sixth Home.
  {
    Settings six = testDefaults();
    six.floatSlots = 6;
    Rig s(six);
    s.holdHome();
    renderBoth(s.app, s.t, "launcher-floating-bar-six");
    s.holdHome();
    CHECK(s.bar(A::Home) == Refresh::Fast);  // already home: only the bar goes
    CHECK(logged("ui: floating_bar slot=6 action=\"Home\""));
  }
}

// More, the bar's last item: a tap grows the bar up by a row of the actions
// its slots do not hold, the first row staying where it is; again puts the
// row away. Dark mode switches the appearance.
void test_floating_bar_more() {
  using A = ButtonAction;
  for (const int slots : {4, 5, 6}) {
    Settings st = testDefaults();
    st.floatSlots = static_cast<uint8_t>(slots);
    A more[kFloatSlotActionCount];
    CHECK(floatMoreActions(st, more) == kFloatSlotActionCount - slots && more[kFloatSlotActionCount - slots - 1] == A::DarkMode);
    MemoRig r(st);
    const auto tapItem = [&](int i) {
      const Point p = r.app.screenPoint(r.app.floatingBarSlotAt(i));
      return r.tapHeld(p.x, p.y);
    };
    r.openMemos();
    r.holdHome();
    const std::vector<uint8_t> closed = drawnPixels(r.app, r.t);
    const Rect first = r.app.floatingBarSlotAt(0), dots = r.app.floatingBarSlotAt(slots);
    CHECK(dots.w >= kTouchMin && dots.y == first.y);
    CHECK(tapItem(slots) == Refresh::Fast && r.app.floatingBarOpen());
    CHECK(logged(("ui: floating_bar more=open actions=" + std::to_string(kFloatSlotActionCount - slots)).c_str()));
    const Rect up = r.app.floatingBarSlotAt(slots + 1), now = r.app.floatingBarSlotAt(0);
    CHECK(now.x == first.x && now.y == first.y && up.x == first.x && up.bottom() == first.y);
    renderBoth(r.app, r.t, ("memos-floating-bar-more-" + std::to_string(slots)).c_str());
    // Again: as it was. Opened anew, it is closed.
    CHECK(tapItem(slots) == Refresh::Fast && logged("ui: floating_bar more=closed"));
    CHECK(drawnPixels(r.app, r.t) == closed);
    tapItem(slots);
    r.holdHome();
    r.holdHome();
    CHECK(drawnPixels(r.app, r.t) == closed);
    // Dark mode, More's last action, and back.
    tapItem(slots);
    CHECK(tapItem(kFloatSlotActionCount) == Refresh::Full);
    CHECK(logged("ui: floating_bar more action=\"Dark mode\"") && logged("ui: appearance dark why=bar"));
    CHECK(r.app.dark() && !r.app.floatingBarOpen());
    r.holdHome();
    tapItem(slots);
    renderBoth(r.app, r.t, ("memos-floating-bar-more-dark-" + std::to_string(slots)).c_str());
    CHECK(tapItem(kFloatSlotActionCount) == Refresh::Full && !r.app.dark());
  }
  // The row's empty end does nothing; turned, the rows fit.
  Rig t(heldAs(Orientation::RightEdgeUp));
  t.holdHome();
  const Point more = t.app.screenPoint(t.app.floatingBarSlotAt(5));
  t.tapHeld(more.x, more.y);
  renderBoth(t.app, t.t, "launcher-floating-bar-more-turned");
  const Rect last = t.app.floatingBarSlotAt(9);
  CHECK(last.w > 0 && t.app.floatingBarSlotAt(10).w == 0);
  const Point empty = t.app.screenPoint({last.x + last.w, last.y, last.w, last.h});
  CHECK(t.tapHeld(empty.x, empty.y) == Refresh::None && t.app.floatingBarOpen());
}

// A tap on an app's title row opens its menu bar, wherever on the row
// except the category picker, which keeps its own job; a screen with no
// menus takes it as nothing.
void test_title_row_menu() {
  MemoRig r;
  r.openMemos();
  CHECK(r.tapHeld(12, 12) == Refresh::Fast && r.menuOpen());
  CHECK(r.menuTap() == Refresh::Fast && !r.menuOpen());
  CHECK(r.tapHeld(240, 12) == Refresh::Fast && r.menuOpen());
  r.menuTap();
  // The long memo, open: its title row too.
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
  CHECK(r.tapHeld(200, 20) == Refresh::Fast && r.menuOpen());
  r.menuTap();
  // Turned, the same.
  Rig t(heldAs(Orientation::RightEdgeUp));
  CHECK(t.tapHeld(300, 12) == Refresh::Fast && t.menuOpen());
}

}  // namespace
