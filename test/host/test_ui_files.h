// Files (app_files.cpp, docs/files.md): the card's folders to look at, on a
// model card whose files and folders are made up here. What it shows, where
// a tap goes, the cards that cannot be read, the folders that are too much;
// that the card is never changed, and that no name on it is ever logged or
// kept. Included by test_ui.cpp.
#pragma once

#include <mutex>

#include "../../src/ui/files.h"

namespace {

constexpr uint16_t fatDate(int y, int m, int d) { return static_cast<uint16_t>((y - 1980) << 9 | m << 5 | d); }
constexpr uint16_t fatTime(int h, int m) { return static_cast<uint16_t>(h << 11 | m << 5); }

// A slot with a model card in it, as the App sees it.
struct FilesSlot : Storage {
  struct Looker : CardFiles {
    FilesSlot& slot;
    explicit Looker(FilesSlot& s) : CardFiles(s.fake, s.lock), slot(s) {}
    CardAt at() const override {
      return slot.isEjected                ? CardAt::Out
             : slot.checking               ? CardAt::Checking
             : slot.slot.status().mounted ? CardAt::In
                                           : CardAt::Out;
    }
    void look() override {
      ++slot.looks;
      slot.checking = true;
    }
    bool mounted() override { return slot.slot.status().mounted; }
  };
  fake_card::FakeCard fake;
  storage::Card slot{fake, collect};
  std::mutex lock;
  Looker files{*this};
  bool isEjected = false, checking = false;
  int looks = 0;

  explicit FilesSlot(fake_card::Mode m = fake_card::Mode::Fat32) : fake(m) { slot.check(); }
  // The check asked for, done.
  void checked() {
    slot.check();
    checking = false;
  }
  const storage::CardStatus& card() const override { return slot.status(); }
  const storage::CardTest& lastCardTest() const override { return slot.lastTest(); }
  bool internalSpace(size_t&, size_t&) const override { return false; }
  void testCard() override {}
  bool ejected() const override { return isEjected; }

  void folder(const std::string& path, bool hidden = false) { fake.owner[path] = {true, 0, 0, 0, hidden}; }
  void file(const std::string& path, uint32_t bytes, uint16_t date = 0, uint16_t time = 0, bool hidden = false) {
    fake.owner[path] = {false, bytes, date, time, hidden};
  }
  // Nothing on the card was made, written, renamed or removed, no file was
  // opened, and no other call went outside the project's folder.
  bool untouched() const {
    return fake.writeOps == 0 && fake.fileWrites == 0 && fake.outsideCalls == 0 && fake.folderRenames == 0 &&
           fake.readAtCalls == 0 && fake.files.empty() && fake.folders.empty();
  }
  // The mockups' card.
  void stock() {
    for (const char* f : {"/Letters", "/Photos", "/pxos/books", "/Recipes"}) folder(f);
    file("/floor plan.bmp", 418 * 1024, fatDate(2026, 11, 20), fatTime(8, 5));
    file("/packing list.txt", 2 * 1024, fatDate(2026, 12, 2), fatTime(14, 5));
    file("/paint colors.txt", 1400, fatDate(2026, 12, 3), fatTime(0, 30));
    file("/The long way round, part one.mp3", 8600000, fatDate(2026, 10, 1), fatTime(12, 0));
    file("/trail map.pdf", 1680000);
    file("/pxos/books/A Garden Year.epub", 310 * 1024);
    file("/pxos/books/Notes on Tides.epub", 1160000);
    file("/pxos/books/The Complete and Unabridged Account of a Lighthouse.epub", 2520000);
    file("/pxos/books/The Keeper's Year.epub", 96 * 1024, fatDate(2026, 12, 4), fatTime(9, 12));
    folder("/.Trashes");
    folder("/System Volume Information", true);
    file("/._packing list.txt", 4096);
    file("/desktop.ini", 70, 0, 0, true);
  }
};

struct FilesRig : MemoRig {
  FilesSlot& slot;
  explicit FilesRig(FilesSlot& st, const Settings& s = testDefaults()) : MemoRig(s, nullptr, &st), slot(st) {
    app.setFiles(&st.files);
  }
  Refresh open() {
    const bool t2 = turned(app.orientation());
    const Point p = screenToPortrait(app.orientation(),
                                     (t2 ? kTurnedAppX(AppId::Files) : kAppX(AppId::Files)) +
                                         (app.orientation() == Orientation::RightEdgeDown ? 80 : 0),
                                     t2 ? kTurnedAppY(AppId::Files) : kAppY(AppId::Files));
    tap(p.x, p.y);
    return after();
  }
  Refresh tick(uint32_t ms = 100) { return app.tick(t += ms); }
  // The list's row `k` on its page, in the area's coordinates.
  static Rect row(int k) {
    const LineLayout l = lay();
    return {60, l.titleH() + l.line + l.px(21) + 2 + l.px(9) + k * l.rowH(), 100, l.rowH()};
  }
  int rows(int bottom = 720) const {
    const LineLayout l = lay();
    return (bottom - l.line - l.px(21) - 2 - row(0).y) / l.rowH();
  }
  Refresh tapFile(int k) {
    const Point p = app.tapPoint(row(k));
    return tap(p.x, p.y);
  }
  Refresh menu(const char* item) {
    tap(kBarMenu, kBarY);
    logLines.push_back(std::string("wanted ") + item);
    return tapMenu(*this, 0);
  }
  std::string path() const { return app.filesFolderShown(); }
  std::vector<uint8_t> pixels(RenderMode mode = RenderMode::Mono) {
    Screen sc;
    Surface s = sc.surface(mode);
    app.draw(s, t);
    return sc.px;
  }
};

bool sameRows(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int top, int bottom) {
  return std::equal(a.begin() + top * kScreenW, a.begin() + bottom * kScreenW, b.begin() + top * kScreenW);
}

}  // namespace

