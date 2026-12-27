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
  uint32_t downAt = 0;

  explicit Finger(Rig& rig) : r(rig) { draw(); }
  int pages() const { return pageOf(r).second; }
  int page() const { return pageOf(r).first - 1; }
  // Beside the middle of page `p`'s part of the bar.
  int pageY(int p) const { return strip.y + (2 * p + 1) * strip.h / (2 * pages()); }
  Point at(int y, int x) const { return r.app.tapPoint({x < 0 ? strip.x + strip.w / 2 : x, y, 1, 1}); }

  Refresh down(int y, int x = -1) {
    const Point p = at(y, x);
    downAt = r.t += 1000;
    return r.app.tap(p.x, p.y, r.t);
  }
  void move(int y, int x = -1) {
    const Point p = at(y, x);
    r.app.move(p.x, p.y, r.t += 10);
  }
  Refresh lift(int y, int x = -1) {
    const Point p = at(y, x);
    r.t += 10;
    return r.app.release(p.x, p.y, r.t - downAt, r.t);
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
  // The whole screen.
  std::vector<uint8_t> pixels() const {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    return sc.px;
  }
  std::vector<uint8_t> noClock(std::vector<uint8_t> px) const { return px; }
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
    CHECK(f.down(y) == Refresh::None && r.app.scrollTouch() && f.step(100) == Refresh::None);
    f.move(y + kScrollDragPx - 1);
    CHECK(f.step(100) == Refresh::None && f.pixels() == before);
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
        black = black || (ax == w.all.right() - 38 && ay >= w.all.y + 30 && ay < w.all.bottom() - 30);
        // Its arrows too, 26 px right of here.
        const int end = std::min(ay - w.all.y, w.all.bottom() - 1 - ay);
        if (end >= 8 && end < 24 && std::abs(ax - w.all.right() + 38) < 10) black = thin.px[i + 26] < 0x80;
        if (h.contains(ax, ay)) {
          const int gx = std::abs(2 * ax + 1 - 2 * h.x - h.w), gy = ay - h.y - h.h / 2;
          black = ex < 3 || ey < 3 || (gx < 24 && std::abs(gy) <= 10 && (gy + 10) % 9 < 3);
        }
        // The caret, 3 px of black along its sides, and its way in.
        const Rect& q = w.caret;
        const int row = std::min(ay - q.y + 1, q.bottom() - ay);  // how long it is there
        if (q.contains(ax, ay)) black = ax - q.x < row && ax - q.x >= row - 4;
        if (ax < q.x && ax >= q.x - 3 && row > 0) black = ax - q.x >= row - 4;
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
  CHECK(f.step(kScrollSpeedMs) == Refresh::Fast && f.step() == Refresh::None);
  f.draw();
  // Back where it was before the panel was free: nothing to draw.
  f.move(f.pageY(0));
  f.move(f.pageY(pages - 1));
  CHECK(f.step(500) == Refresh::None);
  // Past the ends, the first page and the last.
  f.move(-40);
  CHECK(f.step(kScrollSpeedMs) == Refresh::Fast);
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
  CHECK(logged("ui: scroll tap waited_ms=10"));
  f.down(f.strip.y + 14, f.strip.right() - 14);
  f.move(f.strip.y + 14, f.strip.x - 60);
  CHECK(f.step(100) == Refresh::None && f.lift(f.strip.y + 14, f.strip.x - 60) == Refresh::Fast && f.page() == 0);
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
    r.keyboardTap();
    CHECK(kbShown(r));
  }
}

