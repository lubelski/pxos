// The 5-way navigator's host tests (src/ui/flick.h, focus.h,
// app_navigator.cpp, docs/navigator.md), a part of test_ui.cpp kept in a
// file of its own: included there, after the helpers it uses (Rig,
// TaskRig, heldAs, tapSeen, renderBoth, seedTasks).
#pragma once

namespace {

// Settings with the Navigator layout, held as `o`.
Settings navigatorAs(Orientation o = Orientation::Upright, const Settings& from = testDefaults()) {
  Settings s = from;
  s.orientation = o;
  if (turned(o)) s.lastTurned = o;
  s.barLayout = BarLayout::Navigator;
  return s;
}

// A contact on the control, from its middle `dx`, `dy` px on the screen as
// held, down `ms`: the press, then the release.
template <class R>
Refresh navContact(R& r, int dx, int dy, uint32_t ms = 120) {
  const Orientation o = r.app.orientation();
  const Rect c = chrome::navigatorRect(o);
  const int x = c.x + c.w / 2, y = c.y + c.h / 2;
  CHECK(tapSeen(r, x, y) == Refresh::None);
  const Point e = screenToPortrait(o, x + dx, y + dy);
  gApp = &r.app;
  return r.app.release(e.x, e.y, ms, r.t += ms);
}
// A move as the reader sees it: 40 px each way, but 12 px toward the bar's
// edge of the screen, where the glass ends.
template <class R>
Refresh nav(R& r, NavMove m) {
  const Orientation o = r.app.orientation();
  const NavMove shortWay = o == Orientation::RightEdgeUp ? NavMove::Right
                           : o == Orientation::RightEdgeDown ? NavMove::Left
                                                             : NavMove::Down;
  const int d = m == shortWay ? 12 : 40;
  switch (m) {
    case NavMove::Up: return navContact(r, 0, -d);
    case NavMove::Down: return navContact(r, 0, d);
    case NavMove::Left: return navContact(r, -d, 0);
    case NavMove::Right: return navContact(r, d, 0);
    case NavMove::Go: return navContact(r, 2, 3);
    default: return Refresh::None;
  }
}
// The middle of the Navigator's slot `i` (0 first), on the screen as held.
template <class R>
Refresh tapNavSlot(R& r, int i) {
  const Rect s = chrome::deviceBarSlot(i, r.app.barShape(), r.app.orientation());
  return tapSeen(r, s.x + s.w / 2, s.y + s.h / 2);
}
std::string focusOf(const Rig& r) {
  const std::string w = r.where();
  const size_t at = w.find(" focus=");
  return at == std::string::npos ? "" : w.substr(at + 7, w.find(' ', at + 7) - at - 7);
}

void test_nav_classify() {
  using M = NavMove;
  // Upright: down is toward the screen's edge, 8 px; the rest 24 px.
  CHECK(classifyNav(240, 750, 240, 726, 120, M::Down).move == M::Up);
  // 23 px up: more than a tap, less than a flick.
  CHECK(classifyNav(240, 750, 240, 727, 120, M::Down).move == M::None);
  CHECK(std::strcmp(classifyNav(240, 750, 240, 727, 120, M::Down).reason, "short") == 0);
  CHECK(classifyNav(240, 750, 240, 758, 120, M::Down).move == M::Down);
  CHECK(classifyNav(240, 750, 264, 750, 120, M::Down).move == M::Right);
  CHECK(classifyNav(240, 750, 216, 752, 120, M::Down).move == M::Left);
  CHECK(classifyNav(240, 750, 230, 750, 120, M::Down).move == M::Go);  // 10 px across: a tap
  CHECK(std::strcmp(classifyNav(240, 750, 243, 754, 120, M::Down).reason, "tap") == 0);
  CHECK(classifyNav(240, 750, 240, 700, 700, M::Down).move == M::None);  // slow
  CHECK(std::strcmp(classifyNav(240, 750, 240, 700, 700, M::Down).reason, "slow") == 0);
  // The longer axis decides; a tie goes up or down.
  CHECK(classifyNav(240, 750, 270, 720, 120, M::Down).move == M::Up);
  CHECK(classifyNav(240, 750, 271, 720, 120, M::Down).move == M::Right);
  // Turned right edge up the short way is the reader's right.
  CHECK(classifyNav(752, 240, 762, 240, 120, M::Right).move == M::Right);
  CHECK(classifyNav(752, 240, 752, 250, 120, M::Right).move == M::Go);
  CHECK(classifyNav(752, 240, 752, 270, 120, M::Right).move == M::Down);
  CHECK(std::strcmp(navMoveName(M::Left), "left") == 0 && std::strcmp(navMoveName(M::Go), "go") == 0);
}

void test_focus_step() {
  using M = NavMove;
  using K = FocusStep;
  // The launcher's ten apps, four across: the owner's example, Calc (0)
  // right, right, down lands on Reader (6).
  CHECK(focusStep(0, 10, 4, M::Right, false, false).index == 1);
  CHECK(focusStep(1, 10, 4, M::Right, false, false).index == 2);
  CHECK(focusStep(2, 10, 4, M::Down, false, false).kind == K::To && focusStep(2, 10, 4, M::Down, false, false).index == 6);
  // A row's end stops, and nothing wraps.
  CHECK(focusStep(3, 10, 4, M::Right, false, false).kind == K::Stop);
  CHECK(focusStep(4, 10, 4, M::Left, false, false).kind == K::Stop);
  CHECK(focusStep(0, 10, 4, M::Up, false, false).kind == K::Stop);
  // Down into a shorter row with nothing below stops; with something, goes.
  CHECK(focusStep(6, 10, 4, M::Down, false, false).kind == K::Stop);
  CHECK(focusStep(5, 10, 4, M::Down, false, false).index == 9);
  CHECK(focusStep(9, 10, 4, M::Down, false, false).kind == K::Stop);
  // On the last row, with a page after: the next page, same column.
  CHECK(focusStep(9, 10, 4, M::Down, false, true).kind == K::NextPage);
  CHECK(focusStep(9, 10, 4, M::Down, false, true).index == 1);
  // From a row above a short last row, with nothing below: stops, even
  // with a page after.
  CHECK(focusStep(6, 10, 4, M::Down, false, true).kind == K::Stop);
  CHECK(focusStep(1, 10, 4, M::Up, true, false).kind == K::PrevPage);
  // A list: one across.
  CHECK(focusStep(4, 9, 1, M::Down, false, false).index == 5);
  CHECK(focusStep(8, 9, 1, M::Down, false, false).kind == K::Stop);
  CHECK(focusStep(8, 9, 1, M::Down, false, true).kind == K::NextPage);
  CHECK(focusStep(0, 9, 1, M::Up, true, false).kind == K::PrevPage);
  CHECK(focusStep(3, 9, 1, M::Left, false, false).kind == K::Stop);
  // Landing on a page: down to the first row, up to the last.
  CHECK(focusOnPage(K::NextPage, 0, 9, 1) == 0);
  CHECK(focusOnPage(K::PrevPage, 0, 9, 1) == 8);
  CHECK(focusOnPage(K::PrevPage, 3, 10, 4) == 9);  // the last row's last, being shorter
  CHECK(focusOnPage(K::PrevPage, 1, 10, 4) == 9);
  CHECK(focusOnPage(K::NextPage, 3, 2, 4) == 1);
  // The block keeps 8 px from the screen's edges, the same on both sides.
  const Rect screen = {0, 0, 480, 800};
  const Rect inside = {20, 100, 106, 127};
  const Rect a = focusBlock(inside, screen);
  CHECK(a.x == 20 && a.w == 106 && a.y == 100 && a.h == 127);
  const Rect left = focusBlock({2, 100, 106, 127}, screen);
  CHECK(left.x == 8 && left.w == 94 && left.y == 100 && left.h == 127);
  const Rect right = focusBlock({380, 100, 100, 50}, screen);
  CHECK(right.right() == 472 && right.x == 388 && right.w == 84);
  const Rect top = focusBlock({20, 3, 106, 50}, screen);
  CHECK(top.y == 8 && top.h == 40);
}

void test_nav_setting() {
  using A = ButtonAction;
  const Settings d = Settings::defaults();
  CHECK(d.barLayout == BarLayout::Slots);
  CHECK(d.buttons[static_cast<int>(Control::NavSlot1)] == A::Menu);
  CHECK(d.buttons[static_cast<int>(Control::NavSlot2)] == A::Keyboard);
  CHECK(d.buttons[static_cast<int>(Control::NavSlot3)] == A::Esc);
  CHECK(d.buttons[static_cast<int>(Control::NavSlot4)] == A::Time);
  CHECK(std::strcmp(buttonActionName(A::Esc), "Esc") == 0);
  CHECK(std::strcmp(controlLabel(Control::NavSlot3), "Bar slot 3:") == 0);
  // Shown: each layout's own slots.
  CHECK(controlShown(Control::NavSlot1, 5, BarLayout::Navigator) && !controlShown(Control::NavSlot1, 5));
  CHECK(!controlShown(Control::BarSlot1, 5, BarLayout::Navigator) && controlShown(Control::BottomButton, 5, BarLayout::Navigator));
  // Format 12: the layout and the Navigator's slots at the end.
  Settings s = d;
  s.barLayout = BarLayout::Navigator;
  s.buttons[static_cast<int>(Control::NavSlot4)] = A::Rotation;
  s.buttons[static_cast<int>(Control::BarSlot2)] = A::Esc;
  uint8_t b[kSettingsBytes];
  encodeSettings(s, b);
  CHECK(b[4] == 13 && b[kSettingsBytes - 10] == 1 && b[kSettingsBytes - 6] == static_cast<uint8_t>(A::Rotation));
  Settings back = d;
  CHECK(decodeSettings(b, sizeof(b), back) && back == s);
  // A layout or action out of range is refused.
  for (const auto& [at, v] : {std::pair<size_t, uint8_t>{kSettingsBytes - 10, 2}, {kSettingsBytes - 7, kButtonActionCount}}) {
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, b, sizeof(bad));
    bad[at] = v;
    const uint32_t c = crc32(bad, kSettingsBytes - 4);
    for (int k = 0; k < 4; ++k) bad[kSettingsBytes - 4 + k] = static_cast<uint8_t>(c >> (8 * k));
    Settings out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
  }
  // Format 11 loads Slots, with the Navigator's default slots; it knew no Esc.
  {
    Settings f = d;
    f.developerMode = true;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    uint8_t v11[kSettingsBytesV11];
    std::memcpy(v11, fb, kSettingsBytesV11 - 4);
    v11[4] = 11;
    v11[kSettingsBytesV11 - 5] = 1;  // developer mode, the last byte format 11 had
    const uint32_t c = crc32(v11, kSettingsBytesV11 - 4);
    for (int k = 0; k < 4; ++k) v11[kSettingsBytesV11 - 4 + k] = static_cast<uint8_t>(c >> (8 * k));
    Settings out = s;
    CHECK(decodeSettings(v11, sizeof(v11), out) && out == f);
    v11[14] = static_cast<uint8_t>(A::Esc);
    const uint32_t c2 = crc32(v11, kSettingsBytesV11 - 4);
    for (int k = 0; k < 4; ++k) v11[kSettingsBytesV11 - 4 + k] = static_cast<uint8_t>(c2 >> (8 * k));
    CHECK(!decodeSettings(v11, sizeof(v11), out));
  }
  // The settings file carries both, and a restore takes them.
  const std::string text = settingsText(s);
  CHECK(text.find("bar-layout: Navigator\n") != std::string::npos);
  CHECK(text.find("nav-slot-3: Esc\nnav-slot-4: Rotation\n") != std::string::npos);
  Settings applied = d;
  CHECK(applySettingsText(text.data(), text.size(), applied) && applied == s);
  // A layout is never refused (owner, 2026-12-07: "it should not be
  // possible to get blocked"): when the controls it shows have no Home,
  // the bottom button takes it. The other layout keeps its own actions.
  Settings h = d;
  CHECK(setControlAction(h.buttons, 5, Control::BarSlot1, A::Home) == SetResult::Changed);
  CHECK(setControlAction(h.buttons, 5, Control::BottomButton, A::Down) == SetResult::Changed);
  CHECK(setBarLayout(h, BarLayout::Navigator) == SetResult::HomeGiven && h.barLayout == BarLayout::Navigator);
  CHECK(h.buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  CHECK(h.buttons[static_cast<int>(Control::BarSlot1)] == A::Home);
  CHECK(setBarLayout(h, BarLayout::Slots) == SetResult::Changed);  // two Homes now, nothing to give
  CHECK(setControlAction(h.buttons, 5, Control::NavSlot2, A::Home, BarLayout::Slots) == SetResult::Changed);
  CHECK(setBarLayout(h, BarLayout::Navigator) == SetResult::Changed);
  CHECK(setBarLayout(h, BarLayout::Navigator) == SetResult::Unchanged);

  // The Buttons panel: Bar layout first; Navigator hides Bar slots and
  // shows four slot rows. The area is 704 px, so the screen is laid out
  // again, with one full refresh.
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("Buttons");
  CHECK(tapBarLayout(r, 1) == Refresh::Full);
  CHECK(logged("ui: bar layout=Navigator"));
  CHECK(r.app.settings().barLayout == BarLayout::Navigator && r.app.takeSettingsChanged());
  CHECK(r.app.barShape().count() == 4 && r.app.barShape().thickness() == 96);
  CHECK(r.app.screenAreaRect().h == 704 && chrome::navigatorRect(Orientation::Upright).x == 192);
  renderBoth(r.app, r.t, "prefs-buttons-navigator");
  // The third slot's tile is the Navigator's third: Esc. The Button Bar's
  // count is not shown.
  CHECK(r.app.buttonsSlotsButtonAt(0).w == 0);
  CHECK(r.app.buttonsControlAt(Control::BarSlot1).w == 0 && r.app.buttonsControlAt(Control::NavSlot1).w > 0);
  CHECK(tapControl(r, Control::NavSlot3) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=button control=11"));
  renderBoth(r.app, r.t, "button-popup-navigator");
  CHECK(r.tap(474, 30) != Refresh::None);  // outside
  // Turned, the panel with 5-way Nav: Rotation on its fourth slot turns
  // the screen from the panel.
  {
    Settings t = navigatorAs();
    t.buttons[static_cast<int>(Control::NavSlot4)] = A::Rotation;
    Rig q(t);
    q.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    q.after();
    q.panel("Buttons");
    CHECK(tapNavSlot(q, 3) == Refresh::Full);
    CHECK(q.at("screen=prefs:buttons page=1/") && q.app.orientation() == Orientation::RightEdgeUp);
    renderBoth(q.app, q.t, "turned-prefs-buttons-navigator");
    CHECK(q.app.buttonsControlAt(Control::NavSlot1).w >= kTouchMin);
  }
  // Default goes back to Slots.
  CHECK(tapLowerLeft(r, 1) == Refresh::Full);
  CHECK(r.app.settings().barLayout == BarLayout::Slots && r.app.screenAreaRect().h == 720);
}

// The owner's state on the device (2026-12-07): Home on two of the Slots
// layout's slots and not on the bottom button. Choosing Navigator hid both
// and was refused with "Home is needed", with no way out. Now the switch is
// made, the bottom button takes Home, and back to Slots both slots still
// have theirs.
void test_nav_layout_never_blocks() {
  using A = ButtonAction;
  Settings s = testDefaults();
  s.buttons[static_cast<int>(Control::BarSlot1)] = A::Home;
  s.buttons[static_cast<int>(Control::BarSlot5)] = A::Home;
  s.buttons[static_cast<int>(Control::BottomButton)] = A::Down;
  Rig r(s);
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("Buttons");
  CHECK(tapBarLayout(r, 1) == Refresh::Full);
  CHECK(!logged("Home is needed") && !logged("keep_home"));
  CHECK(logged("ui: bar layout=Navigator"));
  CHECK(logged("ui: buttons home_given control=bottom_button why=bar_layout"));
  CHECK(r.at("screen=prefs:buttons page=1/1 overlay=none"));
  const Settings& n = r.app.settings();
  CHECK(n.barLayout == BarLayout::Navigator && n.buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  CHECK(n.buttons[static_cast<int>(Control::BarSlot1)] == A::Home && n.buttons[static_cast<int>(Control::BarSlot5)] == A::Home);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "prefs-buttons-navigator-home-given");
  // Back to Slots: never refused either, nothing more to give.
  logLines.clear();
  CHECK(tapBarLayout(r, 0) == Refresh::Full);
  CHECK(logged("ui: bar layout=Slots") && !logged("home_given"));
  CHECK(r.app.settings().barLayout == BarLayout::Slots && r.app.screenAreaRect().h == 720);
  // And the reverse: Home only on a Navigator slot, back to Slots.
  Settings v = navigatorAs();
  v.buttons[static_cast<int>(Control::NavSlot1)] = A::Home;
  v.buttons[static_cast<int>(Control::BottomButton)] = A::Down;
  Rig q(v);
  q.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  q.after();
  q.panel("Buttons");
  CHECK(tapBarLayout(q, 0) == Refresh::Full);
  CHECK(logged("ui: buttons home_given control=bottom_button why=bar_layout"));
  CHECK(q.app.settings().barLayout == BarLayout::Slots);
  CHECK(q.app.settings().buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  CHECK(q.app.settings().buttons[static_cast<int>(Control::NavSlot1)] == A::Home);
}

void test_nav_launcher() {
  Rig r(navigatorAs());
  renderBoth(r.app, r.t, "launcher-navigator");
  CHECK(focusOf(r).empty());
  // The bar's slots: Menu, Keyboard | the control | Esc, Time.
  CHECK(tapNavSlot(r, 0) == Refresh::Fast && logged("ui: bar slot=1 action=\"Menu\""));
  CHECK(tapNavSlot(r, 0) == Refresh::Fast);  // closes it
  CHECK(tapNavSlot(r, 3) == Refresh::None && logged("ui: bar slot=4 action=\"Time\""));
  // Esc with nothing focused does nothing.
  CHECK(tapNavSlot(r, 2) == Refresh::None && logged("ui: esc nothing_focused from=bar"));
  // The owner's example: Go focuses the first app and opens nothing.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast);
  CHECK(r.at("screen=launcher") && focusOf(r) == "1");
  CHECK(logged("ui: nav start=240,752 end=242,755 dx=2 dy=3 ms=120 result=go reason=tap"));
  CHECK(logged("ui: focus item=1 move=go from=none"));
  renderBoth(r.app, r.t, "launcher-navigator-focus");
  // Right three times, down: Drive, then Prefs below it.
  CHECK(nav(r, NavMove::Right) == Refresh::Fast && focusOf(r) == "2");
  CHECK(nav(r, NavMove::Right) == Refresh::Fast && focusOf(r) == "3");
  CHECK(nav(r, NavMove::Right) == Refresh::Fast && focusOf(r) == "4");
  CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "8");
  CHECK(logged("result=down reason=flick"));
  renderBoth(r.app, r.t, "launcher-navigator-focus-prefs");
  CHECK(nav(r, NavMove::Right) == Refresh::None && focusOf(r) == "8");  // a row's end
  // Nothing below Timer: the move stops.
  CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "12");
  CHECK(nav(r, NavMove::Down) == Refresh::None && focusOf(r) == "12");
  CHECK(logged("ui: focus stop item=12 move=down"));
  CHECK(nav(r, NavMove::Left) == Refresh::Fast && focusOf(r) == "11");
  // Esc lets go: the launcher as before, byte for byte.
  CHECK(tapNavSlot(r, 2) == Refresh::Fast && focusOf(r).empty());
  CHECK(logged("ui: focus clear why=esc from=bar"));
  {
    Rig plain(navigatorAs());
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    r.app.draw(sa, r.t);
    plain.app.draw(sb, r.t);
    CHECK(a.px == b.px);
  }
  // Go on Reader opens it, as a tap on it would.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast);
  CHECK(nav(r, NavMove::Down) == Refresh::Fast);
  CHECK(nav(r, NavMove::Down) == Refresh::Fast);
  CHECK(nav(r, NavMove::Go) != Refresh::None);
  CHECK(logged("ui: focus go item=9") && logged("ui: open app=Reader"));
  CHECK(r.at("screen=reader") && focusOf(r).empty());
  // Home: back on the launcher, nothing is focused.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher") && focusOf(r).empty());
  // A tap on the screen lets go of the focus.
  CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "1");
  CHECK(r.tap(400, 600) == Refresh::Fast && focusOf(r).empty());
  // A menu opened over the focus keeps it; choosing nothing, it stays.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1");
  CHECK(tapNavSlot(r, 0) == Refresh::Fast);
  CHECK(nav(r, NavMove::Right) == Refresh::Fast && r.at("screen=launcher page=1/1 overlay=none"));  // closes the menu
  CHECK(focusOf(r) == "1");
  // The block is centered on its icon and label, and the first column's
  // keeps 8 px from the screen's left edge, narrowed on both sides.
  const Rect f = r.app.focusRectOnScreen();
  CHECK(f.x >= kFocusEdgeGap && f.x + f.w / 2 == 57);
}