// --- The words ------------------------------------------------------------------

void test_files_words() {
  CHECK(fileSizeText(0) == "0 bytes" && fileSizeText(1) == "1 byte" && fileSizeText(1023) == "1023 bytes");
  CHECK(fileSizeText(1024) == "1 KB" && fileSizeText(96 * 1024) == "96 KB" && fileSizeText(1048575) == "1023 KB");
  CHECK(fileSizeText(1048576) == "1.0 MB" && fileSizeText(8600000) == "8.2 MB" && fileSizeText(1073741823) == "1023.9 MB");
  CHECK(fileSizeText(1073741824) == "1.0 GB" && fileSizeText(0xFFFFFFFFu) == "3.9 GB");

  constexpr TimeFormat k12 = TimeFormat::TwelveHour, k24 = TimeFormat::TwentyFourHour;
  CHECK(fileDateText(fatDate(2026, 12, 4), fatTime(9, 12), k12) == "4 Dec 2026, 9:12 am");
  CHECK(fileDateText(fatDate(2026, 12, 2), fatTime(14, 5), k12) == "2 Dec 2026, 2:05 pm");
  CHECK(fileDateText(fatDate(2107, 1, 31), fatTime(0, 0), k12) == "31 Jan 2107, 12:00 am");
  // On the 24-hour clock.
  CHECK(fileDateText(fatDate(2026, 12, 2), fatTime(14, 5), k24) == "2 Dec 2026, 14:05");
  CHECK(fileDateText(fatDate(2107, 1, 31), fatTime(0, 0), k24) == "31 Jan 2107, 0:00");
  // None; what something with no clock writes; and no such day.
  CHECK(fileDateText(0, 0, k12).empty() && fileDateText(fatDate(1980, 1, 1), fatTime(0, 7), k12).empty());
  CHECK(fileDateText(fatDate(2026, 13, 1), 0, k12).empty() && fileDateText(fatDate(2026, 0, 1), 0, k12).empty());
  CHECK(fileDateText(fatDate(2026, 1, 0), 0, k12).empty() && fileDateText(fatDate(2026, 1, 1), 0xFFFF, k12).empty());

  CHECK(folderInside("/", "Letters") == "/Letters" && folderInside("/Letters", "2026") == "/Letters/2026");
  CHECK(folderAbove("/Letters/2026") == "/Letters" && folderAbove("/Letters") == "/" && folderAbove("/") == "/");
  CHECK(folderNameOf("/Letters/2026") == "2026" && folderNameOf("/").empty());
  CHECK(folderDepth("/") == 0 && folderDepth("/Letters") == 1 && folderDepth("/Letters/2026") == 2);

  CHECK(fileNameOrder("apple", "Banana") < 0 && fileNameOrder("apple", "Apple") == 0 && fileNameOrder("b", "a") > 0);
  CHECK(fileNameOrder("apple", "apples") < 0 && fileNameOrder("École", "école") == 0 && fileNameOrder("", "a") < 0);

  CHECK(fileIsText("packing list.TXT") && fileIsText("a.epub") && !fileIsText("a.bmp") && !fileIsText("txt") &&
        !fileIsText("a.") && !fileIsText(""));

  for (const FontFamily fam : {FontFamily::Classic, FontFamily::Thin, FontFamily::Compact, FontFamily::Block}) {
    const Font& f = *fonts::family(fam).standard;
    const std::string name = "The Complete and Unabridged Account of a Lighthouse.epub";
    CHECK(fitFileName(f, name, 2000) == name);
    for (const int w : {100, 160, 240, 400}) {
      const std::string cut = fitFileName(f, name, w);
      CHECK(Surface::textWidth(f, cut.c_str()) <= w);
      CHECK(w < 240 || (cut.find("…use.epub") != std::string::npos && cut.rfind("The", 0) == 0));
    }
    // Characters of more than a byte are cut whole.
    std::string accents;
    for (int i = 0; i < 120; ++i) accents += "é";
    for (int w = 100; w < 140; ++w) {
      const std::string cut = fitFileName(f, accents, w);
      for (size_t i = 0; i < cut.size(); ++i)
        CHECK(static_cast<unsigned char>(cut[i]) != 0xC3 || static_cast<unsigned char>(cut[i + 1]) == 0xA9);
      CHECK(Surface::textWidth(f, cut.c_str()) <= w);
    }
    const std::string path = "/Photos/From the old phone/Holidays/Summer at the lake";
    CHECK(fitFolderPath(f, "/", 400) == "/" && fitFolderPath(f, path, 2000) == path);
    const std::string cut = fitFolderPath(f, path, 440);
    CHECK(Surface::textWidth(f, cut.c_str()) <= 440);
    CHECK(cut == "…/Holidays/Summer at the lake" || cut == "…/Summer at the lake" ||
          cut == "…/From the old phone/Holidays/Summer at the lake");
    CHECK(Surface::textWidth(f, fitFolderPath(f, "/" + name, 200).c_str()) <= 200);
  }

  using storage::cardFolderPath;
  CHECK(cardFolderPath("/") && cardFolderPath("/Letters") && cardFolderPath("/Letters/A..B/...x"));
  CHECK(!cardFolderPath(nullptr) && !cardFolderPath("") && !cardFolderPath("Letters") && !cardFolderPath("//"));
  CHECK(!cardFolderPath("/Letters/") && !cardFolderPath("/a//b") && !cardFolderPath("/.") && !cardFolderPath("/a/..") &&
        !cardFolderPath("/../a") && !cardFolderPath("/1:/a") && !cardFolderPath("/a\\..\\b"));
  CHECK(cardFolderPath(("/" + std::string(storage::kMaxFolderPath - 1, 'a')).c_str()));
  CHECK(!cardFolderPath(("/" + std::string(storage::kMaxFolderPath, 'a')).c_str()));
}

