// Scrolling by dragging near the right edge (src/ui/scroll_drag.h,
// app_scroll.cpp, docs/scrolling.md): where the wide bar's parts are, which
// page a finger is beside, and the drag on every screen with a scroll bar,
// held each way, with the keyboard open or not. Included by test_ui.cpp.
#pragma once

namespace {

// A finger near the right edge of what `r` shows, in the area's coordinates,
// and the firmware drawing what the App asks it to.
struct Finger {
  Rig& r;
  Rect strip = r.app.scrollStrip();
  Screen kept{};

  explicit Finger(Rig& rig) : r(rig) { draw(); }
  int pages() const { return pageOf(r).second; }
  int page() const { return pageOf(r).first - 1; }
  // Beside the middle of page `p`'s part of the bar.
  int pageY(int p) const { return strip.y + (2 * p + 1) * strip.h / (2 * pages()); }
  Point at(int y, int x) const { return r.app.tapPoint({x < 0 ? strip.x + strip.w / 2 : x, y, 1, 1}); }

  Refresh down(int y, int x = -1) {
    const Point p = at(y, x);
    return r.app.tap(p.x, p.y, r.t += 1000);
  }
  void move(int y, int x = -1) {
    const Point p = at(y, x);
    r.app.move(p.x, p.y, r.t += 10);
  }
  Refresh lift(int y, int x = -1) {
    const Point p = at(y, x);
    return r.app.release(p.x, p.y, 300, r.t += 10);
  }
  Refresh step(uint32_t ms = 0) { return r.app.scrollStep(r.t += ms); }
  // Down on the page shown, and dragged to page `p`.
  void drag(int p) {
    const int y = pageY(page());
    down(y);
    move(y + (y < strip.y + strip.h / 2 ? kScrollDragPx : -kScrollDragPx));
    move(pageY(p));
  }
  // What the firmware's draw leaves on the screen, which must be all that a
  // whole one would, and the rectangle it drew.
  Rect draw() {
    Surface k = kept.surface(RenderMode::Mono);
    const Rect drawn = r.app.draw(k, r.t, true);
    const std::vector<uint8_t> whole = pixels();
    const std::vector<uint8_t> all = noClock(kept.px);
    const bool same = all == whole;
    CHECK(same);
    if (!same) {
      Rect box = {k.width(), k.height(), 0, 0};
      int x1 = 0, y1 = 0, n = 0;
      for (int y = 0; y < k.height(); ++y)
        for (int x = 0; x < k.width(); ++x)
          if (all[static_cast<size_t>(y) * k.width() + x] != whole[static_cast<size_t>(y) * k.width() + x])
            box.x = std::min(box.x, x), box.y = std::min(box.y, y), x1 = std::max(x1, x), y1 = std::max(y1, y), ++n;
      std::fprintf(stderr, "  %d differ, %d,%d to %d,%d, drew %d,%d %dx%d\n", n, box.x, box.y, x1, y1, drawn.x, drawn.y,
                   drawn.w, drawn.h);
    }
    return drawn;
  }
  // The whole screen, but for the device bar's clock.
  std::vector<uint8_t> pixels() const {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    return noClock(sc.px);
  }
  std::vector<uint8_t> noClock(std::vector<uint8_t> px) const {
    Surface s(px.data(), RenderMode::Mono, r.app.orientation());
    s.fill(chrome::deviceBarRect(r.app.orientation(), r.app.barShape().thickness()), kBlack);
    return px;
  }
};

// The touch and what it draws, on whatever `r` shows: false when nothing
// there is to scroll.
bool checkScrollDrag(Rig& r, const std::string& what) {
  if (r.app.scrollStrip().h == 0) return false;
  const int failed = failures;
  Finger f(r);
  const int pages = f.pages();
  CHECK(pages > 1);
  for (const int p : {pages - 1, pages / 2, pages / 2, 0}) {
    const int from = f.page();
    const std::vector<uint8_t> before = f.pixels();
    // Not a drag yet: nothing moves.
    const int y = f.pageY(from);
    CHECK(f.down(y) == Refresh::None && r.app.scrollTouch() && f.step(500) == Refresh::None);
    f.move(y + kScrollDragPx - 1);
    CHECK(f.step(500) == Refresh::None && f.pixels() == before);
    // A drag, which shows the bar after a moment, and draws that alone.
    f.move(y + (p >= from ? kScrollDragPx : -kScrollDragPx));
    f.move(f.pageY(p));
    CHECK(f.step() == Refresh::None && f.step(kScrollShowMs) == Refresh::Fast);
    const Rect bar = f.draw();
    const WideBar w = wideBar(f.strip.right(), f.strip.y, f.strip.bottom(), p, pages);
    const Point zero = r.app.screenPoint({0, 0, 0, 0});  // the area's corner
    CHECK(bar.x == zero.x + w.all.x && bar.y == zero.y + w.all.y && bar.right() == zero.x + w.all.right() &&
          bar.h == f.strip.h && f.page() == from);
    Surface s = f.kept.surface(RenderMode::Mono);
    s.setOrientation(r.app.orientation());
    const std::vector<uint8_t> now = f.noClock(f.kept.px);
    // The thin bar's arrows, alone, to find the wide one's by.
    Screen thin;
    Surface a = thin.surface(RenderMode::Mono);
    a.setOrientation(r.app.orientation());
    a.clear();
    a.setShiftX(zero.x);
    a.setShiftY(zero.y);
    chrome::scrollBarSpan(a, 0, 1, w.all.bottom(), w.all.right(), w.all.y);
    int wrong = 0;
    for (int yy = 0; yy < s.height(); ++yy)
      for (int x = 0; x < s.width(); ++x) {
        const size_t i = static_cast<size_t>(yy) * s.width() + x;
        const int ax = x - zero.x, ay = yy - zero.y;
        const Rect& h = w.handle;
        const int ex = std::min(ax - h.x, h.right() - 1 - ax), ey = std::min(ay - h.y, h.bottom() - 1 - ay);
        if (h.contains(ax, ay) && ex < kScrollHandleRadius && ey < kScrollHandleRadius) continue;  // its round corners
        bool black = w.line.contains(ax, ay);
        // The thin bar's track.
        black = black || (ax == w.all.right() - 44 && ay >= w.all.y + 30 && ay < w.all.bottom() - 30);
        // Its arrows too, 32 px right of here.
        const int end = std::min(ay - w.all.y, w.all.bottom() - 1 - ay);
        if (end >= 8 && end < 24 && std::abs(ax - w.all.right() + 44) < 10) black = thin.px[i + 32] < 0x80;
        if (h.contains(ax, ay)) {
          const int gx = std::abs(2 * ax + 1 - 2 * h.x - h.w), gy = ay - h.y - h.h / 2;
          black = ex < 4 || ey < 4 || (gx < 24 && std::abs(gy) <= 10 && (gy + 10) % 9 < 3);
        }
        // The caret, 4 px of black along its sides, and its way in.
        const Rect& q = w.caret;
        const int row = std::min(ay - q.y + 1, q.bottom() - ay);  // how long it is there
        if (q.contains(ax, ay)) black = ax - q.x < row && ax - q.x >= row - 6;
        if (ax < q.x && ax >= q.x - 4 && row > 0) black = ax - q.x >= row - 6;
        // The list is as it was.
        const uint8_t want = !w.all.contains(ax, ay) ? before[i] : black ? kBlack : kWhite;
        if ((now[i] < 0x80) != (want < 0x80)) ++wrong;  // as the panel shows it
      }
    CHECK(wrong == 0);
    CHECK(f.step(1000) == Refresh::None);
    // Lifted: the page, or the same one as it was.
    CHECK(f.lift(f.pageY(p)) == Refresh::Fast && f.page() == p && !r.app.scrollTouch());
    f.draw();
    if (p == from) CHECK(f.pixels() == before);
    CHECK(r.app.takeScrollLifted() && !r.app.takeScrollLifted());
  }
  // Quick: straight to the page, with no bar.
  f.drag(pages - 1);
  CHECK(f.step() == Refresh::None && f.lift(f.pageY(pages - 1)) == Refresh::Fast && f.page() == pages - 1);
  f.draw();
  // Quicker: no point between the first and the last.
  f.down(f.strip.bottom() - 10);
  CHECK(f.lift(f.strip.y + 2) == Refresh::Fast && f.page() == 0);
  f.draw();
  // Pages passed in a refresh are not drawn: one step for them all.
  f.drag(0);
  f.step(kScrollShowMs);
  f.draw();
  logLines.clear();
  for (int p = 0; p < pages; ++p) f.move(f.pageY(p));
  CHECK(f.step() == Refresh::Fast && f.step() == Refresh::None);
  f.draw();
  // Back where it was before the panel was free: nothing to draw.
  f.move(f.pageY(0));
  f.move(f.pageY(pages - 1));
  CHECK(f.step(500) == Refresh::None);
  // Past the ends, the first page and the last.
  f.move(-40);
  CHECK(f.step() == Refresh::Fast);
  CHECK(f.lift(5000) == Refresh::Fast && f.page() == pages - 1);
  f.draw();
  // Off to the left: as it was. And back.
  const std::vector<uint8_t> last = f.pixels();
  const int off = f.strip.right() - kWideBarW - kScrollSlideOffPx - 1;
  f.drag(0);
  CHECK(f.step(kScrollShowMs) == Refresh::Fast);
  f.draw();
  f.move(f.pageY(0), off);
  CHECK(f.step() == Refresh::Fast);
  f.draw();
  CHECK(f.lift(f.pageY(0), off) == Refresh::Fast && f.page() == pages - 1);
  f.draw();
  CHECK(f.pixels() == last);
  f.drag(0);
  f.move(f.pageY(0), off);
  f.move(f.pageY(0), off + 1);
  CHECK(f.lift(f.pageY(0), off + 1) == Refresh::Fast && f.page() == 0);
  f.draw();
  // A drag too short to show a bar, back where it began: nothing at all.
  f.down(f.pageY(0));
  f.move(f.pageY(0) + kScrollDragPx);
  CHECK(f.lift(f.pageY(0)) == Refresh::None && f.page() == 0);
  // The arrows, once they lift; and a finger that only moves across.
  CHECK(f.down(f.strip.bottom() - 14, f.strip.right() - 14) == Refresh::None && f.page() == 0);
  CHECK(f.lift(f.strip.bottom() - 14, f.strip.right() - 14) == Refresh::Fast && f.page() == 1);
  f.draw();
  CHECK(logged("ui: scroll tap waited_ms=300"));
  f.down(f.strip.y + 14, f.strip.right() - 14);
  f.move(f.strip.y + 14, f.strip.x - 60);
  CHECK(f.step(500) == Refresh::None && f.lift(f.strip.y + 14, f.strip.x - 60) == Refresh::Fast && f.page() == 0);
  f.draw();
  if (failures != failed) std::fprintf(stderr, "  scrolling %s: %s\n", what.c_str(), r.where().c_str());
  return true;
}

// Opens an app by its name, and the keyboard.
void openNamed(Rig& r, const char* name, bool keyboard) {
  gApp = &r.app;
  bool found = false;
  r.app.devOpenApp(name, r.t += 1000, found);
  CHECK(found);
  if (keyboard) {
    r.tap(kBarKeyboard, kBarY);
    CHECK(kbShown(r));
  }
}

// A folder of `n` pages of pictures, open.
struct PagesRig : FilesRig {
  PagesRig(FilesSlot& st, const Settings& s, int n) : FilesRig(st, s) {
    const auto put = [&](int from, int count) {
      for (int i = from; i < count; ++i)
        st.file("/Summer at the lake/IMG_" + std::to_string(1201 + i) + ".JPG", 2000000 + 37777u * static_cast<uint32_t>(i % 60));
    };
    st.folder("/Summer at the lake");
    const auto in = [&] {
      openNamed(*this, "files", false);  // where it was left
      if (path() == "/") tapFile(0);
    };
    // As many rows as a page has.
    put(0, 30);
    in();
    const int onAll = pageOf(*this).second;
    int rows = 30;
    while (pageOf(*this).second == onAll) {
      put(rows, rows + 1);
      ++rows;
      in();
    }
    rows = rows / onAll;
    st.fake.owner.clear();
    st.folder("/Summer at the lake");
    put(0, rows * n - 2);
    in();
    CHECK(pageOf(*this).second == n);
  }
};

void scroll_bar_places() {
  for (const int h : {180, 312, 553, 640})
    for (const int pages : {1, 2, 3, 4, 7, 12, 40, 167, 400}) {
      const int top = 94, bottom = top + h;
      int lastY = -1;
      for (int p = 0; p < pages; ++p) {
        const WideBar w = wideBar(472, top, bottom, p, pages);
        CHECK(w.line.x == 382 && w.line.w == 2 && w.all.right() == 472);
        const bool caret = h - 6 < 100 * pages;
        CHECK(w.handle.x == 389 && w.handle.w == (caret ? 68 : 78) && w.handle.h >= 100);
        CHECK(w.handle.y >= top + 3 && w.handle.bottom() <= bottom - 3);
        if (p == 0) CHECK(w.handle.y == top + 3);
        if (p == pages - 1) CHECK(std::abs(w.handle.bottom() - (bottom - 3)) <= 1);
        // The caret's base is on the handle's edge, clear of its corners.
        CHECK(w.caret.w == (caret ? 10 : 0) && w.caret.h == 2 * w.caret.w && w.caret.right() == 467);
        if (caret) CHECK(w.caret.y >= w.handle.y + 6 && w.caret.bottom() <= w.handle.bottom() - 6);
        CHECK(w.handle.y >= lastY);
        lastY = w.handle.y;
        // It is beside the finger that chose its page, but at the ends.
        if (h < 2 * pages) continue;  // not a pixel for each
        const int y = top + (2 * p + 1) * h / (2 * pages), tip = w.caret.y + w.caret.h / 2;
        CHECK(scrollPageAt(y, top, bottom, pages, 0) == p);
        CHECK(std::abs(tip - std::clamp(y, top + 20, bottom - 20)) <= 4);
      }
      CHECK(scrollPageAt(top - 500, top, bottom, pages, 0) == 0);
      CHECK(scrollPageAt(bottom + 500, top, bottom, pages, 0) == pages - 1);
    }
  // At a boundary: on from the fourth pixel past it, the same going back.
  CHECK(scrollPageAt(103, 0, 400, 4, 0) == 0 && scrollPageAt(104, 0, 400, 4, 0) == 1);
  CHECK(scrollPageAt(96, 0, 400, 4, 1) == 1 && scrollPageAt(95, 0, 400, 4, 1) == 0);
  // Two pages on is two pages on; and pages too short for it have none.
  CHECK(scrollPageAt(250, 0, 400, 4, 0) == 2);
  CHECK(scrollPageAt(4, 0, 400, 100, 0) == 1 && scrollPageAt(3, 0, 400, 100, 1) == 0);
}

// Every screen with a scroll bar, held each way.
void scroll_everywhere() {
  int upright = 0;
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown})
    for (const bool keyboard : {false, true})
      {
        // Every other one set up as the owner's is.
        const bool owners = keyboard != (o == Orientation::RightEdgeUp);
        const Settings s = owners ? navigatorAs(o, withBorder()) : heldAs(o);
        const auto check = [&](Rig& r, const char* name, bool always = true) {
          const std::string what = std::string(name) + (keyboard ? " keyboard " : " ") + orientationLogName(o);
          const bool did = checkScrollDrag(r, what);
          if (always && !did) std::fprintf(stderr, "  not there: %s\n", what.c_str());
          CHECK(did || !always);
          if (did && o == Orientation::Upright && !keyboard) ++upright;
        };
        {
          Rig r(s);
          r.app.setLauncherApps(longLauncher());
          if (keyboard) r.tap(kBarKeyboard, kBarY);
          check(r, "launcher");
        }
        TestStore st;
        {
          Rig seeded(&st);
          std::vector<Task> tasks;
          for (int i = 0; i < 60; ++i) {
            bool stored;
            uint32_t id = 0;
            st.memos.put(id, 1, "A memo", {}, "A memo, number " + std::to_string(i), stored);
            tasks.push_back(makeTask(("Errand " + std::to_string(i)).c_str(), 1 + i % 5, kNoDate));
          }
          seedTasks(st, tasks);
          seedEvents(st, designEvents());
        }
        for (const char* app : {"memos", "tasks", "fonts"}) {
          Rig r(s, &st, nullptr);
          if (owners) {
            // Memos and Tasks in fonts of their own.
            AppPrefs own = r.app.appPrefs();
            CHECK(own.set(own.find("memos"), kMemosPrefFont, 2) && own.set(own.find("tasks"), kTasksPrefFont, 3));
            r.app.setAppPrefs(own);
          }
          openNamed(r, app, keyboard);
          check(r, app, std::strcmp(app, "fonts") != 0 || !keyboard);
        }
        {
          Settings d = onSaturday();
          d.orientation = s.orientation, d.lastTurned = s.lastTurned, d.barLayout = s.barLayout, d.border = s.border;
          Rig r(d, &st, nullptr);
          openNamed(r, "datebook", keyboard);
          check(r, "datebook");
        }
        // Preferences' panels, some of them taller than the window.
        for (int p = 0; p < 8; ++p) {
          TestStorage slot(fake_card::Mode::Fat32, &st);
          Rig r(s, &st, &slot);
          settingsApp = &r.app;
          ResumeState at;
          at.screen = 3;
          at.prefsPanel = static_cast<uint8_t>(p);
          r.app.restore(at, r.t, kDefaultClockSeconds * 1000);
          if (keyboard) r.tap(kBarKeyboard, kBarY);
          check(r, "a panel", false);
        }
        {
          ReaderCard rc;
          for (int i = 0; i < 20; ++i) rc.add("book" + std::to_string(i) + ".epub", epub_builder::makeEpub(gardenBook()));
          epub_builder::BookSpec b = tidesBook();
          for (int i = 0; i < 40; ++i) b.chapters.push_back({"Tide " + std::to_string(i), "<p>Out and in.</p>"});
          b.title = "0";
          rc.add("0.epub", epub_builder::makeEpub(b));
          Rig r(s);
          r.app.setBooks(&rc.books);
          openNamed(r, "reader", keyboard);
          check(r, "the library");
          r.tap(0, 0);
        }
        {
          FilesSlot slot;
          slot.folder("/Photos");
          for (int i = 0; i < 70; ++i) slot.file("/Photos/IMG_" + std::to_string(1000 + i) + ".JPG", 2000000);
          FilesRig r(slot, s);
          openNamed(r, "files", false);
          r.tapFile(0);
          if (keyboard) r.tap(kBarKeyboard, kBarY);
          check(r, "files");
        }
        {
          SampleCard card;
          TestStore records;
          RecordsRig r(card, &records, s);
          std::vector<std::string> many;
          for (int k = 0; k < 4; ++k)
            for (const std::string& p : people()) many.push_back(p);
          r.put("contacts", many);
          openNamed(r, "contacts", keyboard);
          check(r, "records");
          if (keyboard) r.tap(kBarKeyboard, kBarY);
          r.row(1);
          check(r, "a record", false);
          tapLowerLeft(r, 1);
          if (keyboard) r.tap(kBarKeyboard, kBarY);
          check(r, "a record's form", false);
        }
      }
  // The launcher, the lists, a panel or two.
  CHECK(upright >= 8);
}

