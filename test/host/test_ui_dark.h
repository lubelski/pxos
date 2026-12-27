// Preferences > Screen > Appearance: Dark (docs/display.md#appearance).
// The screens drawn by dark mode's rules and turned over, the device bar
// left black with its white line, the parts that change (the title tab,
// dialogs, lists' shadows, Datebook's own events, the library's covers),
// what draws only part of the screen, and the Reader's page, which is dark
// once whatever its own Page says. Renders are ui-*-dark-*.png. Included by
// test_ui.cpp.
#pragma once

namespace {

// The Reader's preferences these tests set (setReaderPref()).
constexpr int kFullScreenPref = 1, kPagePref = 7;

Settings darkAs(Settings s = testDefaults()) {
  s.appearance = Appearance::Dark;
  return s;
}

// The screen as `app` draws it.
std::vector<uint8_t> drawnPixels(const App& app, uint32_t t, RenderMode mode = RenderMode::Mono) {
  Screen sc;
  Surface s = sc.surface(mode);
  app.draw(s, t);
  return sc.px;
}

// Pixels of `r` (in the screen as held, `w` a row) where a and b differ;
// with `mirror`, where b is not a's tone turned over.
int differ(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int w, const Rect& r, bool mirror) {
  int n = 0;
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x) {
      const size_t i = static_cast<size_t>(y) * w + x;
      n += (mirror ? 255 - a[i] : a[i]) != b[i];
    }
  return n;
}

// Every pixel of `r` black in Mono.
bool allBlack(const std::vector<uint8_t>& px, int w, const Rect& r) {
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x)
      if (px[static_cast<size_t>(y) * w + x] >= 0x80) return false;
  return true;
}

}  // namespace