void test_nav_turned() {
  using O = Orientation;
  Rig r(navigatorAs(O::RightEdgeUp));
  // The strip is 96 px, the area 704 x 480; the control mid-strip.
  CHECK(r.app.screenAreaRect().w == 704 && chrome::navigatorRect(O::RightEdgeUp).x == 704);
  CHECK(chrome::navigatorRect(O::RightEdgeUp).y == 192);
  // The slots keep their place: slot 1 (Menu) at the strip's bottom.
  CHECK(chrome::deviceBarSlot(0, r.app.barShape(), O::RightEdgeUp).y == 384);
  // Up is the reader's up: from Calc (top left) down goes to the next row.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1");
  CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "7");
  CHECK(nav(r, NavMove::Up) == Refresh::Fast && focusOf(r) == "1");
  // Right, toward the strip, needs only the short travel.
  CHECK(nav(r, NavMove::Right) == Refresh::Fast && focusOf(r) == "2");
  CHECK(logged("result=right reason=flick"));
  CHECK(nav(r, NavMove::Left) == Refresh::Fast && focusOf(r) == "1");
  // Calc's block, by the screen's left edge, keeps 8 px from it.
  CHECK(r.app.focusRectOnScreen().x >= kFocusEdgeGap);
  renderBoth(r.app, r.t, "launcher-navigator-turned");
  Rig d(navigatorAs(O::RightEdgeDown));
  CHECK(d.app.screenAreaRect().x == 96 && chrome::navigatorRect(O::RightEdgeDown).x == 0);
  CHECK(nav(d, NavMove::Go) == Refresh::Fast);
  CHECK(nav(d, NavMove::Right) == Refresh::Fast && focusOf(d) == "2");
  CHECK(nav(d, NavMove::Left) == Refresh::Fast && focusOf(d) == "1");
  renderBoth(d.app, d.t, "launcher-navigator-turned-down");
}