void scroll_contents_and_snapshots() {
  {
    ReaderCard rc;
    epub_builder::BookSpec b = tidesBook();
    for (int i = 0; i < 40; ++i) b.chapters.push_back({"Tide " + std::to_string(i), "<p>Out and in.</p>"});
    rc.add("tides.epub", epub_builder::makeEpub(b));
    Rig r;
    r.app.setBooks(&rc.books);
    setReaderPref(r, 1, 0);
    openReaderApp(r);
    r.tap(200, readerBookY(0));
    // A book's page has no scroll bar, and takes a tap there at once.
    CHECK(r.at("screen=reader:page") && r.app.scrollStrip().h == 0);
    CHECK(r.app.tap(470, 400, r.t) == Refresh::Fast && !r.app.scrollTouch());
    readerMenu(r);
    tapMenu(r, 1);
    CHECK(r.at("screen=reader:contents page=1/"));
    CHECK(checkScrollDrag(r, "contents"));
  }
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  settingsApp = &r.app;
  st.boot();
  bool stored;
  uint32_t id = 0;
  for (int i = 0; i < 12 * store::kSnapshotEverySaves; ++i) {
    id = store.memos.at(store.memos.put(id, 1, "Added", {}, "Draft " + std::to_string(i), stored)).id;
    if (i % store::kSnapshotEverySaves == 0) st.settle();
  }
  st.settle();
  openStoragePanel(r);
  toLastPage(r);
  tapCtl(r, 3);
  r.pump(st);
  CHECK(r.at("screen=restore"));
  if (pageOf(r).second > 1) CHECK(checkScrollDrag(r, "snapshots"));
  // Where there is nothing to scroll, or an editor, or anything open over a
  // list, a tap there does what it does at once.
  TestStore ms;
  MemoRig m(&ms);
  CHECK(m.app.scrollStrip().h == 0);  // the launcher's one page
  m.openMemos();
  const bool more = pageOf(m).second > 1;
  CHECK((m.app.scrollStrip().h > 0) == more);
  m.tap(kBarMenu, kBarY);
  CHECK(m.app.scrollStrip().h == 0 && m.app.tap(470, 400, m.t) == Refresh::Fast && over(m, "none"));
  m.tap(200, listRowY(2));
  CHECK(m.at("screen=memo:3/9") && m.app.scrollStrip().h == 0);
  m.app.tap(470, 400, m.t);
  CHECK(!m.app.scrollTouch());
}