void test_dark_appearance() {
  // Off by default, and every Light screen drawn as before (render_diff.sh
  // shows that); the launcher's area is the light one turned over but the
  // title row, which has no tab.
  CHECK(testDefaults().appearance == Appearance::Light);
  {
    Rig light;
    Rig dark(darkAs());
    CHECK(dark.app.dark() && !light.app.dark());
    renderBoth(dark.app, dark.t, "dark-launcher");
    const std::vector<uint8_t> a = drawnPixels(light.app, light.t), b = drawnPixels(dark.app, dark.t);
    const int rowH = chrome::kLauncherTop;
    // The icons and their labels, under the title row: turned over, pixel
    // for pixel. So are Gray4's levels, each to its mirror.
    CHECK(differ(a, b, kScreenW, {0, rowH, kScreenW, kScreenH - rowH}, true) == 0);
    const std::vector<uint8_t> ga = drawnPixels(light.app, light.t, RenderMode::Gray4);
    const std::vector<uint8_t> gb = drawnPixels(dark.app, dark.t, RenderMode::Gray4);
    CHECK(differ(ga, gb, kScreenW, {0, rowH, kScreenW, kScreenH - rowH}, true) == 0);
    // The launcher's bar: the paper round it black, its border white and
    // its inside black.
    CHECK(b[static_cast<size_t>(4) * kScreenW + 4] < 0x80);
    CHECK(b[static_cast<size_t>(chrome::kLauncherBarInset) * kScreenW + 240] >= 0x80);
    CHECK(b[static_cast<size_t>(chrome::kLauncherBarInset + 10) * kScreenW + 240] < 0x80);
    // The time is white text, on black.
    CHECK(!allBlack(b, kScreenW, {18, 8, 60, rowH - 16}));
    // The floating bar stays white on black, a 1 px white border round it.
    dark.holdHome();
    renderBoth(dark.app, dark.t, "dark-floating-bar");
    const Rect slot = dark.app.floatingBarSlotAt(0);
    const std::vector<uint8_t> f = drawnPixels(dark.app, dark.t);
    const Rect bar = chrome::floatingBarRect({kScreenW, kScreenH}, kDefaultFloatSlots);
    const auto at = [&](const std::vector<uint8_t>& px, int x, int y) { return px[static_cast<size_t>(y) * kScreenW + x]; };
    CHECK(at(f, slot.x + 4, slot.y + slot.h / 2) < 0x80);
    CHECK(at(f, bar.x + bar.w / 2, bar.y) >= 0x80 && at(f, bar.x + bar.w / 2, bar.y + 1) < 0x80);
    CHECK(at(f, bar.x, bar.y + bar.h / 2) >= 0x80 && at(f, bar.right() - 1, bar.y + bar.h / 2) >= 0x80);
    // Inside the border it is the light one, pixel for pixel.
    light.holdHome();
    const std::vector<uint8_t> lf = drawnPixels(light.app, light.t);
    bool same = true;
    for (int y = bar.y + 12; y < bar.bottom() - 12; ++y)
      for (int x = bar.x + 1; x < bar.right() - 1; ++x) same = same && (at(f, x, y) >= 0x80) == (at(lf, x, y) >= 0x80);
    CHECK(same);
    CHECK(at(lf, bar.x + bar.w / 2, bar.y) < 0x80);  // Light has no border
  }

  // Turned.
  {
    Rig r(darkAs(heldAs(Orientation::RightEdgeUp)));
    renderBoth(r.app, r.t, "dark-turned-launcher");
  }

  // Preferences > Screen: Appearance's toggle, Light or Dark. Dark is
  // stored, logged, and shown with a full refresh; Light again goes back.
  {
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    CHECK(r.panel("Screen") == Refresh::Fast);
    renderBoth(r.app, r.t, "prefs-screen-appearance");
    const Rect dark = r.app.prefsToggleWordAt(0, 1);
    const Point p = r.app.tapPoint(dark);
    CHECK(r.tap(p.x + 4, p.y) == Refresh::Full);
    CHECK(logged("ui: toggle name=appearance on=1"));
    CHECK(logged("ui: appearance dark why=preferences"));
    CHECK(r.app.dark() && r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:screen page=1/"));
    renderBoth(r.app, r.t, "dark-prefs-screen");
    // Dark again: nothing changes.
    CHECK(r.tap(p.x + 4, p.y) == Refresh::None);
    // The rows under it are still where they are drawn: Orientation's.
    const Point top = r.app.tapPoint(r.app.prefsControlAt(1));
    CHECK(r.tap(top.x, top.y) == Refresh::Fast);
    CHECK(r.where().find("overlay=popup") != std::string::npos);
    renderBoth(r.app, r.t, "dark-prefs-screen-popup");
    r.tap(5, 5);  // a tap outside closes it
    const Point light = r.app.tapPoint(r.app.prefsToggleWordAt(0, 0));
    CHECK(r.tap(light.x + 4, light.y) == Refresh::Full);
    CHECK(logged("ui: appearance light why=preferences") && !r.app.dark());
  }

  // A restore that brings a new appearance shows it with a full refresh.
  {
    Rig r;
    Refresh turn = Refresh::None;
    const std::string text = settingsText(darkAs());
    CHECK(r.app.applyRestoredSettings(text, "restore", turn));
    CHECK(r.app.dark() && turn == Refresh::Full && logged("ui: appearance dark why=restore"));
  }

  // A menu, and a popup list: where Mono's stippled shadow falls, black,
  // covering what is under it; the chosen row still filled (white, its
  // text black).
  {
    Rig r(darkAs());
    r.tap(60, 20);
    r.tap(lay().px(230), 20);  // the launcher's Options menu
    const Rect box = r.app.openListRect();
    CHECK(box.w > 0);
    renderBoth(r.app, r.t, "dark-launcher-menu");
    const std::vector<uint8_t> b = drawnPixels(r.app, r.t);
    const int d = chrome::listShadow(lay());
    CHECK(allBlack(b, kScreenW, {box.right(), box.y + d, d, box.h}));
    CHECK(allBlack(b, kScreenW, {box.x + d, box.bottom(), box.w, d}));
    // Its border is white, and inside it black.
    CHECK(b[static_cast<size_t>(box.y + box.h / 2) * kScreenW + box.x] == kWhite);
  }
  {
    Rig r(darkAs());
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    r.panel("Power");
    CHECK(tapCtl(r, 0) == Refresh::Fast);  // Auto-sleep
    CHECK(r.where().find("overlay=popup") != std::string::npos);
    const Rect box = r.app.openListRect();
    renderBoth(r.app, r.t, "dark-popup");
    const std::vector<uint8_t> b = drawnPixels(r.app, r.t);
    const int d = chrome::listShadow(lay());
    CHECK(allBlack(b, kScreenW, {box.right(), box.y + d, d, box.h}));
    CHECK(allBlack(b, kScreenW, {box.x + d, box.bottom(), box.w, d}));
    r.tap(5, 5);
    r.tap(81, 756);  // Done
    r.panel("Date and Time");
    // A dialog: Set Time. Its title band is not filled (black, the title
    // white), a 2 px rule under it, and a margin of black all round.
    CHECK(tapCtl(r, 0) == Refresh::Fast);
    CHECK(r.where().find("overlay=set_time") != std::string::npos);
    renderBoth(r.app, r.t, "dark-set-time");
    const std::vector<uint8_t> s = drawnPixels(r.app, r.t);
    // Set Time's frame is kDialog (app_layout.h): 8 px in from the
    // screen's sides. Just inside its top edge, under the 4 px frame, and
    // its margin left of it.
    const Rect dialog = kDialog;
    const int bandY = dialog.y + kClassicLayout.dialogTitleH() / 2;
    CHECK(s[static_cast<size_t>(bandY) * kScreenW + dialog.x + 12] == kBlack);
    CHECK(s[static_cast<size_t>(bandY) * kScreenW + dialog.x + 1] == kWhite);
    CHECK(allBlack(s, kScreenW, {dialog.x - d, dialog.y + 20, d, dialog.h - 40}));
    const int rule = dialog.y + kClassicLayout.dialogTitleH() - 1;
    CHECK(s[static_cast<size_t>(rule) * kScreenW + dialog.x + dialog.w / 2 + 100] == kWhite);
  }

  // Datebook's week: its own events a 2 px outline, not a block, their
  // titles readable; the view buttons keep their filled choice.
  {
    TestStore store;
    seedEvents(store, designEvents());
    Rig r(darkAs(onSaturday()), &store, nullptr);
    openDatebookApp(r);
    renderBoth(r.app, r.t, "dark-datebook-day");
    CHECK(tapLowerLeft(r, 2) == Refresh::Fast);
    CHECK(r.at("screen=datebook:week:"));
    renderBoth(r.app, r.t, "dark-datebook-week");
  }

  // The keyboard: as the light one turned over, pixel for pixel; and what
  // a keypress redraws (the cursor's line alone) leaves the screen as a
  // whole draw would (MemoRig checks each).
  {
    TestStore store;
    MemoRig r(darkAs(), &store, nullptr);
    r.openMemos();
    r.tap(200, 64 + 30);  // Grocery list
    CHECK(r.tap(300, kMemoRowY(7)) == Refresh::Fast);
    CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters"));
    renderBoth(r.app, r.t, "dark-memo-keyboard");
    const int lines = lineDraws;
    CHECK(r.press(kSpace) == Refresh::CursorLine);
    CHECK(r.type("and") == Refresh::CursorLine);
    r.show();
    CHECK(lineDraws > lines);
    TestStore lightStore;
    MemoRig l(testDefaults(), &lightStore, nullptr);
    l.openMemos();
    l.tap(200, 64 + 30);
    l.tap(300, kMemoRowY(7));
    const int shift = kScreenH - keyboard::kBottom;  // the keyboard at the foot of the area
    const Rect kb = {0, keyboard::kRuleY + shift, kScreenW, keyboard::kBottom - keyboard::kRuleY};
    CHECK(differ(drawnPixels(l.app, l.t), drawnPixels(r.app, r.t), kScreenW, {kb.x, kb.y + 1, kb.w, kb.h - 1}, true) ==
          0);
  }

  // Turned, the keyboard's strip beside the bar is turned over as the
  // keyboard is, and a key typed redraws only its line.
  {
    Settings s = darkAs(heldAs(Orientation::RightEdgeUp));
    s.keyboardLayout = KeyboardLayout::Qwerty;
    MemoRig r(s);
    tapSeen(r, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
    r.after();
    CHECK(tapSeen(r, 200, 94) == Refresh::Fast);
    CHECK(r.keyboardTap() == Refresh::Fast);  // slot 2, the Keyboard
    CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=abc held=right_edge_up"));
    r.show();
    renderBoth(r.app, r.t, "dark-strip-letters");
    CHECK(tapSeen(r, 552 + 62 + 31, 2 * 48 + 24) != Refresh::None);  // f
    r.show();
  }

  // A drag's wide scroll bar, which redraws only itself: what it leaves is
  // what a whole draw would (Finger::draw() checks it).
  for (const int pages : {2, 12}) {
    FilesSlot slot;
    PagesRig r(slot, darkAs(), pages);
    Finger f(r);
    const int y = f.pageY(0);
    f.down(y);
    f.move(y + kScrollDragPx);
    f.move(f.pageY(f.pages() - 1));
    CHECK(f.step() == Refresh::None && f.step(kScrollShowMs) == Refresh::Fast);
    const Rect bar = f.draw();
    CHECK(bar.w > 0 && bar.h < kScreenH);
    if (pages == 12) renderBoth(r.app, r.t, "dark-scroll-drag");
    f.lift(f.pageY(f.pages() - 1));
    f.draw();
  }
}

// The Reader with Dark on: its page as its own Dark page draws it, light on
// black, whatever the Reader's Page says, never turned over twice.
void test_dark_reader() {
  ReaderCard rc;
  for (const uint32_t full : {1u, 0u}) {
    // Full screen, the bars hidden: the whole screen is the page, so it is
    // the light system's Dark page, pixel for pixel. With the bars, the
    // page between them is.
    BookRig lightDark(rc, testDefaults());
    setReaderPref(lightDark, kFullScreenPref, full);
    setReaderPref(lightDark, kPagePref, 1);
    for (const uint32_t page : {0u, 1u}) {
      BookRig r(rc, darkAs());
      setReaderPref(r, kFullScreenPref, full);
      setReaderPref(r, kPagePref, page);
      const std::vector<uint8_t> a = drawnPixels(lightDark.app, lightDark.t), b = drawnPixels(r.app, r.t);
      const Rect text = full ? Rect{0, 0, kScreenW, kScreenH} : Rect{0, lay().titleH(), kScreenW, kScreenH - lay().titleH()};
      CHECK(differ(a, b, kScreenW, text, false) == 0);
      if (page == 0) renderBoth(r.app, r.t, full ? "dark-reader-page" : "dark-reader-page-bars");
    }
  }
  // The bars over a full-screen page, and the Book menu over it.
  BookRig r(rc, darkAs());
  setReaderPref(r, kFullScreenPref, 1);
  readerMenu(r);
  CHECK(r.where().find("overlay=menu") != std::string::npos);
  renderBoth(r.app, r.t, "dark-reader-menu");
  // The book's line, dragged: what it redraws alone leaves the screen as a
  // whole draw would (LineFinger::draw() checks it).
  {
    BookRig b(rc, darkAs());
    setReaderPref(b, kFullScreenPref, 0);
    for (int i = 0; i < 3; ++i) b.key(Key::RightButton);
    showBars(b);
    LineFinger f(b);
    f.drag(f.handle(), 60);
    f.draw();
  }
  // The library: no shadow under the covers.
  {
    ReaderCard shelf;
    shelf.shelve();
    Rig l(darkAs());
    l.app.setBooks(&shelf.books);
    setReaderPref(l, kFullScreenPref, 0);
    openReaderApp(l);
    CHECK(l.at("screen=reader:library"));
    renderBoth(l.app, l.t, "dark-reader-library");
  }
}