// --- Looking round --------------------------------------------------------------

void test_files_folders() {
  FilesSlot st;
  st.stock();
  FilesRig r(st);
  CHECK(r.open() == Refresh::Fast);
  CHECK(r.at("screen=files:depth0 page=1/") && r.path() == "/");
  // Folders, then files, A to Z; the five hidden ones are not there.
  CHECK(logged("ui: files list entries=9 folders=4 hidden=4 depth=0 more=0 ms=5 ok=1 why=launcher"));
  renderBoth(r.app, r.t, "files-root");
  const std::vector<uint8_t> root = r.pixels();

  // pxos, the third: a folder in it, and ".." before that.
  CHECK(r.tapFile(2) == Refresh::Fast && r.path() == "/pxos");
  CHECK(logged("ui: files list entries=1 folders=1 hidden=0 depth=1 more=0 ms=5 ok=1 why=open"));
  CHECK(r.tapFile(1) == Refresh::Fast && r.path() == "/pxos/books" && r.at("screen=files:depth2 page=1/1"));
  renderBoth(r.app, r.t, "files-folder");
  // The title, the rules and the foot are where they were, to the pixel.
  const std::vector<uint8_t> folder = r.pixels();
  const LineLayout l = lay();
  const int rule = l.titleH() + l.line + l.px(21), foot = 720 - l.line - l.px(21) - 2;
  CHECK(sameRows(root, folder, 0, l.titleH()) && sameRows(root, folder, rule, rule + 2 + l.px(9)) &&
        sameRows(root, folder, foot, 720) && !sameRows(root, folder, l.titleH(), rule));
  CHECK(folder[static_cast<size_t>(rule) * kScreenW] == kBlack && folder[static_cast<size_t>(foot) * kScreenW] == kBlack);
  // The foot's text is in the middle: as much white on either side of it,
  // give or take its letters' own.
  int left = kScreenW, right = 0;
  for (int y = foot + 2; y < 720; ++y)
    for (int x = 0; x < kScreenW; ++x)
      if (folder[static_cast<size_t>(y) * kScreenW + x] == kBlack) left = std::min(left, x), right = std::max(right, x);
  CHECK(left < right && std::abs(left - (kScreenW - 1 - right)) <= 4);

  // A file: what it is, and Done.
  CHECK(r.tapFile(4) == Refresh::Fast && r.at("screen=files:depth2 page=1/1 overlay=file_details"));
  renderBoth(r.app, r.t, "files-details");
  CHECK(r.tap(240, 120) == Refresh::None && r.at("screen=files:depth2 page=1/1 overlay=file_details"));
  CHECK(tapButton(r, 0) == Refresh::Fast && r.at("screen=files:depth2 page=1/1 overlay=none"));
  CHECK(logged("ui: close overlay=file_details why=done"));
  CHECK(r.pixels() == folder);

  // Up, twice; then there is no up.
  CHECK(r.tapFile(0) == Refresh::Fast && r.path() == "/pxos" && logged(" depth=1 more=0 ms=5 ok=1 why=up"));
  CHECK(r.tapFile(0) == Refresh::Fast && r.path() == "/");
  CHECK(r.pixels() == root);
  CHECK(r.tapFile(4) == Refresh::Fast && r.at("screen=files:depth0 page=1/") && over(r, "file_details"));
  renderBoth(r.app, r.t, "files-details-root");
  tapButton(r, 0);
  // On the path, on the foot, and beside the rows: nothing.
  CHECK(r.tap(200, l.titleH() + 10) == Refresh::None &&
        r.tap(474, 400) == Refresh::None && r.tap(200, 715) == Refresh::None);

  // Home and back: the folder it was left in.
  r.tapFile(1);
  CHECK(r.path() == "/Photos");
  renderBoth(r.app, r.t, "files-empty");
  CHECK(r.key(Key::BottomButton) == Refresh::Full && r.at("screen=launcher"));
  CHECK(r.open() == Refresh::Fast && r.path() == "/Photos");
  // One gone since, with the one it was in: the root.
  r.key(Key::BottomButton);
  st.fake.owner.erase("/Photos");
  CHECK(r.open() == Refresh::Fast && r.path() == "/");
  // A deep sleep: the root.
  r.tapFile(0);
  CHECK(r.path() == "/Letters");
  r.app.sleep(r.t, 80);
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 22);
  FilesRig woken(st);
  st.checking = true;
  woken.app.restore(rs, woken.t, rs.clockMs);
  CHECK(woken.at("screen=files:card") && woken.path().empty());
  renderBoth(woken.app, woken.t, "files-checking");
  CHECK(woken.tick() == Refresh::None && woken.tapFile(1) == Refresh::None);
  st.checked();
  CHECK(woken.tick() == Refresh::Fast && woken.path() == "/");
  CHECK(st.untouched());
}

