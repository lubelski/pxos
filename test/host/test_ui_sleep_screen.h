// The sleep screen's choice (Preferences > Display > Sleep screen,
// app_sleep_screen.cpp, docs/power.md#the-sleep-screen): Text as it always
// was; Pictures, WxOS's sleep pictures, a different one each sleep; Book
// cover, the cover of the book last open in the Reader, made before the
// sleep and kept in the card's cache, a picture when there is none. Each
// fills the panel upright, the same in Dark, with no border over it; the low
// battery's sleep is Text whatever the choice. The setting's stored byte
// and its line in settings.txt. Included by test_ui.cpp, after
// test_ui_reader_pictures.h.
#pragma once

#include "../../src/picture/draw.h"
#include "../../src/picture/sleep_pictures.h"

namespace {

// The whole panel, upright, as `app` draws it in Mono.
std::vector<uint8_t> sleepPixels(const App& app, uint32_t t) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  app.draw(s, t);
  return sc.px;
}

// The panel's 1-bit frame (presentMono()) of what `app` draws: as the glue
// presents it, by the orientation the draw left the surface in.
std::vector<uint8_t> sleepPanel(const App& app, uint32_t t) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  app.draw(s, t);
  std::vector<uint8_t> frame(static_cast<size_t>(kPanelW / 8) * kPanelH);
  presentMono(s, frame.data(), kPanelW / 8);
  return frame;
}

// The whole panel in Gray4, as a Gray4 build draws it.
std::vector<uint8_t> sleepGrayPixels(const App& app, uint32_t t) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Gray4);
  app.draw(s, t);
  return sc.px;
}

// Sleep picture `p` alone on the panel, in Mono.
std::vector<uint8_t> pictureAlonePixels(const picture::SleepPicture& p) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  p.draw(s);
  return sc.px;
}

// The sleep screen's choice set in Preferences > Display: its line's picker,
// then the choice's row.
template <class R>
void chooseSleepScreen(R& r, SleepScreen choice) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.panel("Display") == Refresh::Fast);
  const Point p = r.app.tapPoint(r.app.prefsControlAt(kEdgeCount + 1));
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=sleep_screen control=0"));
  const Rect item = onScreen(r.app, r.app.popupItemRect(static_cast<int>(choice)));
  r.tap(item.x + item.w / 2, item.y + item.h / 2);
  CHECK(r.app.settings().sleepScreen == choice);
}

void test_sleep_screen_setting() {
  const Settings d = Settings::defaults();
  CHECK(d.sleepScreen == SleepScreen::Text);
  CHECK(std::string(sleepScreenName(SleepScreen::BookCover)) == "Book cover");
  // Format 16: the byte after the appearance, before the CRC.
  Settings s = d;
  s.sleepScreen = SleepScreen::BookCover;
  uint8_t b[kSettingsBytes];
  encodeSettings(s, b);
  CHECK(b[4] == 16 && b[kSettingsBytes - 5] == 2);
  Settings out = d;
  CHECK(decodeSettings(b, sizeof(b), out) && out == s);
  // Out of range: refused.
  {
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, b, sizeof(bad));
    bad[kSettingsBytes - 5] = kSleepScreenCount;
    fixCrc(bad, sizeof(bad));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
  }
  // A format 15 record (the same, without the byte) loads Text.
  {
    uint8_t v15[kSettingsBytes];
    encodeSettings(s, v15);
    v15[4] = 15;
    fixCrc(v15, kSettingsBytesV15);
    out = d;
    CHECK(decodeSettings(v15, kSettingsBytesV15, out));
    Settings want = s;
    want.sleepScreen = SleepScreen::Text;
    CHECK(out == want);
  }
  // settings.txt: the words Preferences shows.
  const std::string text = settingsText(s);
  CHECK(text.find("\nsleep-screen: Book cover\n") != std::string::npos);
  Settings back = d;
  CHECK(applySettingsText(text.data(), text.size(), back) && back.sleepScreen == SleepScreen::BookCover);
}