void test_nav_lists() {
  // Memos: Go focuses the first memo; down moves; Go opens it.
  {
    Rig r(navigatorAs());
    r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
    r.after();
    CHECK(r.at("screen=memos"));
    CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "1");
    CHECK(nav(r, NavMove::Down) == Refresh::Fast && nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "3");
    CHECK(nav(r, NavMove::Left) == Refresh::None && nav(r, NavMove::Right) == Refresh::None);
    renderBoth(r.app, r.t, "memos-navigator-focus");
    CHECK(nav(r, NavMove::Up) == Refresh::Fast && focusOf(r) == "2");
    CHECK(nav(r, NavMove::Go) == Refresh::Fast);
    CHECK(r.at("screen=memo:2/9") && focusOf(r).empty());
  }
  // A screen that takes no focus: up and down turn its page, as Up and
  // Down do. The long memo is the third.
  {
    Rig r(navigatorAs());
    r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
    r.after();
    CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
    CHECK(r.at("screen=memo:3/9 page=1/"));
    CHECK(nav(r, NavMove::Down) == Refresh::Fast && r.at("screen=memo:3/9 page=2/"));
    CHECK(nav(r, NavMove::Up) == Refresh::Fast && r.at("screen=memo:3/9 page=1/"));
    CHECK(nav(r, NavMove::Go) == Refresh::None && logged("ui: nav ignored why=no_focus move=go"));
    CHECK(nav(r, NavMove::Left) == Refresh::None);
  }
  // Tasks: past a page's last task, down carries on to the next page's
  // first; up from a page's first, back to the last of the one before.
  {
    TestStore st;
    TaskRig r(&st, nullptr, navigatorAs(Orientation::Upright, onMonday()));
    seedTasks(st, designTasks());
    r.openTasks();
    CHECK(r.at("screen=tasks page=1/"));
    CHECK(nav(r, NavMove::Go) == Refresh::Fast);
    const std::string first = focusOf(r);
    CHECK(!first.empty());
    renderBoth(r.app, r.t, "tasks-navigator-focus");
    int moves = 0;
    while (r.at("screen=tasks page=1/") && moves < 20) {
      CHECK(nav(r, NavMove::Down) == Refresh::Fast);
      ++moves;
    }
    CHECK(r.at("screen=tasks page=2/") && !focusOf(r).empty());
    CHECK(logged("page=2/"));
    const std::string top2 = focusOf(r);
    CHECK(nav(r, NavMove::Up) == Refresh::Fast && r.at("screen=tasks page=1/"));
    CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == top2);
    // Paging by other means lets go of the focus.
    CHECK(r.key(Key::LeftButton) == Refresh::Fast && focusOf(r).empty());
    // Go opens the focused task's Details.
    CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == first);
    CHECK(nav(r, NavMove::Go) == Refresh::Fast);
    CHECK(r.at("screen=tasks page=1/") && r.where().find("overlay=task_details") != std::string::npos);
    // A dialog takes no moves in v1.
    CHECK(nav(r, NavMove::Down) == Refresh::None && logged("ui: nav ignored why=dialog"));
  }
}

}  // namespace