void test_files_pages() {
  FilesSlot st;
  const std::string deep = "/Photos/From the old phone/Holidays/Summer at the lake";
  st.folder(deep);
  for (const char* f : {"Aunt May", "The lake", "Winter"}) st.folder(deep + "/" + f);
  for (int i = 1; i < 30; ++i) {
    char n[32];
    std::snprintf(n, sizeof(n), "/IMG_%04d.JPG", 1200 + i);
    st.file(deep + n, static_cast<uint32_t>((20 + i * 7 % 30) * 104858));
  }
  FilesRig r(st);
  r.open();
  CHECK(r.tapFile(0) == Refresh::Fast);
  for (int i = 0; i < 3; ++i) CHECK(r.tapFile(1) == Refresh::Fast);
  CHECK(r.path() == deep);
  renderBoth(r.app, r.t, "files-long");
  const int per = r.rows(), pages = (33 + per - 1) / per;
  const auto onPage = [&](int p) {
    return r.at(("screen=files:depth4 page=" + std::to_string(p) + "/" + std::to_string(pages)).c_str());
  };
  CHECK(onPage(1) && r.tap(kBarUp, kBarY) == Refresh::None);
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast && onPage(2));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast && onPage(1));
  CHECK(r.key(Key::RightButton) == Refresh::Fast && onPage(2));
  // The scroll bar's arrows, between the rules.
  const LineLayout l = lay();
  const int top = l.titleH() + l.line + l.px(21) + 2, bottom = 720 - l.line - l.px(21) - 2;
  CHECK(r.tap(466, top + 14) == Refresh::Fast && onPage(1));
  CHECK(r.tap(466, bottom - 14) == Refresh::Fast && onPage(2));
  while (!onPage(pages)) CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "files-long-last-page");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);

  // Coming up, the page has the folder it came up from.
  FilesSlot many;
  for (int i = 0; i < 40; ++i) many.folder("/Folder " + std::string(1, static_cast<char>('A' + i / 26)) + static_cast<char>('a' + i % 26));
  FilesRig m(many);
  m.open();
  m.tap(kBarDown, kBarY);
  m.tap(kBarDown, kBarY);
  const std::string third = m.where();
  CHECK(m.at("screen=files:depth0 page=3/"));
  CHECK(m.tapFile(1) == Refresh::Fast && m.at("screen=files:depth1 page=1/1"));
  CHECK(m.tapFile(0) == Refresh::Fast && m.where() == third);
  // The keyboard makes the pages shorter, and the first row stays in view.
  m.tap(kBarKeyboard, kBarY);
  CHECK(m.where().find(" kb=") != std::string::npos);
  renderBoth(m.app, m.t, "files-keyboard");
  const int row = 2 * m.rows(), above = std::max(1, m.rows(456));
  CHECK(m.where().find(" page=" + std::to_string(row / above + 1) + "/") != std::string::npos);
  m.tap(kBarKeyboard, kBarY);
  // Turned too.
  Settings rotates = testDefaults();
  rotates.buttons[static_cast<int>(Control::LeftButton)] = ButtonAction::Rotation;
  FilesRig t(many, rotates);
  t.open();
  t.tap(kBarDown, kBarY);
  t.tap(kBarDown, kBarY);
  CHECK(t.key(Key::LeftButton) == Refresh::Full && turned(t.app.orientation()));
  CHECK(t.where().find(" page=" + std::to_string(row / t.rows(480) + 1) + "/") != std::string::npos);
  CHECK(st.untouched() && many.untouched());
}