// What ends a drag: nothing is chosen, and the lift after it does nothing.
void scroll_interrupted() {
  FilesSlot slot;
  slot.folder("/Photos");
  for (int i = 0; i < 70; ++i) slot.file("/Photos/IMG_" + std::to_string(1000 + i) + ".JPG", 2000000);
  FilesRig r(slot);
  r.open();
  r.tapFile(0);
  Finger f(r);
  const int last = f.pages() - 1;
  const std::vector<uint8_t> list = f.pixels();
  const auto dragged = [&](bool bar) {
    f.drag(last);
    CHECK((f.step(bar ? kScrollShowMs : 0) == Refresh::Fast) == bar);
    f.draw();
    logLines.clear();
  };
  const auto over0 = [&](const char* why) {
    CHECK(!r.app.scrollTouch() && logged((std::string("ui: scroll end why=") + why).c_str()));
    f.draw();
    r.app.move(0, 0, r.t);
    CHECK(f.lift(f.pageY(last)) == Refresh::None && f.page() == 0);
    CHECK(!r.app.takeScrollLifted());
  };
  for (const bool bar : {false, true}) {
    // A dialog.
    dragged(bar);
    CHECK(r.app.lowBattery() == Refresh::Fast && over(r, "alert"));
    over0("redraw");
    tapButton(r, 0);
    f.draw();
    CHECK(f.pixels() == list);
    // Another touch, the last one's lift not having come; a button.
    dragged(bar);
    CHECK((r.app.tap(kBarTime, kBarY, r.t) == Refresh::Fast) == bar);
    over0("touch");
    CHECK(f.pixels() == list);
    dragged(bar);
    CHECK((r.key(Key::LeftButton) == Refresh::Fast) == bar);
    over0("key");
    // Its lift not coming at all: the firmware says so, or it goes quiet.
    dragged(bar);
    CHECK((r.app.dropTouch("no_lift") == Refresh::Fast) == bar);
    over0("no_lift");
    CHECK(f.pixels() == list);
    dragged(bar);
    CHECK((f.step(kScrollDropMs) == Refresh::Fast) == bar);
    over0("lost");
    CHECK(f.pixels() == list);
    // The folder read again.
    dragged(bar);
    slot.file("/Photos/Added.JPG", 1);
    slot.checking = true;
    r.app.sleep(r.t, 80);
    CHECK(logged("ui: scroll end why=sleep"));
    r.app.wake(r.t, r.app.clockMs(r.t));
    slot.checked();
    f.drag(last);
    f.step(kScrollShowMs);
    logLines.clear();
    r.tick();
    CHECK(logged("ui: files list ") && !r.app.scrollTouch() && logged("ui: scroll end why=redraw"));
    CHECK(f.lift(f.pageY(last)) == Refresh::None && f.page() == 0);
    slot.fake.owner.erase("/Photos/Added.JPG");
    r.app.sleep(r.t, 80);
    slot.checking = true;
    r.app.wake(r.t, r.app.clockMs(r.t));
    slot.checked();
    r.tick();
    f.draw();
    CHECK(f.pixels() == list);
    // The app closing.
    dragged(bar);
    CHECK(r.key(Key::BottomButton) == Refresh::Full && r.at("screen=launcher"));
    CHECK(f.lift(300) == Refresh::None && r.at("screen=launcher"));
    r.open();  // where it was left
    f.draw();
  }
  // A tap that has not lifted is lost with it, as a drag is.
  f.down(f.pageY(0));
  r.app.lowBattery();
  CHECK(f.lift(f.pageY(0)) == Refresh::None && over(r, "alert"));
  tapButton(r, 0);
  // A row, where the finger is in the strip and a row takes a tap.
  const Rect row = FilesRig::row(1);
  CHECK(f.down(row.y + 10, f.strip.x + 4) == Refresh::None && over(r, "none"));
  CHECK(f.lift(row.y + 10, f.strip.x + 4) == Refresh::Fast && over(r, "file_details"));
  tapButton(r, 0);

  // The timer going off.
  Rig w;
  w.app.setLauncherApps(longLauncher());
  w.app.startTimer(90, w.t, "serial");
  Finger g(w);
  g.drag(1);
  g.step(kScrollShowMs);
  g.draw();
  logLines.clear();
  CHECK(w.app.tick(w.t += 3600000) != Refresh::None && over(w, "timer_done"));
  CHECK(logged("ui: scroll end why=redraw") && g.lift(g.strip.bottom()) == Refresh::None);
  CHECK(w.at("screen=launcher page=1/"));
}