// A folder of `n` pages of pictures, open.
struct PagesRig : FilesRig {
  int pages = 0;  // the folder's pages: n, or fewer where kMaxFiles stops it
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
    // As many rows as a page has: the files that fill the pages there are,
    // and then one more page.
    put(0, 30);
    in();
    const int onAll = pageOf(*this).second;
    int files = 30;
    const auto toNextPage = [&] {
      const int was = pageOf(*this).second;
      while (pageOf(*this).second == was) {
        put(files, files + 1);
        ++files;
        in();
      }
      return files - 1;  // the most that fill `was` pages
    };
    const int full = toNextPage(), rows = toNextPage() - full;
    // A folder lists at most kMaxFiles: at a short line, fewer pages than
    // asked for.
    pages = std::min(n, onAll + (kMaxFiles + 1 - full) / rows);
    st.fake.owner.clear();
    st.folder("/Summer at the lake");
    put(0, full + rows * (pages - onAll) - 1);
    in();
    CHECK(pageOf(*this).second == pages);
  }
};

void scroll_bar_places() {
  for (const int h : {180, 312, 553, 640})
    for (const int pages : {1, 2, 3, 4, 7, 12, 40, 167, 400}) {
      const int top = 94, bottom = top + h;
      int lastY = -1;
      for (int p = 0; p < pages; ++p) {
        const WideBar w = wideBar(472, top, bottom, p, pages);
        CHECK(w.line.x == 394 && w.line.w == 2 && w.all.right() == 472);
        const bool caret = h - 6 < 100 * pages;
        CHECK(w.handle.x == 401 && w.handle.w == (caret ? 56 : 66) && w.handle.h >= 100);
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
        const Settings s = owners ? heldAs(o, withBorder()) : heldAs(o);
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
          if (keyboard) r.keyboardTap();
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
          d.orientation = s.orientation, d.lastTurned = s.lastTurned, d.border = s.border;
          Rig r(d, &st, nullptr);
          openNamed(r, "datebook", keyboard);
          // Upright with the keyboard closed, Saturday's day fits above the
          // action bar in every font (since its buttons are 44 px tall).
          check(r, "datebook", keyboard || o != Orientation::Upright);
        }
        // Preferences' panels, some of them taller than the window.
        for (int p = 0; p < 11; ++p) {
          TestStorage slot(fake_card::Mode::Fat32, &st);
          Rig r(s, &st, &slot);
          settingsApp = &r.app;
          ResumeState at;
          at.screen = 3;
          at.prefsPanel = static_cast<uint8_t>(9 + p);  // each panel and page, as the record holds it
          r.app.restore(at, r.t, kDefaultClockSeconds * 1000);
          if (keyboard) r.keyboardTap();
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
          if (keyboard) r.keyboardTap();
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
          if (keyboard) r.keyboardTap();
          r.row(1);
          check(r, "a record", false);
          tapLowerLeft(r, 1);
          if (keyboard) r.keyboardTap();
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
    tapBook(r, 0);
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
  m.menuTap();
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
    CHECK((r.app.tap(300, 780, r.t) == Refresh::Fast) == bar);  // the action bar's empty right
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

// A finger and a panel, by the clock: a pass of the firmware's loop every 5 ms,
// a point from the touch controller every 10 when the finger has moved, and a
// refresh that takes 550.
struct Swipe {
  std::vector<int> bars;  // the page of each step drawn, from 1
  int refreshes = 0;      // those, and the list's own
  int lastBarMs = -1;     // when the last bar's refresh began, from the finger coming down
  int pageMs = -1;        // from the lift until the page is on the panel
};
// `y(ms)` is where the finger is, until it lifts at `liftMs`.
template <class Y>
Swipe swiped(Rig& r, int liftMs, Y y) {
  constexpr uint32_t kRefreshMs = 550;
  const Rect strip = r.app.scrollStrip();
  const auto at = [&](int ms) { return r.app.tapPoint({strip.x + strip.w / 2, y(ms), 1, 1}); };
  Swipe s;
  r.t += 1000;
  const uint32_t down = r.t;
  Point p = at(0);
  CHECK(r.app.tap(p.x, p.y, r.t) == Refresh::None);
  uint32_t busyTo = 0;
  for (int ms = 5; ms < liftMs; ms += 5) {
    r.t = down + static_cast<uint32_t>(ms);
    if (ms % 10 == 0) p = at(ms);
    r.app.move(p.x, p.y, r.t);
    if (r.t < busyTo || r.app.scrollStep(r.t) == Refresh::None) continue;
    const std::string& l = logLines.back();
    s.bars.push_back(std::atoi(l.c_str() + l.find("step page=") + 10));
    ++s.refreshes;
    s.lastBarMs = ms;
    busyTo = r.t + kRefreshMs;
  }
  r.t = down + static_cast<uint32_t>(liftMs);
  p = at(liftMs);
  if (r.app.release(p.x, p.y, static_cast<uint32_t>(liftMs), r.t) != Refresh::None) {
    ++s.refreshes;
    s.pageMs = static_cast<int>(std::max(busyTo, r.t) + kRefreshMs - r.t);
  }
  return s;
}
// From `a` to `b` in `ms`, as a hand goes: slow, fast, slow.
int eased(int a, int b, int ms, int at) {
  const double u = std::clamp(static_cast<double>(at) / ms, 0.0, 1.0);
  return a + static_cast<int>((b - a) * u * u * u * (10 - 15 * u + 6 * u * u));
}

// A bar is not drawn at a page that the finger is only passing.
void scroll_settles() {
  const auto is = [](const char* what, const Swipe& s, const std::vector<int>& bars, int refreshes) {
    const bool ok = s.bars == bars && s.refreshes == refreshes;
    CHECK(ok);
    if (ok) return;
    std::fprintf(stderr, "  %s: %d refreshes, bars", what, s.refreshes);
    for (const int b : s.bars) std::fprintf(stderr, " %d", b);
    std::fprintf(stderr, ", the last at %d ms, the page %d ms after the lift\n", s.lastBarMs, s.pageMs);
  };
  {
    FilesSlot slot;
    PagesRig r(slot, testDefaults(), 3);
    const Rect strip = r.app.scrollStrip();
    const int part = strip.h / 3, first = strip.y + part / 2, last = strip.bottom() - part / 2;
    for (const int ms : {250, 350, 500}) {
      // Fast from the first page to the last, and held there: one bar, soon.
      Swipe s = swiped(r, 2500, [&](int t) { return eased(first, last, ms, t); });
      is("fast, then held", s, {3}, 2);
      CHECK(s.lastBarMs <= ms + 80 && pageOf(r).first == 3 && logged("drawn=1 held=1 held_ms="));
      // The same back, lifted at the end of it: no bar, and no wait for one.
      s = swiped(r, ms, [&](int t) { return eased(last, first, ms, t); });
      is("fast, then lifted", s, {}, 1);
      CHECK(s.pageMs == 550 && pageOf(r).first == 1);
      // Lifted still moving.
      s = swiped(r, ms * 3 / 4, [&](int t) { return eased(first, last, ms, t); });
      is("lifted at speed", s, {}, 1);
      toFirstPage(r);
      // There and back, without stopping.
      if (ms == 500) continue;
      is("there and back", swiped(r, 2500, [&](int t) {
           return t < ms ? eased(first, last, ms, t) : eased(last, first, ms, t - ms);
         }), {1}, 2);
    }
    // A page a second: every page.
    is("slow", swiped(r, 3500, [&](int t) { return std::min(last, first + part * t / 1000); }), {1, 2, 3}, 4);
    toFirstPage(r);
    // Fast to the second, then slowly to the third.
    is("fast, then slow", swiped(r, 3500, [&](int t) {
         return t < 300 ? eased(first, first + part, 300, t) : std::min(last, first + part + part * (t - 300) / 1500);
       }), {2, 3}, 3);
    toFirstPage(r);
    // Fast to the second while the panel has nothing to do, a stop, and fast to the third.
    is("fast twice", swiped(r, 3500, [&](int t) {
         return t < 1200 ? eased(first, first + part, 300, t) : eased(first + part, last, 300, t - 1200);
       }), {2, 3}, 3);
  }
  {
    // Steady, too fast for every page, past how long a step waits: some.
    FilesSlot slot;
    PagesRig r(slot, testDefaults(), 12);
    const Rect strip = r.app.scrollStrip();
    logLines.clear();
    const Swipe s = swiped(r, 3500, [&](int t) { return strip.y + 5 + std::min(t, 2500) * (strip.h - 10) / 2500; });
    CHECK(s.bars.size() == 3 && s.bars.back() == 12 && s.refreshes == 4);
    CHECK(logged("held_ms=600"));
  }
  {
    // Where a page's part of the bar is 4 px.
    FilesSlot slot;
    PagesRig r(slot, testDefaults(), 150);
    const Rect strip = r.app.scrollStrip();
    // Slowly, each refresh shows where it is.
    Swipe s = swiped(r, 4500, [&](int t) { return strip.y + 5 + std::min(t, 4000) * 60 / 4000; });
    CHECK(s.bars.size() == 8 && s.bars.front() == 1 && logged("held=0 held_ms=0 "));
    // Far and fast, then slowly to the very page: none on the way.
    s = swiped(r, 4000, [&](int t) {
      return t < 500 ? eased(strip.y + 5, strip.y + 485, 500, t) : strip.y + 485 + std::min(t - 500, 2000) * 30 / 2000;
    });
    CHECK(s.bars.size() == 5 && s.bars.front() > r.pages * 2 / 3);
  }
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
  // Held, and drawn once the finger has kept still.
  CHECK(f.step() == Refresh::None && f.step(kScrollSpeedMs - 10) == Refresh::None && f.step(10) == Refresh::None);
  CHECK(f.step(kScrollSettleMs - 10) == Refresh::None && f.step(10) == Refresh::Fast);
  f.lift(f.pageY(7));
  CHECK(logged("ui: scroll start why=move page=1 pages=12 waited_ms=10"));
  CHECK(logged("ui: scroll step page=1 pages=12 held_ms=0") && logged("ui: scroll step page=8 pages=12 held_ms=110"));
  char end[160];
  std::snprintf(end, sizeof(end), "ui: scroll end why=lift from=1 to=8 pages=12 moved=%d passed=7 drawn=2 held=1 held_ms=110 ms=320",
                f.pageY(7) - y);
  CHECK(logged(end) && logged("ui: page to=8/12"));
}

// A finger that keeps still: the bar, at the page showing.
void scroll_rests() {
  FilesSlot slot;
  PagesRig r(slot, testDefaults(), 12);
  Finger f(r);
  const std::vector<uint8_t> list = f.pixels();
  // On a row beside the seventh page's part of the bar, and lifted there.
  logLines.clear();
  CHECK(f.down(f.pageY(6)) == Refresh::None);
  f.move(f.pageY(6) + kScrollDragPx - 1);
  r.t = f.downAt + kScrollRestMs - 20;
  f.move(f.pageY(6) + 3);
  CHECK(f.step() == Refresh::None && f.pixels() == list);
  f.move(f.pageY(6) + 3);  // the 250th millisecond
  CHECK(f.step() == Refresh::Fast && f.step(1000) == Refresh::None);
  CHECK(logged("ui: scroll start why=hold page=1 pages=12 waited_ms=250") && logged("ui: scroll step page=1 pages=12"));
  CHECK(f.draw().w == kWideBarW + kWideBarLineW);
  CHECK(f.lift(f.pageY(6) + 3) == Refresh::Fast && f.page() == 0 && over(r, "none"));
  f.draw();
  CHECK(f.pixels() == list && !logged("ui: scroll tap") && logged("ui: scroll end why=lift from=1 to=1 "));
  const auto rest = [&](int y) {
    f.down(y);
    r.t = f.downAt + kScrollRestMs;
    f.move(y);
  };
  // Moved, it follows the finger, from the usual 12 px on.
  rest(f.pageY(6));
  CHECK(f.step() == Refresh::Fast);
  f.move(f.pageY(6) + kScrollDragPx - 1);
  CHECK(f.step(500) == Refresh::None);
  f.move(f.pageY(6) - kScrollDragPx);
  CHECK(f.step(500) == Refresh::Fast && f.lift(f.pageY(7)) == Refresh::Fast && f.page() == 7);
  f.draw();
  // On an arrow, it does not turn the page; and a tap does, up to the last.
  rest(f.strip.bottom() - 14);
  CHECK(f.lift(f.strip.bottom() - 14) == Refresh::None && f.page() == 7);
  f.down(f.strip.bottom() - 14);
  r.t = f.downAt + kScrollRestMs - 20;
  f.move(f.strip.bottom() - 14);
  CHECK(f.lift(f.strip.bottom() - 14) == Refresh::None && f.page() == 7);
  f.down(f.strip.bottom() - 14, f.strip.right() - 14);
  r.t = f.downAt + kScrollRestMs - 20;
  CHECK(f.lift(f.strip.bottom() - 14, f.strip.right() - 14) == Refresh::Fast && f.page() == 8);
  f.draw();
  // Its lift late in the queue: the touch controller says it was a tap.
  f.down(f.strip.y + 14, f.strip.right() - 14);
  const Point p = f.at(f.strip.y + 14, f.strip.right() - 14);
  CHECK(r.app.release(p.x, p.y, 90, r.t += 400) == Refresh::Fast && f.page() == 7);
  f.draw();
  // By the clock, with the panel free, at 250 ms.
  const Swipe s = swiped(r, 1500, [&](int) { return f.pageY(2); });
  CHECK(s.bars == std::vector<int>{8} && s.lastBarMs == 250 && s.refreshes == 2 && f.page() == 7);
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
  const Settings owners = heldAs(Orientation::Upright, withBorder());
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
    PagesRig r(slot, heldAs(Orientation::RightEdgeUp, withBorder()), 12);
    picture(r, 7, "scroll-turned");
  }
  TestStore st;
  seedTasks(st, designTasks());
  Rig r(owners, &st, nullptr);
  openNamed(r, "tasks", false);
  picture(r, pageOf(r).second - 1, "scroll-tasks");
}

// A flick up or down on a paged screen's content turns a page, and a tap
// there is taken when it lifts or keeps still (flick.h's ContentFlick).
void content_flick_rules() {
  // The rules alone: 24 px either way, more up or down than across, within
  // 600 ms; a tap stays within 16 px however long it is down.
  CHECK(classifyContent(200, 400, 200, 376, 90, true).move == NavMove::Up);
  CHECK(classifyContent(200, 400, 200, 424, 90, true).move == NavMove::Down);
  CHECK(classifyContent(200, 400, 200, 377, 90, true).move == NavMove::None);
  CHECK(std::string(classifyContent(200, 400, 200, 377, 90, true).reason) == "short");
  CHECK(classifyContent(200, 400, 210, 390, 90, false).move == NavMove::Go);
  CHECK(classifyContent(200, 400, 200, 400, 5000, false).move == NavMove::Go);
  CHECK(std::string(classifyContent(200, 400, 202, 401, 90, true).reason) == "wandered");
  CHECK(classifyContent(200, 400, 260, 370, 90, true).move == NavMove::Right);
  CHECK(classifyContent(200, 400, 200, 300, 700, true).move == NavMove::None);
  CHECK(std::string(classifyContent(200, 400, 200, 300, 700, true).reason) == "slow");
  ContentFlick c;
  c.down(100, 200, 1000, 0);
  c.move(110, 210);
  CHECK(!c.wandered() && !c.takeRest(1000 + kContentRestMs - 1) && c.takeRest(1000 + kContentRestMs));
  CHECK(!c.takeRest(5000));  // once
  c.down(100, 200, 1000, 0);
  c.move(100, 217);
  CHECK(c.wandered() && !c.takeRest(9000));
}

void content_flicks() {
  content_flick_rules();
  FilesSlot slot;
  slot.folder("/Boxes");
  for (int i = 0; i < 70; ++i) slot.folder("/Boxes/Box " + std::to_string(100 + i));
  FilesRig r(slot);
  r.open();
  r.tapFile(0);
  CHECK(r.path() == "/Boxes" && pageOf(r).first == 1 && pageOf(r).second > 2);
  const int pages = pageOf(r).second;
  const Rect row = FilesRig::row(2);
  const int x = row.x + row.w / 2, y = row.y + row.h / 2;
  uint32_t downAt = 0;
  const auto down = [&](int ay) {
    const Point p = r.app.tapPoint({x, ay, 1, 1});
    downAt = r.t += 1000;
    return r.app.tap(p.x, p.y, r.t);
  };
  const auto move = [&](int ay, uint32_t ms = 10) {
    const Point p = r.app.tapPoint({x, ay, 1, 1});
    r.app.move(p.x, p.y, r.t += ms);
  };
  const auto lift = [&](int ay, int ax = -1) {
    const Point p = r.app.tapPoint({ax < 0 ? x : ax, ay, 1, 1});
    r.t += 10;
    return r.app.release(p.x, p.y, r.t - downAt, r.t);
  };
  const std::vector<uint8_t> first = r.pixels();
  // A flick up, from a row: nothing as it comes down, the next page when it
  // lifts, and the row not opened.
  logLines.clear();
  CHECK(down(y) == Refresh::None && r.app.scrollTouch() && r.pixels() == first);
  move(y - 40, 40);
  CHECK(lift(y - 60) == Refresh::Fast && pageOf(r).first == 2 && r.path() == "/Boxes");
  CHECK(logged("ui: contact from=") && logged("move=up reason=flick") && logged("ui: page to=2/"));
  CHECK(!r.app.scrollTouch());
  // A flick down, the page before; and again, past the first: nothing.
  down(y);
  CHECK(lift(y + kFlickUpMinPx) == Refresh::Fast && pageOf(r).first == 1);
  down(y);
  CHECK(lift(y + 80) == Refresh::None && pageOf(r).first == 1 && logged("ui: page unchanged at=1/"));
  // Up to the last page, and no further.
  for (int k = 1; k < pages; ++k) {
    down(y + 100);
    lift(y);
  }
  CHECK(pageOf(r).first == pages);
  down(y + 100);
  CHECK(lift(y) == Refresh::None && pageOf(r).first == pages);
  for (int k = 1; k < pages; ++k) {
    down(y);
    lift(y + 100);
  }
  CHECK(pageOf(r).first == 1 && r.pixels() == first);
  // Too short, sideways, or too slow: nothing, and no row opened.
  logLines.clear();
  down(y);
  CHECK(lift(y - kFlickUpMinPx + 1) == Refresh::None && logged("move=none reason=short"));
  down(y);
  CHECK(lift(y - 30, x + 60) == Refresh::None && logged("move=right reason=flick"));
  down(y);
  r.t += kFlickMaxMs;
  CHECK(lift(y - 100) == Refresh::None && logged("move=none reason=slow"));
  // Away and back: no tap.
  down(y);
  move(y - kTapMaxAcrossPx - 1);
  CHECK(lift(y) == Refresh::None && logged("move=none reason=wandered"));
  CHECK(r.path() == "/Boxes" && pageOf(r).first == 1);
  // A tap: taken when it lifts, where it came down (row 2: the folder
  // above is row 0).
  logLines.clear();
  CHECK(down(y) == Refresh::None && r.path() == "/Boxes");
  move(y + 5);
  CHECK(lift(y + 8) == Refresh::Fast && r.path() == "/Boxes/Box 101" && logged("move=go reason=tap"));
}

// Kept still: a tap at kContentRestMs, before it lifts; its lift then does
// nothing.
void content_flick_rests() {
  FilesSlot slot;
  slot.folder("/Boxes");
  for (int i = 0; i < 70; ++i) slot.folder("/Boxes/Box " + std::to_string(100 + i));
  FilesRig r(slot);
  r.open();
  r.tapFile(0);
  const Rect row = FilesRig::row(2);
  const int x = row.x + row.w / 2, y = row.y + row.h / 2;
  const Point at = r.app.tapPoint({x, y, 1, 1}), still = r.app.tapPoint({x, y + 2, 1, 1});
  const Point up = r.app.tapPoint({x, y - 100, 1, 1});
  logLines.clear();
  const uint32_t downAt = r.t += 1000;
  CHECK(r.app.tap(at.x, at.y, r.t) == Refresh::None);
  r.app.move(still.x, still.y, r.t = downAt + kContentRestMs - 20);
  CHECK(!r.app.takeRestTap() && r.app.scrollStepDue(r.t));
  r.app.move(still.x, still.y, r.t = downAt + kContentRestMs);
  CHECK(r.app.takeRestTap() && !r.app.takeRestTap());
  CHECK(r.app.restTap(r.t) == Refresh::Fast && r.path() == "/Boxes/Box 101" && !r.app.scrollStepDue(r.t));
  CHECK(logged("ui: contact tap why=hold at=") && logged("held_ms=200"));
  CHECK(r.app.release(up.x, up.y, 300, r.t += 100) == Refresh::None && logged("move=none reason=tapped"));
  CHECK(r.path() == "/Boxes/Box 101");
}
void content_flicks_interrupted() {
  FilesSlot slot;
  slot.folder("/Boxes");
  for (int i = 0; i < 70; ++i) slot.folder("/Boxes/Box " + std::to_string(100 + i));
  FilesRig r(slot);
  r.open();
  r.tapFile(0);
  const Rect row = FilesRig::row(2);
  const Point at = r.app.tapPoint(row), up = r.app.tapPoint({row.x, row.y - 80, row.w, row.h});
  // A button while the finger is down: its lift does nothing.
  logLines.clear();
  CHECK(r.app.tap(at.x, at.y, r.t += 1000) == Refresh::None);
  r.key(Key::LeftButton);
  CHECK(!r.app.scrollTouch() && logged("ui: contact dropped why=key"));
  CHECK(r.app.release(up.x, up.y, 90, r.t += 90) == Refresh::None && pageOf(r).first == 1);
  // Its lift missed, the next touch drops it.
  CHECK(r.app.tap(at.x, at.y, r.t += 1000) == Refresh::None);
  r.app.tap(at.x, at.y, r.t += 1000);
  CHECK(logged("ui: contact dropped why=touch") && r.app.scrollTouch());
  r.app.release(at.x, at.y, 80, r.t += 80);
  CHECK(r.path() == "/Boxes/Box 101");
  // Or the firmware says it will not come.
  r.app.dropTouch("no_lift");
  // A list of one page takes a tap as it comes down, as before.
  FilesSlot one;
  one.folder("/Few");
  one.folder("/Few/Box");
  FilesRig s(one);
  s.open();
  s.tapFile(0);
  CHECK(s.path() == "/Few" && pageOf(s).second == 1);
  const Point p = s.app.tapPoint(FilesRig::row(1));
  CHECK(s.app.tap(p.x, p.y, s.t += 1000) == Refresh::Fast && !s.app.scrollTouch() && s.path() == "/Few/Box");
}

void test_scroll_drag() {
  scroll_bar_places();
  scroll_everywhere();
  scroll_contents_and_snapshots();
  scroll_interrupted();
  scroll_log();
  scroll_settles();
  scroll_rests();
  for (const int pages : {2, 4, 12, 150}) {
    FilesSlot slot;
    PagesRig r(slot, testDefaults(), pages);
    CHECK(checkScrollDrag(r, std::to_string(pages) + " pages"));
  }
  scroll_pictures();
  content_flicks();
  content_flick_rests();
  content_flicks_interrupted();
}

}  // namespace