void test_files_hidden() {
  FilesSlot st;
  st.stock();
  FilesRig r(st);
  r.open();
  const std::string settings = r.app.settingsFileText();
  const std::vector<uint8_t> without = r.pixels();
  r.tap(kBarMenu, kBarY);
  renderBoth(r.app, r.t, "files-menu");
  CHECK(tapMenu(r, 0) != Refresh::None && logged("ui: menu item=\"Show Hidden Files\""));
  CHECK(logged("ui: files show_hidden=1") && logged("ui: files list entries=13 folders=6 hidden=0 depth=0 "));
  CHECK(!logged("unhandled") && r.at("screen=files:depth0 page=1/") && r.pixels() != without);
  renderBoth(r.app, r.t, "files-hidden");
  // Every folder after, too, and until a restart.
  r.key(Key::BottomButton);
  logLines.clear();
  r.open();
  CHECK(logged("ui: files list entries=13 folders=6 hidden=0 depth=0 "));
  r.tap(kBarMenu, kBarY);
  renderBoth(r.app, r.t, "files-menu-hide");
  tapMenu(r, 0);
  CHECK(logged("ui: menu item=\"Hide Hidden Files\"") && logged("ui: files show_hidden=0") && r.pixels() == without);
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  // Nothing of it is kept.
  CHECK(r.app.settingsFileText() == settings && !r.app.takeSettingsChanged() && r.app.takeAppPrefsChanged() == 0);
  logLines.clear();
  FilesRig again(st);
  again.open();
  CHECK(logged("ui: files list entries=9 folders=4 hidden=4 depth=0 "));
  // A folder of nothing else is empty, and then is not.
  st.folder("/Letters/.Spare");
  again.tapFile(0);
  CHECK(logged("ui: files list entries=0 folders=0 hidden=1 depth=1 "));
  again.tap(kBarMenu, kBarY);
  tapMenu(again, 0);
  CHECK(logged("ui: files list entries=1 folders=1 hidden=0 depth=1 "));
  CHECK(st.untouched());
}

void test_files_turned() {
  for (const Orientation o : {Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    const std::string held = o == Orientation::RightEdgeUp ? "files-turned" : "files-turned-down";
    FilesSlot st;
    st.stock();
    for (int i = 0; i < 20; ++i) st.file("/Recipes/Soup " + std::string(1, static_cast<char>('a' + i)) + ".txt", 900);
    FilesRig r(st, heldAs(o));
    r.open();
    CHECK(r.at("screen=files:depth0") && r.path() == "/");
    r.tapFile(2);
    r.tapFile(1);
    CHECK(r.path() == "/pxos/books");
    renderBoth(r.app, r.t, held.c_str());
    r.tapFile(3);
    CHECK(over(r, "file_details"));
    renderBoth(r.app, r.t, (held + "-details").c_str());
    tapButton(r, 0);
    CHECK(over(r, "none"));
    r.tapFile(0);
    r.tapFile(0);
    CHECK(r.path() == "/" && r.tapFile(3) == Refresh::Fast && r.path() == "/Recipes");
    CHECK(st.untouched());
  }
  // Within the black border, and in gray with it.
  FilesSlot st;
  st.stock();
  FilesRig b(st, withBorder());
  const Point p = {kAppX(AppId::Files), kAppY(AppId::Files)};
  b.tap(p.x, p.y);
  b.after();
  CHECK(b.at("screen=files:depth0"));
  renderBoth(b.app, b.t, "files-border");
}

void test_files_navigator() {
  FilesSlot st;
  st.stock();
  FilesRig r(st, navigatorAs());
  r.open();
  // Go or a move focuses the first row; moves go up and down the rows.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1");
  CHECK(nav(r, NavMove::Down) == Refresh::Fast && nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "3");
  renderBoth(r.app, r.t, "files-focus");
  // Go opens it, as a tap does; Go on ".." goes up; Esc lets go.
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && r.path() == "/pxos" && focusOf(r).empty());
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1" && nav(r, NavMove::Go) == Refresh::Fast && r.path() == "/");
  nav(r, NavMove::Down);
  CHECK(focusOf(r) == "1" && tapNavSlot(r, 2) == Refresh::Fast && focusOf(r).empty() && r.path() == "/");
  // Nothing focused, Esc does nothing: it is not the way up.
  r.tapFile(2);
  CHECK(tapNavSlot(r, 2) == Refresh::None && r.path() == "/pxos");
  r.tapFile(0);
  // On past a page's end, the next page.
  for (int i = 0; i < 30; ++i) st.file("/Zinnia " + std::to_string(10 + i), 5);
  r.key(Key::BottomButton);
  r.open();
  nav(r, NavMove::Go);
  for (int i = 1; i < 39; ++i) nav(r, NavMove::Down);
  CHECK(focusOf(r) == "39" && nav(r, NavMove::Down) == Refresh::None);
  CHECK(nav(r, NavMove::Go) == Refresh::Fast && over(r, "file_details"));
  CHECK(nav(r, NavMove::Go) == Refresh::None && logged("ui: nav ignored why=dialog"));
  // No folder, no focus.
  FilesSlot none(fake_card::Mode::None);
  FilesRig n(none, navigatorAs());
  n.open();
  CHECK(nav(n, NavMove::Go) == Refresh::None && focusOf(n).empty());
}

// --- A card that cannot be read -------------------------------------------------