// What is logged of a drag: numbers.
void scroll_log() {
  FilesSlot slot;
  PagesRig r(slot, testDefaults(), 12);
  Finger f(r);
  logLines.clear();
  const int y = f.pageY(0);
  f.down(y);
  f.move(y + kScrollDragPx);
  f.step(kScrollShowMs);
  for (int p = 0; p < 8; ++p) f.move(f.pageY(p));
  f.step();
  f.lift(f.pageY(7));
  CHECK(logged("ui: scroll start page=1 pages=12 waited_ms=10"));
  CHECK(logged("ui: scroll step page=1 pages=12") && logged("ui: scroll step page=8 pages=12"));
  char end[120];
  std::snprintf(end, sizeof(end), "ui: scroll end why=lift from=1 to=8 pages=12 moved=%d passed=7 drawn=2 ms=210",
                f.pageY(7) - y);
  CHECK(logged(end) && logged("ui: page to=8/12"));
}

// The bar, drawn.
void scroll_pictures() {
  const auto picture = [](Rig& r, int p, const char* name) {
    Finger f(r);
    f.drag(p);
    f.step(kScrollShowMs);
    f.draw();
    renderBoth(r.app, r.t, name);
  };
  const Settings owners = navigatorAs(Orientation::Upright, withBorder());
  const struct {
    int pages, at;
    const char* name;
  } kBars[] = {{2, 1, "scroll-2"},           {4, 0, "scroll-4-first"},      {4, 2, "scroll-4"},
               {12, 7, "scroll-12"},         {167, 4, "scroll-167-top"},    {167, 61, "scroll-167"},
               {167, 162, "scroll-167-end"}};
  for (const auto& b : kBars) {
    FilesSlot slot;
    PagesRig r(slot, owners, b.pages);
    picture(r, b.at, b.name);
  }
  {
    FilesSlot slot;
    PagesRig r(slot, owners, 167);
    renderBoth(r.app, r.t, "scroll-thin-167");
  }
  {
    FilesSlot slot;
    PagesRig r(slot, navigatorAs(Orientation::RightEdgeUp, withBorder()), 12);
    picture(r, 7, "scroll-turned");
  }
  TestStore st;
  seedTasks(st, designTasks());
  Rig r(owners, &st, nullptr);
  openNamed(r, "tasks", false);
  picture(r, pageOf(r).second - 1, "scroll-tasks");
}

void test_scroll_drag() {
  scroll_bar_places();
  scroll_everywhere();
  scroll_contents_and_snapshots();
  scroll_interrupted();
  scroll_log();
  for (const int pages : {2, 4, 12, 150}) {
    FilesSlot slot;
    PagesRig r(slot, testDefaults(), pages);
    CHECK(checkScrollDrag(r, std::to_string(pages) + " pages"));
  }
  scroll_pictures();
}

}  // namespace
