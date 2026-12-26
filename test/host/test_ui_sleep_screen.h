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
  // Made on the next tick, at the whole screen's size, and kept in the
  // cache; nothing on the screen changes.
  logLines.clear();
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  char line[160];
  std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=made source=meta format=jpeg result=ok size=600x900",
                static_cast<unsigned long>(keeper));
  CHECK(logged(line));
  CHECK(r.app.sleepCoverBook() == keeper && coverFiles(rc).count(sleepFile));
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
    for (int i = 0; i < 4; ++i) d.app.tick(d.t += 100);
    // The same book on another App, as after a restart: its cover read
    // from the cache, not made again.
    for (int k = 0; k < 4; ++k)
      if (d.app.readerBookAt(k) == keeper) tapBook(d, k);
    logLines.clear();
    d.app.tick(d.t += 100);
    if (d.app.sleepCoverBook() == keeper) {
      std::snprintf(line, sizeof(line), "ui: sleep_cover book=%08lx is=cached", static_cast<unsigned long>(keeper));
      CHECK(logged(line));
      d.app.sleep(d.t, 80);
      CHECK(d.app.sleepShows() == App::SleepShows::Cover);
      Screen sc;
      Surface want = sc.surface(RenderMode::Mono);
      want.clear(kWhite);
      picture::draw(want, *d.app.sleepCover(), 0, 0, false);
      CHECK(sleepPixels(d.app, d.t) == sc.px);
    } else {
      CHECK(!"the book last open's cover read from the cache after a restart");
    }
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
  r.app.tick(r.t += 100);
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
  r.app.tick(r.t += 100);
  CHECK(r.app.sleepCoverBook() == tides);
  // Text chosen: the cover is let go.
  r.key(Key::BottomButton);
  chooseSleepScreen(r, SleepScreen::Text);
  CHECK(r.app.sleepCoverBook() == 0);
  CHECK(rc.card.outsideCalls == 0);
}

}  // namespace