void test_files_cards() {
  const std::pair<fake_card::Mode, const char*> kModes[] = {
      {fake_card::Mode::None, "no_card"},
      {fake_card::Mode::ExFat, "exfat_unsupported"},
      {fake_card::Mode::ReadFail, "read_failed"},
      {fake_card::Mode::Blank, "no_filesystem"},
  };
  for (const auto& [mode, reason] : kModes) {
    FilesSlot st(mode);
    FilesRig r(st);
    logLines.clear();
    CHECK(r.open() == Refresh::Fast && r.at("screen=files:card page=1/1 overlay=none"));
    CHECK(logged((std::string("ui: files card=") + reason).c_str()) && st.looks == 1);
    renderBoth(r.app, r.t, (std::string("files-") + reason).c_str());
    CHECK(r.tapFile(0) == Refresh::None && r.tap(kBarDown, kBarY) == Refresh::None);
    // Looked for again now and then, and nothing moves meanwhile.
    CHECK(r.tick() == Refresh::None);
    st.checked();
    CHECK(r.tick() == Refresh::None && st.looks == 1 && r.tick(6000) == Refresh::None && st.looks == 2);
    // One that can be read: its root.
    st.fake.mode = fake_card::Mode::Fat32;
    st.stock();
    st.checked();
    CHECK(r.tick() == Refresh::Fast && r.path() == "/" && logged(" depth=0 more=0 ms=5 ok=1 why=card"));
    CHECK(r.tick(9000) == Refresh::None && st.looks == 2 && st.untouched());
  }
  // Ejected: nothing is looked for.
  {
    FilesSlot st;
    st.isEjected = true;
    FilesRig r(st);
    r.open();
    CHECK(r.at("screen=files:card") && logged("ui: files card=ejected") && st.looks == 0);
    renderBoth(r.app, r.t, "files-ejected");
    CHECK(r.tick(60000) == Refresh::None && st.looks == 0);
    st.isEjected = false;
    CHECK(r.tick() == Refresh::Fast && r.path() == "/");
  }
  // No word of a card at all.
  {
    Rig r;
    r.tap(kAppX(AppId::Files), kAppY(AppId::Files));
    r.after();
    CHECK(r.at("screen=files:card") && logged("ui: files card=no_card"));
  }
  // Taken out: the next folder finds out, and it is the root after.
  {
    FilesSlot st;
    st.stock();
    FilesRig r(st);
    r.open();
    r.tapFile(2);
    st.fake.pullOut();
    CHECK(r.tapFile(1) == Refresh::None && logged("ui: files list ok=0 again=1") && st.looks == 1);
    CHECK(r.path() == "/pxos" && r.tick() == Refresh::None);
    st.checked();
    CHECK(r.tick() == Refresh::Fast && r.at("screen=files:card") && logged("ui: files card=no_card"));
    st.fake.putBack();
    st.checked();
    CHECK(r.tick() == Refresh::Fast && r.path() == "/");
  }
  // Taken out part way through a folder.
  {
    FilesSlot st;
    st.stock();
    FilesRig r(st);
    r.open();
    st.fake.pullReadAt = 2;
    for (const char* f : {"/Recipes/Soup.txt", "/Recipes/Bread.txt", "/Recipes/Pie.txt"}) st.file(f, 10);
    CHECK(r.tapFile(3) == Refresh::None && r.path() == "/");
    st.checked();
    CHECK(r.tick() == Refresh::Fast && r.at("screen=files:card"));
  }
  // A folder that does not read, on a card that does: said once, and up is
  // still there.
  {
    FilesSlot st;
    st.stock();
    FilesRig r(st);
    r.open();
    st.fake.failReadAt = 1;
    st.file("/Letters/Dear.txt", 10);
    CHECK(r.tapFile(0) == Refresh::None);
    st.checked();
    CHECK(r.tick() == Refresh::Fast && r.path() == "/Letters" && logged(" depth=1 more=0 ms=5 ok=0 why=open"));
    renderBoth(r.app, r.t, "files-unread");
    CHECK(st.looks == 1 && r.tick(9000) == Refresh::None && st.looks == 1);
    st.fake.failReadAt = 0;
    CHECK(r.tapFile(0) == Refresh::Fast && r.path() == "/");
  }
  // A folder that went.
  {
    FilesSlot st;
    st.stock();
    FilesRig r(st);
    r.open();
    st.fake.owner.erase("/Letters");
    CHECK(r.tapFile(0) == Refresh::Fast && r.path() == "/Letters" && logged(" ok=0 why=open"));
    renderBoth(r.app, r.t, "files-gone");
    CHECK(r.tapFile(1) == Refresh::None && r.tapFile(0) == Refresh::Fast && r.path() == "/");
  }
  // A light sleep: the folder as it was, redrawn only if it changed.
  {
    FilesSlot st;
    st.stock();
    FilesRig r(st);
    r.open();
    r.tapFile(3);
    const auto sleep = [&] {
      r.app.sleep(r.t, 80);
      st.checking = true;
      r.app.wake(r.t, r.app.clockMs(r.t));
      CHECK(r.path() == "/Recipes" && r.tick() == Refresh::None);
      st.checked();
    };
    sleep();
    CHECK(r.tick() == Refresh::None && r.path() == "/Recipes");
    st.file("/Recipes/Bread.txt", 10);
    sleep();
    CHECK(r.tick() == Refresh::Fast && r.path() == "/Recipes");
    // Another card, with no such folder.
    st.fake.owner.clear();
    sleep();
    CHECK(r.tick() == Refresh::Fast && r.path() == "/");
    // Asleep over Details.
    st.file("/Map.pdf", 10);
    r.key(Key::BottomButton);
    r.open();
    r.tapFile(0);
    r.app.sleep(r.t, 80);
    st.checking = true;
    r.app.wake(r.t, r.app.clockMs(r.t));
    CHECK(r.at("screen=files:depth0 page=1/1 overlay=none"));
    st.fake.owner.clear();
    st.checked();
    CHECK(r.tick() == Refresh::Fast && st.untouched());
  }
  // Space that is not known is left out, and the list is where it was.
  {
    FilesSlot st(fake_card::Mode::SlowFat);
    st.stock();
    FilesRig r(st);
    r.open();
    CHECK(r.path() == "/" && st.card().sizeBytes == 0);
    renderBoth(r.app, r.t, "files-no-space");
  }
}