void test_sleep_screen_pictures() {
  // Chosen in Preferences > Display, on its own line under Appearance.
  {
    Rig r;
    chooseSleepScreen(r, SleepScreen::Pictures);
    CHECK(logged("ui: sleep_screen choice=pictures why=preferences") && r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
    renderBoth(r.app, r.t, "prefs-display-sleep-screen");
    const Point p = r.app.tapPoint(r.app.prefsControlAt(kEdgeCount + 1));
    r.tap(p.x, p.y);
    renderBoth(r.app, r.t, "prefs-display-sleep-screen-popup");
  }
  // Pictures: one of the six, the whole panel, never the same twice running.
  Settings s = testDefaults();
  s.sleepScreen = SleepScreen::Pictures;
  Rig r(s);
  std::set<std::string> seen;
  const picture::SleepPicture* last = nullptr;
  for (int i = 0; i < 12; ++i) {
    logLines.clear();
    r.app.sleep(r.t, 80);
    CHECK(r.app.sleepShows() == App::SleepShows::Picture);
    const picture::SleepPicture* p = r.app.sleepPicture();
    CHECK(p && p != last);
    last = p;
    seen.insert(p->key());
    char line[96];
    std::snprintf(line, sizeof(line), "ui: sleep_screen shows=picture choice=pictures why=chosen picture=%s", p->key());
    CHECK(logged(line));
    CHECK(sleepPixels(r.app, r.t) == pictureAlonePixels(*p));
    if (i == 0) renderBoth(r.app, r.t, "sleep-picture");
    r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  }
  CHECK(seen.size() >= 4);
  // The same in Dark, turned, and with a black border: the panel upright,
  // the picture alone on it.
  {
    Settings o = s;
    o.appearance = Appearance::Dark;
    o.border = Border{{8, 8, 8, 8}};
    o.orientation = Orientation::RightEdgeUp;
    Rig d(o);
    d.app.sleep(d.t, 80);
    CHECK(d.app.sleepPicture() && sleepPixels(d.app, d.t) == pictureAlonePixels(*d.app.sleepPicture()));
    // On the panel too: presented upright, not as the turned screen.
    {
      Screen sc;
      Surface up = sc.surface(RenderMode::Mono);
      d.app.sleepPicture()->draw(up);
      std::vector<uint8_t> want(static_cast<size_t>(kPanelW / 8) * kPanelH);
      presentMono(up, want.data(), kPanelW / 8);
      CHECK(sleepPanel(d.app, d.t) == want);
    }
    // No gray: the pictures are 1 bit, and so is a Gray4 build's.
    CHECK(d.app.sleepGrayCover() == nullptr);
    // After the wake, the screen it slept on, as it was drawn.
    d.app.wake(d.t += 1000, d.app.clockMs(d.t));
    Screen sc;
    Surface surf = sc.surface(RenderMode::Mono);
    CHECK(d.app.draw(surf, d.t).w > 0 && surf.orientation() == Orientation::RightEdgeUp);
  }
  // The battery's sleep says what to do in words, whatever the choice.
  {
    Rig low(s);
    low.app.sleep(low.t, 3, true);
    CHECK(low.app.sleepShows() == App::SleepShows::Text && low.app.sleepPicture() == nullptr);
    CHECK(logged("ui: sleep_screen shows=text choice=pictures why=low_battery"));
  }
  // A picture that cannot be drawn (its inflate gets no memory): the sleep
  // goes on, on the Text screen, said once in the log.
  {
    auto isStored = [](const picture::SleepPicture* p) {
      const std::string k = p ? p->key() : "";
      return k == "great-wave" || k == "sudden-shower" || k == "peacock-skirt";
    };
    Rig f(s);
    f.app.sleep(f.t, 80);
    for (int i = 0; i < 12 && !isStored(f.app.sleepPicture()); ++i) {
      f.app.wake(f.t += 1000, f.app.clockMs(f.t));
      f.app.sleep(f.t, 80);
    }
    const picture::SleepPicture* p = f.app.sleepPicture();
    CHECK(isStored(p) && f.app.sleepShows() == App::SleepShows::Picture);
    Rig plain;
    plain.t = f.t;
    plain.app.sleep(plain.t, 80);
    store::setBulkMemory(
        [](size_t n) -> void* { return n == static_cast<size_t>(picture::kPictureBytes) ? nullptr : std::malloc(n); },
        nullptr);
    logLines.clear();
    const std::vector<uint8_t> shown = sleepPixels(f.app, f.t);
    const std::vector<uint8_t> again = sleepPixels(f.app, f.t);
    store::setBulkMemory(nullptr, nullptr);
    char line[128];
    std::snprintf(line, sizeof(line),
                  "ui: sleep_screen shows=text choice=pictures why=picture_failed picture=%s result=no_memory",
                  p ? p->key() : "none");
    int said = 0;
    for (const std::string& l : logLines) said += l.find(line) != std::string::npos;
    CHECK(said == 1);
    CHECK(f.app.sleepShows() == App::SleepShows::Text && f.app.sleepPicture() == nullptr);
    CHECK(shown == sleepPixels(plain.app, plain.t) && again == shown);
    // The next sleep chooses again.
    f.app.wake(f.t += 1000, f.app.clockMs(f.t));
    f.app.sleep(f.t, 80);
    CHECK(f.app.sleepShows() == App::SleepShows::Picture);
  }
  // Text, the default: as it always was.
  {
    Rig t;
    t.app.sleep(t.t, 80);
    CHECK(t.app.sleepShows() == App::SleepShows::Text);
    CHECK(logged("ui: sleep_screen shows=text choice=text why=chosen"));
  }
}

void test_sleep_screen_book_cover() {
  ReaderCard rc;
  shelveWithCovers(rc);
  const uint32_t keeper = keyOfFile(rc, "lamp-keeper.epub"), garden = keyOfFile(rc, "garden.epub");
  const uint32_t tides = keyOfFile(rc, "tides.epub");
  const std::string sleepFile = coverFileName(keeper, kScreenW, kScreenH);
  Settings s = readersDesign();
  s.sleepScreen = SleepScreen::BookCover;
  {
    // No book opened yet: a picture.
    Rig r(s);
    r.app.setBooks(&rc.books);
    r.app.tick(r.t += 100);
    CHECK(r.app.sleepCoverBook() == 0);
    r.app.sleep(r.t, 80);
    CHECK(r.app.sleepShows() == App::SleepShows::Picture);
    CHECK(logged("ui: sleep_screen shows=picture choice=book_cover why=no_book"));
    r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  }
  Rig r(s);
  r.app.setBooks(&rc.books);
  bool found = false;
  r.app.devOpenApp("reader", r.t += 1000, found);
  tickCovers(r);
  int kk = -1;
  for (int k = 0; k < 4; ++k)
    if (r.app.readerBookAt(k) == keeper) kk = k;
  CHECK(kk >= 0);
  CHECK(tapBook(r, kk) == Refresh::Fast);
  // Handed to the cover's worker on the next tick, made there at the whole
  // screen's size and kept in the cache, and taken on the tick after;
  // nothing on the screen changes.
  char line[160];
  logLines.clear();
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  std::snprintf(line, sizeof(line), "ui: reader cover_job queued book=%08lx kind=sleep", static_cast<unsigned long>(keeper));
  CHECK(logged(line) && r.app.sleepCoverBook() == 0);
  r.app.coverWork().work();
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=made source=meta format=jpeg result=ok size=600x900",
                static_cast<unsigned long>(keeper));
  CHECK(logged(line) && logged(" gray=1 "));
  CHECK(r.app.sleepCoverBook() == keeper && coverFiles(rc).count(sleepFile));
  // Its 2-bit picture beside it, from the same read of the book.
  CHECK(coverFiles(rc).count(grayCoverFileName(keeper, kScreenW, kScreenH)));
  // Once: not made again.
  logLines.clear();
  r.app.tick(r.t += 100);
  CHECK(!logged("ui: sleep_cover "));
  // At the sleep, nothing is read from the card, which may not be there:
  // the cover is held.
  const uint32_t clock = rc.card.clock;
  rc.ready = false;
  r.app.sleep(r.t, 80);
  CHECK(rc.card.clock == clock);
  CHECK(r.app.sleepShows() == App::SleepShows::Cover && r.app.sleepCover());
  std::snprintf(line, sizeof(line), "ui: sleep_screen shows=cover choice=book_cover why=chosen book=%08lx",
                static_cast<unsigned long>(keeper));
  CHECK(logged(line));
  // The whole panel, the cover and nothing else: no border, no text band.
  {
    Screen sc;
    Surface want = sc.surface(RenderMode::Mono);
    want.clear(kWhite);
    picture::draw(want, *r.app.sleepCover(), 0, 0, false);
    CHECK(sleepPixels(r.app, r.t) == sc.px);
    // The lighthouse's dusk: the sky dark at the top, its sea at the foot.
    long top = 0, n = 0;
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < kScreenW; ++x, ++n) top += sc.px[static_cast<size_t>(y * kScreenW + x)] < 0x80;
    CHECK(top * 100 / n > 60);
  }
  // In 2 bits for the gray pass (the glue's) and a Gray4 build: the same
  // cover, with its two grays.
  {
    const picture::Bitmap* g = r.app.sleepGrayCover();
    CHECK(g && g->bits == 2 && g->w == kScreenW && g->h == kScreenH);
    Screen sc;
    Surface want = sc.surface(RenderMode::Gray4);
    want.clear(kWhite);
    picture::draw(want, *g, 0, 0, false);
    CHECK(sleepGrayPixels(r.app, r.t) == sc.px);
    long dark = 0, light = 0;
    for (const uint8_t t : sc.px) {
      dark += t == kDark;
      light += t == kLight;
    }
    CHECK(dark > 1000 && light > 1000);
    // Its planes, as FreeInk's absolute mode takes them: a pixel's two
    // bits are its level (black 00, dark 10, light 01, white 11).
    std::vector<uint8_t> base(static_cast<size_t>(kPanelW / 8) * kPanelH), lsb(base.size()), msb(base.size()),
        lsb2(base.size()), msb2(base.size());
    presentGray(want, base.data(), lsb.data(), msb.data(), kPanelW / 8);
    presentGray(want, nullptr, lsb2.data(), msb2.data(), kPanelW / 8);
    CHECK(lsb == lsb2 && msb == msb2);
    const Point np = screenToPanel(Orientation::Upright, 100, 40);
    const size_t i = static_cast<size_t>(np.y) * (kPanelW / 8) + np.x / 8;
    const int bit = 7 - (np.x & 7);
    const int level = (lsb[i] >> bit & 1) | (msb[i] >> bit & 1) << 1;
    const uint8_t q = quantize4(g->tone(100, 40));
    CHECK(level == (q == kBlack ? 0 : q == kDark ? 1 : q == kLight ? 2 : 3));
  }
  renderBoth(r.app, r.t, "sleep-book-cover");
  r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  rc.ready = true;
  // In Dark too: itself, not its negative.
  {
    Settings o = s;
    o.appearance = Appearance::Dark;
    Rig d(o);
    d.app.setBooks(&rc.books);
    d.app.devOpenApp("reader", d.t += 1000, found);
    tickCovers(d);
    // The same book on another App, as after a restart: its cover read
    // from the cache, not made again.
    for (int k = 0; k < 4; ++k)
      if (d.app.readerBookAt(k) == keeper) tapBook(d, k);
    logLines.clear();
    tickAndWork(d);
    if (d.app.sleepCoverBook() == keeper) {
      std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=cached", static_cast<unsigned long>(keeper));
      CHECK(logged(line) && logged(" gray=1 "));
      d.app.sleep(d.t, 80);
      CHECK(d.app.sleepShows() == App::SleepShows::Cover);
      CHECK(d.app.sleepGrayCover() != nullptr);
      Screen sc;
      Surface want = sc.surface(RenderMode::Mono);
      want.clear(kWhite);
      picture::draw(want, *d.app.sleepCover(), 0, 0, false);
      CHECK(sleepPixels(d.app, d.t) == sc.px);
    } else {
      CHECK(!"the book last open's cover read from the cache after a restart");
    }
  }
  // A cache with the 1-bit cover alone (as kept before the gray pass): both
  // made again, from one read of the book.
  {
    rc.card.files.erase("/pxos/cache/covers/" + grayCoverFileName(keeper, kScreenW, kScreenH));
    Rig e(s);
    e.app.setBooks(&rc.books);
    e.app.devOpenApp("reader", e.t += 1000, found);
    tickCovers(e);
    for (int k = 0; k < 4; ++k)
      if (e.app.readerBookAt(k) == keeper) tapBook(e, k);
    logLines.clear();
    tickAndWork(e);
    std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=made", static_cast<unsigned long>(keeper));
    CHECK(logged(line) && logged(" gray=1 "));
    CHECK(coverFiles(rc).count(grayCoverFileName(keeper, kScreenW, kScreenH)));
  }
  // Another book opened: its cover in place of the last; one with none
  // falls back to a picture.
  // Back to the library by the Reader's menu.
  readerMenu(r);
  tapMenu(r, 0);
  CHECK(r.at("screen=reader:library"));
  for (int k = 0; k < 4; ++k)
    if (r.app.readerBookAt(k) == garden) tapBook(r, k);
  logLines.clear();
  tickAndWork(r);
  std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=none", static_cast<unsigned long>(garden));
  CHECK(logged(line));
  CHECK(r.app.sleepCoverBook() == 0);
  r.app.sleep(r.t, 80);
  CHECK(r.app.sleepShows() == App::SleepShows::Picture);
  CHECK(logged("ui: sleep_screen shows=picture choice=book_cover why=no_cover"));
  r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  // A PNG cover, cover-image's.
  readerMenu(r);
  tapMenu(r, 0);
  for (int k = 0; k < 4; ++k)
    if (r.app.readerBookAt(k) == tides) tapBook(r, k);
  tickAndWork(r);
  CHECK(r.app.sleepCoverBook() == tides);
  // Text chosen: the cover is let go.
  r.key(Key::BottomButton);
  chooseSleepScreen(r, SleepScreen::Text);
  CHECK(r.app.sleepCoverBook() == 0);
  CHECK(rc.card.outsideCalls == 0);
}

}  // namespace