// --- Too much -------------------------------------------------------------------

void test_files_too_much() {
  // Five thousand files: the first two thousand, and it says so.
  {
    FilesSlot st;
    st.folder("/Photos");
    for (int i = 0; i < 5000; ++i) st.file("/Photos/IMG_" + std::to_string(10000 + i) + ".JPG", 2000000);
    FilesRig r(st);
    r.open();
    CHECK(r.tapFile(0) == Refresh::Fast);
    CHECK(logged("ui: files list entries=2000 folders=0 hidden=0 depth=1 more=1 ms=5 ok=1 why=open"));
    renderBoth(r.app, r.t, "files-too-many");
    r.tap(kBarDown, kBarY);
    CHECK(r.at("screen=files:depth1 page=2/"));
  }
  // A card so slow that it is given a second.
  {
    FilesSlot st;
    for (int i = 0; i < 50; ++i) st.file("/Note " + std::to_string(i), 5);
    st.fake.msPerEntry = 100;
    FilesRig r(st);
    r.open();
    CHECK(logged("ui: files list entries=9 folders=0 hidden=0 depth=0 more=1 ms=1005 ok=1"));
  }
  // Long names, more of them than their room: 255 characters of two bytes.
  {
    FilesSlot st;
    std::string name;
    for (int i = 0; i < 250; ++i) name += "é";
    for (int i = 0; i < 1000; ++i) st.file("/" + std::to_string(10000 + i) + name, 5);
    FilesRig r(st);
    r.open();
    CHECK(logged("ui: files list entries=518 ") && logged(" more=1 "));
    renderBoth(r.app, r.t, "files-long-names");
    r.tapFile(0);
    renderBoth(r.app, r.t, "files-long-name-details");
    CHECK(r.at("screen=files:depth0 page=1/") && over(r, "file_details"));
  }
  // Folders in folders, to the longest path there is.
  {
    FilesSlot st;
    std::string path;
    for (int i = 0; i < 400; ++i) path += "/abc";
    st.folder(path);
    FilesRig r(st);
    r.open();
    r.tapFile(0);
    for (int i = 0; i < 300; ++i) r.tapFile(1);
    CHECK(r.path().size() == storage::kMaxFolderPath + 4 && logged("depth=257 more=0 ms=5 ok=0 why=open"));
    renderBoth(r.app, r.t, "files-deep");
    for (int i = 0; i < 257; ++i) CHECK(r.tapFile(0) == Refresh::Fast);
    CHECK(r.path() == "/" && st.untouched());
  }
  // Details of the longest name are in the area, and whole: upright,
  // turned, and over the keyboard.
  for (const char* letters : {"abcdefghijklmno pqrst", "WM", "é"}) {
    std::string name;
    while (name.size() + std::strlen(letters) <= 250) name += letters;
    for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
      for (const bool keyboard : {false, true}) {
        FilesSlot st;
        const std::string deep = "/Photos from the old phone, before it broke/Holidays in the mountains/Summer at the lake";
        st.file(deep + "/" + name, 5, fatDate(2026, 12, 4), fatTime(9, 12));
        FilesRig r(st, heldAs(o));
        r.open();
        r.tapFile(0);
        r.tapFile(1);
        r.tapFile(1);
        if (keyboard) {
          const Point p = o == Orientation::Upright ? Point{kBarKeyboard, kBarY} : screenToPortrait(o, 760, 336);
          r.tap(p.x, p.y);
        }
        CHECK(r.tapFile(1) == Refresh::Fast && over(r, "file_details"));
        const Rect done = r.app.overlayButtonAt(0);
        const int bottom = o == Orientation::Upright ? 720 : 480;
        CHECK(done.y > lay().titleH() && done.bottom() <= bottom);
        if (letters[0] == 'a' && keyboard) renderBoth(r.app, r.t, turned(o) ? "files-details-strip" : "files-details-keyboard");
        if (letters[0] == 'a' && !keyboard) renderBoth(r.app, r.t, turned(o) ? "files-details-long-turned" : "files-details-long");
        CHECK(tapButton(r, 0) != Refresh::None && over(r, "none"));
      }
    }
  }
  // Its lines are the name, every letter.
  for (const FontFamily fam : {FontFamily::Classic, FontFamily::Thin, FontFamily::Compact, FontFamily::Block}) {
    const fonts::Family& f = fonts::family(fam);
    std::string name;
    while (name.size() < 250) name += "a long name with a dot. ";
    const FileWords says = {{"Name:", name}, {"Folder:", "/Photos/Holidays/Summer at the lake"}, {"Size:", "1 KB"}};
    for (const int most : {600, 400, 260}) {
      const FileDetails d = layoutFileDetails(says, *f.standard, *f.bold, fonts::lineLayout(fam), 430, most);
      std::string all;
      for (const std::string& line : d.rows[0].lines) all += line;
      CHECK(d.whole && all == name && d.height <= most);
    }
    const FileDetails d = layoutFileDetails(says, *f.standard, *f.bold, fonts::lineLayout(fam), 430, 120);
    CHECK(!d.whole && d.height <= 120);
  }
}

// --- The owner's names ----------------------------------------------------------

// Everything Files does, in a folder of names that could be nothing else's,
// and none of them is anywhere but on the screen.
void test_files_names_stay() {
  const char* const kNames[] = {"Quixotic", "Zephyrine", "Balderdash", "Wobbegong", "Flummery", "Xanthic", "Kerfuffle"};
  FilesSlot st;
  st.folder("/Quixotic");
  st.folder("/Quixotic/Zephyrine");
  st.file("/Quixotic/Balderdash.txt", 512, fatDate(2026, 12, 4), fatTime(9, 12));
  st.file("/Quixotic/Zephyrine/Wobbegong.epub", 70000);
  st.file("/.Flummery", 9);
  st.folder("/Xanthic", true);
  st.file("/Kerfuffle.jpg", 3000000);
  std::vector<std::string> kept;
  const auto keep = [&](const FilesRig& r) {
    char where[160];
    r.app.describe(where, sizeof(where));
    kept.push_back(where);
    kept.push_back(r.app.settingsFileText());
    for (int a = 0; a < r.app.appPrefs().apps(); ++a) {
      std::vector<uint8_t> bytes;
      r.app.appPrefs().encode(a, bytes);
      kept.emplace_back(bytes.begin(), bytes.end());
    }
    const ResumeState s = r.app.resumeState(r.t);
    kept.push_back(std::to_string(s.memoId) + " " + std::to_string(s.memoPage) + " " + std::to_string(s.placeholder));
  };
  for (const bool navigator : {false, true}) {
    FilesRig r(st, navigator ? navigatorAs() : testDefaults());
    kept.insert(kept.end(), logLines.begin(), logLines.end());
    const auto after = [&] {
      keep(r);
      r.pixels();
    };
    r.open();
    after();
    r.tapFile(0);  // Quixotic
    after();
    r.tapFile(2);  // Balderdash
    after();
    tapButton(r, 0);
    r.tapFile(1);  // Zephyrine
    after();
    if (navigator) {
      nav(r, NavMove::Go);
      nav(r, NavMove::Down);
      after();
      nav(r, NavMove::Go);
      tapButton(r, 0);
    }
    r.tap(kBarMenu, kBarY);
    tapMenu(r, 0);
    after();
    bool found = false;
    r.app.devHome(r.t += 10);
    r.app.devOpenApp("files", r.t += 10, found);
    CHECK(found && r.path() == "/Quixotic/Zephyrine");
    after();
    r.app.sleep(r.t, 80);
    after();
    r.app.wake(r.t, r.app.clockMs(r.t));
    r.tick();
    r.tapFile(1);
    r.app.sleep(r.t, 80);
    r.app.wake(r.t, r.app.clockMs(r.t));
    st.fake.owner.erase("/Quixotic/Zephyrine/Wobbegong.epub");
    st.fake.owner.erase("/Quixotic/Zephyrine");
    r.tapFile(0);
    r.tick();
    after();
    r.tapFile(0);
    st.fake.failReadAt = 1;
    r.tapFile(0);
    r.tick();
    st.checked();
    r.tick();
    after();
    st.fake.failReadAt = 0;
    st.fake.pullOut();
    r.tapFile(0);
    st.checked();
    r.tick();
    after();
    r.key(Key::BottomButton);
    after();
    st.fake.putBack();
    st.checked();
    st.folder("/Quixotic/Zephyrine");
    st.file("/Quixotic/Zephyrine/Wobbegong.epub", 70000);
    kept.insert(kept.end(), logLines.begin(), logLines.end());
  }
  CHECK(logged("ui: files list entries=") && kept.size() > 100);
  const auto has = [](const std::string& s, const std::string& word) {
    const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
    return std::search(s.begin(), s.end(), word.begin(), word.end(), same) != s.end();
  };
  for (const std::string& k : kept)
    for (const char* n : kNames) {
      CHECK(!has(k, std::string(n).substr(0, 5)));
      if (has(k, std::string(n).substr(0, 5))) std::fprintf(stderr, "  %s in: %s\n", n, k.c_str());
    }
  CHECK(st.untouched());
}

void test_files() {
  test_files_words();
  test_files_folders();
  test_files_pages();
  test_files_hidden();
  test_files_turned();
  test_files_navigator();
  test_files_cards();
  test_files_too_much();
  test_files_names_stay();
}
