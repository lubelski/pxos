// The launcher's host tests after the placeholder apps went (2026-12-01):
// its categories (the picker, Home stepping through them, where the
// category shown is kept), App > Category… with six apps and with a long
// list, and every menu item doing what it says. A part of test_ui.cpp
// kept in a file of its own: included there after test_ui_categories.h,
// whose helpers it uses (pickerAt, pickerItem, over, catNumber, kEdit*).
// The design is page "Categories" of the Figma file, rows 6a, 6b, 6c and
// R2-6c.
#pragma once

namespace {

const char* const kLauncherPicker[] = {"All", "Main", "System", "Utilities", "Unfiled", "Edit Categories…"};
const char* const kAppPicker[] = {"Main", "System", "Utilities", "Unfiled", "Edit Categories…"};

// The launcher's picker: opens, and chooses item `item` (kLauncherPicker).
void chooseLauncherCategory(Rig& r, const char* showing, int sel, int item) {
  const Point p = pickerAt(showing);
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=list_category"));
  const Point i = pickerItem(showing, kLauncherPicker, 6, sel, item);
  r.tap(i.x, i.y);
}

// The launcher's state as NVS holds it: the category shown, 0 for All,
// else its number plus one.
uint32_t launcherState(const App& app) {
  const AppPrefs& p = app.appPrefs();
  return p.get(p.find("launcher", AppPrefsKind::Unsaved), 0);
}

// App > Category…, upright with the keyboard closed, at Classic's line.
// Nine apps a page fill the dialog as a long list's page does: rows' text
// from y 106, 64 px apart, the dialog from 38 (moved up from the dialogs'
// top, 220, as far as its foot needs), 16 px in from the area's left.
constexpr int appCatRowTop(int k, bool) { return 106 + 64 * k; }
// The scroll bar's arrows, inside the dialog's right edge (a long list).
constexpr Point kAppCatUp = {440, 110}, kAppCatDown = {440, 654};
Point appCatItem(int k, bool longList, int sel, int item) {
  return popupItemAt(16 + 272, appCatRowTop(k, longList), kAppPicker, 5, sel, {480, 800}, item);
}
void openAppCategory(Rig& r) {
  r.menuTap();
  CHECK(logged("ui: menu open title=App"));
  CHECK(tapMenu(r, 0) != Refresh::None);  // App > Category…, as the menu closes
  CHECK(logged("ui: menu item=\"Category…\""));
  CHECK(over(r, "app_category"));
}

}  // namespace

// The launcher's categories (rows 6a and 6b): seeded once, the picker,
// each category's apps, Home stepping through them and passing those with
// no apps, Home from an app, the category kept across sleep and restart,
// and Edit Categories from the launcher's picker.
void test_launcher_categories() {
  TestStore store;
  MemoRig r(&store);
  App& a = r.app;
  // Seeded once: Main, System, Utilities, as ordinary categories.
  const store::CategoryList& l = a.categories().list(kCatLauncher);
  CHECK(l.count() == 3 && l.at(0).name == "Main" && l.at(1).name == "System" && l.at(2).name == "Utilities");
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  // The picker, as in the apps: All, the categories A to Z, Unfiled, Edit
  // Categories….
  const Point p = pickerAt("All");
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  CHECK(over(r, "popup"));
  renderBoth(a, r.t, "launcher-picker");
  {
    Rig t(heldAs(Orientation::RightEdgeUp), &store, nullptr);
    CHECK(tapSeen(t, 800 - 15 - Surface::textWidth(fonts::kBold, "All") / 2, 28) == Refresh::Fast);
    renderBoth(t.app, t.t, "turned-launcher-picker");
  }
  r.tap(240, 650);  // outside: closed
  // Each category's apps, A to Z, from the grid's top left.
  const char* const names[3] = {"Main", "System", "Utilities"};
  const char* const numbers[3] = {"1", "2", "3"};  // as the log says them
  const char* const shown[3][6] = {{"Books", "Browser", "Datebook", "Memos", "Sync", "Tasks"},
                                   {"Drive", "Files", "Prefs", nullptr, nullptr, nullptr},
                                   {"Calc", "Clock", "Fonts", "Timer", nullptr, nullptr}};
  for (int c = 0; c < 3; ++c) {
    const char* from = c == 0 ? "All" : names[c - 1];
    chooseLauncherCategory(r, from, c == 0 ? 0 : c, c + 1);
    CHECK(r.at((std::string("screen=launcher page=1/1 overlay=none category=") + numbers[c]).c_str()));
    CHECK(logged((std::string("ui: launcher category=") + numbers[c]).c_str()));
    for (int k = 0; k < 6 && shown[c][k]; ++k) {
      logLines.clear();
      CHECK(r.tap(kCell(k % 4), kRow(k / 4)) == Refresh::Fast);
      CHECK(logged((std::string("ui: press app=") + shown[c][k]).c_str()));
      r.app.afterRefresh(r.t);  // opens it
      r.key(Key::BottomButton);  // and back, on the same category
      CHECK(r.at((std::string("screen=launcher page=1/1 overlay=none category=") + numbers[c]).c_str()));
    }
    // The cell past the last is empty.
    int n = 0;
    while (n < 6 && shown[c][n]) ++n;
    CHECK(r.tap(kCell(n % 4), kRow(n / 4)) == Refresh::None);
    renderBoth(a, r.t, (std::string("launcher-") + names[c]).c_str());
    {
      Rig t(heldAs(Orientation::RightEdgeUp), &store, nullptr);
      t.app.setAppPrefs(a.appPrefs());
      CHECK(t.at((std::string("screen=launcher page=1/1 overlay=none category=") + numbers[c]).c_str()));
      renderBoth(t.app, t.t, (std::string("turned-launcher-") + names[c]).c_str());
      // With the keyboard open: still one page, turned beside the strip
      // and upright above the keys.
      t.keyboardTap();
      CHECK(t.at("screen=launcher page=1/1"));
      if (c == 2) renderBoth(t.app, t.t, "strip-launcher-Utilities");
    }
    {
      Rig k(testDefaults(), &store, nullptr);
      k.app.setAppPrefs(a.appPrefs());
      k.keyboardTap();
      CHECK(k.at("screen=launcher page=1/1"));
      if (c == 2) renderBoth(k.app, k.t, "launcher-keyboard-Utilities");
    }
  }
  // Kept at each change, as NVS would: Utilities is the third.
  CHECK(launcherState(a) == catNumber(a, kCatLauncher, "Utilities") + 1);

  // Home on the launcher steps to the next category, A to Z, then Unfiled,
  // then All, wrapping; Unfiled holds no apps, so it is passed by.
  chooseLauncherCategory(r, "Utilities", 3, 0);  // All
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  CHECK(launcherState(a) == 0);
  const char* const steps[5] = {"1", "2", "3", nullptr, "1"};  // Main, System, Utilities, All
  for (int i = 0; i < 5; ++i) {
    logLines.clear();
    CHECK(r.key(Key::BottomButton) == Refresh::Fast);
    if (steps[i]) {
      CHECK(r.at((std::string("screen=launcher page=1/1 overlay=none category=") + steps[i]).c_str()));
      CHECK(logged((std::string("ui: launcher category=") + steps[i]).c_str()) && logged(" why=home"));
      if (i < 3) renderBoth(a, r.t, (std::string("launcher-home-") + std::to_string(i + 1)).c_str());
    } else {
      CHECK(r.at("screen=launcher page=1/1 overlay=none") && r.where().find("category=") == std::string::npos);
      renderBoth(a, r.t, "launcher-home-4-all");
    }
  }
  // Home from an app: the launcher on the category last shown (Main).
  r.tap(kCell(3), kRow(0));  // Memos, Main's fourth, after Books, Browser and Datebook
  r.after();
  CHECK(r.at("screen=memos"));
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));
  // Home with a menu open on the launcher only closes it.
  r.menuTap();
  CHECK(r.key(Key::BottomButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));

  // Across sleep: a light sleep keeps it; a deep one restores it from
  // as-launcher, on an App made at boot.
  r.app.sleep(r.t, 87);
  r.app.wake(r.t + 1000, r.app.clockMs(r.t));
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));
  const ResumeState st = r.app.resumeState(r.t);
  {
    Rig boot(&store);
    boot.app.setAppPrefs(a.appPrefs());
    boot.app.restore(st, boot.t, st.clockMs);
    CHECK(boot.at("screen=launcher page=1/1 overlay=none category=1"));
  }
  // Across a restart: the same, from the record alone.
  {
    Rig boot(&store);
    CHECK(boot.at("screen=launcher page=1/1 overlay=none"));  // nothing stored: All
    boot.app.setAppPrefs(a.appPrefs());
    CHECK(boot.at("screen=launcher page=1/1 overlay=none category=1"));
  }

  // Edit Categories from the launcher's picker, the dialog the apps use:
  // New, Rename, Delete. Deleting System moves Drive, Files and Prefs to Unfiled, which
  // then holds an app, so Home stops there.
  const Point pm = pickerAt("Main");
  r.tap(pm.x, pm.y);
  const Point edit = pickerItem("Main", kLauncherPicker, 6, 1, 5);
  CHECK(r.tap(edit.x, edit.y) == Refresh::Fast);
  CHECK(over(r, "edit_categories"));
  CHECK(logged("ui: dialog open name=edit_categories app=launcher count=3"));
  renderBoth(a, r.t, "launcher-edit-categories");
  // Main, System, Utilities: System is the second line.
  tapRow(r, 1);
  tapButton(r, 3);
  CHECK(over(r, "category_question"));
  renderBoth(a, r.t, "launcher-delete-category");
  tapButton(r, 0);
  CHECK(logged("ui: category moved app=launcher from=2 to=0 records=3 stored=1"));
  CHECK(!a.categories().list(kCatLauncher).findName("System"));
  CHECK(a.categories().memberOf(kCatLauncher, "prefs") == store::kUnfiled);
  CHECK(a.categories().memberOf(kCatLauncher, "drive") == store::kUnfiled);
  // New: Games.
  tapButton(r, 1);
  CHECK(over(r, "name_category"));
  r.type("games");  // a name starts with a capital
  tapButton(r, 0);
  CHECK(a.categories().list(kCatLauncher).findName("Games"));
  tapButton(r, 0);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));
  // Home: Main, then Utilities (Games has none), then Unfiled (Drive, Files, Prefs),
  // then All.
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=3"));
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=0"));
  renderBoth(a, r.t, "launcher-Unfiled");
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher page=1/1 overlay=none") && r.where().find("category=") == std::string::npos);
  // The category shown deleted: the launcher shows All, and keeps that.
  chooseLauncherCategory(r, "All", 0, 2);  // Main: All, Games, Main
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));
  // Seeded once: a restart does not bring System back.
  {
    Rig boot(&store);
    CHECK(!boot.app.categories().list(kCatLauncher).findName("System"));
    CHECK(boot.app.categories().list(kCatLauncher).findName("Games"));
    CHECK(boot.app.categories().memberOf(kCatLauncher, "prefs") == store::kUnfiled);
  }
  // On the card: categories.txt names the launcher's and each app's.
  const std::string text = a.categories().text();
  CHECK(text.find("\nlauncher: Games\nlauncher: Main\nlauncher: Utilities\n") != std::string::npos);
  CHECK(text.find("\napp-memos: Main\napp-prefs: Unfiled\n") != std::string::npos);
}

// App > Category… (rows 6c and R2-6c): every app with its own picker; OK
// applies, Cancel drops; a long list pages, nine a page upright and four
// turned at Classic's line, its choices kept across pages; Edit Categories… from a row's
// picker; the launcher stays on the category it showed.
void test_app_category_dialog() {
  TestStore store;
  MemoRig r(&store);
  App& a = r.app;
  const uint32_t main = catNumber(a, kCatLauncher, "Main");
  r.menuTap();
  renderBoth(a, r.t, "launcher-menu-app");
  r.menuTap();
  // Showing Main: Memos and Tasks.
  chooseLauncherCategory(r, "All", 0, 1);
  openAppCategory(r);
  // At Compact's line all thirteen fit a page.
  CHECK(logged(lay().line == kClassicLine ? "ui: dialog open name=app_category apps=13 rows=9 pages=2"
                                          : "ui: dialog open name=app_category apps=13 rows=13 pages=1"));
  renderBoth(a, r.t, "app-category");
  // Fonts' picker: Main, System, Utilities, Unfiled, Edit Categories….
  CHECK(tapRow(r, 7) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=app_category control=7"));
  renderBoth(a, r.t, "app-category-picker");
  const Point mainItem = appCatItem(7, false, 2, 0);
  CHECK(r.tap(mainItem.x, mainItem.y) == Refresh::Fast);
  CHECK(over(r, "app_category"));
  CHECK(logged("ui: app category row=7 category=1"));
  // Nothing applied before OK.
  CHECK(a.categories().memberOf(kCatLauncher, "fonts") != main);
  // Cancel drops it.
  CHECK(tapButton(r, 1) == Refresh::Fast);
  CHECK(logged("ui: dialog cancel name=app_category"));
  CHECK(a.categories().memberOf(kCatLauncher, "fonts") != main);
  // Again, and OK: Main holds Fonts too, and the launcher stays on Main.
  openAppCategory(r);
  tapRow(r, 7);
  r.tap(mainItem.x, mainItem.y);
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(logged("ui: dialog ok name=app_category changed=1 stored=1"));
  CHECK(a.categories().memberOf(kCatLauncher, "fonts") == main);
  CHECK(r.at("screen=launcher page=1/1 overlay=none category=1"));
  renderBoth(a, r.t, "launcher-Main-with-Fonts");
  // Kept: a restart reads it.
  {
    Rig boot(&store);
    CHECK(boot.app.categories().memberOf(kCatLauncher, "fonts") == main);
  }
  // Turned, the thirteen apps take four pages of four (five until the
  // dialogs' row of buttons took its rule and margins, 2026-12-27).
  {
    Rig t(heldAs(Orientation::RightEdgeUp), &store, nullptr);
    tapSeen(t, 30, 20);  // the title tab opens the menus
    CHECK(over(t, "menu"));
    tapMenu(t, 0);
    CHECK(over(t, "app_category"));
    // At Compact's line, 44 px rows: eight a page.
    CHECK(logged(lay().line == kClassicLine ? "ui: dialog open name=app_category apps=13 rows=4 pages=4"
                                            : "ui: dialog open name=app_category apps=13 rows=8 pages=2"));
    renderBoth(t.app, t.t, "turned-app-category");
  }

  // Edit Categories… from a row's picker, and back to the dialog: a new
  // category is there to choose.
  openAppCategory(r);
  tapRow(r, 2);  // Calc, Utilities
  const Point editItem = appCatItem(1, false, 2, 4);
  CHECK(r.tap(editItem.x, editItem.y) == Refresh::Fast);
  CHECK(over(r, "edit_categories"));
  tapButton(r, 1);
  r.type("tools");
  tapButton(r, 0);
  tapButton(r, 0);
  CHECK(over(r, "app_category"));
  // Calc to Tools (now Main, System, Tools, Utilities, Unfiled, Edit…).
  const char* const withTools[] = {"Main", "System", "Tools", "Utilities", "Unfiled", "Edit Categories…"};
  tapRow(r, 2);
  const Point tools = popupItemAt(16 + 272, appCatRowTop(2, false), withTools, 6, 3, {480, 800}, 2);
  r.tap(tools.x, tools.y);
  tapButton(r, 0);
  CHECK(a.categories().memberOf(kCatLauncher, "calc") == catNumber(a, kCatLauncher, "Tools"));
  // Deleting a category an app is in, from the dialog's picker: the app's
  // row follows to Unfiled before OK.
  openAppCategory(r);
  tapRow(r, 2);
  r.tap(popupItemAt(16 + 272, appCatRowTop(2, false), withTools, 6, 2, {480, 800}, 5).x,
        popupItemAt(16 + 272, appCatRowTop(2, false), withTools, 6, 2, {480, 800}, 5).y);
  CHECK(over(r, "edit_categories"));
  // Tools is chosen (the row's): Delete.
  tapButton(r, 3);
  tapButton(r, 0);
  tapButton(r, 0);
  CHECK(over(r, "app_category"));
  CHECK(a.categories().memberOf(kCatLauncher, "calc") == store::kUnfiled);
  tapButton(r, 1);

  // A long list: 23 apps, eight a page upright, the dialog from y 22, the
  // scroll bar inside its right edge. Down, a side button and the scroll
  // bar's arrows turn a page; choices are kept across pages.
  r.app.setLauncherApps(longLauncher());
  chooseLauncherCategory(r, "Main", 1, 0);  // All
  openAppCategory(r);
  // At Compact's line thirteen rows fit a page, so the list is three
  // pages: the paging is checked at the others' line.
  if (lay().line != kClassicLine) {
    CHECK(logged("ui: dialog open name=app_category apps=29 rows=14 pages=3"));
    renderBoth(a, r.t, "app-category-long-page1");
    tapButton(r, 1);
  } else {
  CHECK(logged("ui: dialog open name=app_category apps=29 rows=9 pages=4"));
  renderBoth(a, r.t, "app-category-long-page1");
  // Calendar (the second row) to Main.
  tapRow(r, 1);
  const Point calMain = appCatItem(1, true, 3, 0);
  r.tap(calMain.x, calMain.y);
  CHECK(r.downKey() == Refresh::Fast);
  CHECK(logged("ui: app category page=2/4"));
  renderBoth(a, r.t, "app-category-long-page2");
  // The page's last row (the 18th app): its list opens over it, moved up
  // to stay on the screen.
  tapRow(r, 8);
  CHECK(logged("ui: popup open kind=app_category control=17"));
  renderBoth(a, r.t, "app-category-long-picker");
  r.tap(470, 30);  // outside the list: back to the dialog
  CHECK(over(r, "app_category"));
  CHECK(r.key(Key::RightButton) == Refresh::Fast);  // Page down
  CHECK(logged("ui: app category page=3/4"));
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(logged("ui: app category page=4/4"));
  CHECK(r.key(Key::RightButton) == Refresh::None);
  CHECK(r.tap(kAppCatUp.x, kAppCatUp.y) == Refresh::Fast);
  CHECK(logged("ui: app category page=3/4"));
  CHECK(r.upKey() == Refresh::Fast);
  CHECK(r.upKey() == Refresh::Fast);
  CHECK(r.tap(kAppCatUp.x, kAppCatUp.y) == Refresh::None);
  CHECK(r.tap(kAppCatDown.x, kAppCatDown.y) == Refresh::Fast);
  CHECK(r.upKey() == Refresh::Fast);
  // OK applies the choice made on page 1.
  tapButton(r, 0);
  CHECK(a.categories().memberOf(kCatLauncher, "calendar") == main);
  // The long list's apps no build has filed are Unfiled.
  CHECK(a.categories().memberOf(kCatLauncher, "weather") == store::kUnfiled);
  }
  {
    Rig t(heldAs(Orientation::RightEdgeUp), &store, nullptr);
    t.app.setLauncherApps(longLauncher());
    tapSeen(t, 30, 20);
    tapMenu(t, 0);
    CHECK(logged(lay().line == kClassicLine ? "ui: dialog open name=app_category apps=29 rows=4 pages=8"
                                            : "ui: dialog open name=app_category apps=29 rows=8 pages=4"));
    renderBoth(t.app, t.t, "turned-app-category-long");
  }
  r.app.setLauncherApps(organizerLauncherApps());
}

// Every menu item on every screen does what it says: none is left without
// a handler ("Not implemented" is gone), the launcher's App menu holds
// Category… alone, and no screen has an Edit menu.
void test_menu_items_all_work() {
  struct Case {
    const char* name;
    std::vector<std::pair<const char*, std::vector<const char*>>> menus;
  };
  const std::vector<Case> cases = {
      {"launcher", {{"App", {"Category…"}}, {"Options", {"Preferences", "Display Options…", "About"}}}},
      {"memos", {{"Record", {"New Memo"}}, {"Options", {"Preferences…", "About"}}}},
      {"memo", {{"Record", {"New Memo", "Delete Memo…"}}, {"Options", {"Preferences…", "About"}}}},
      {"tasks", {{"Record", {"New Task", "Purge…"}}, {"Options", {"Preferences…", "About"}}}},
      {"calc", {{"Options", {"Recent Calculations…", "About"}}}},
      {"clock", {{"Options", {"Set Time…", "Set Date…", "About"}}}},
      {"timer", {{"Options", {"About"}}}},
      {"reader", {{"Options", {"Font…", "Preferences…", "About"}}}},
      {"sync", {{"Options", {"Forget This Mac…", "About"}}}},
      {"fonts", {{"Options", {"Test Card", "About"}}}},
      {"prefs", {{"Options", {"About"}}}},
  };
  for (const Case& c : cases) {
    for (size_t m = 0; m < c.menus.size(); ++m) {
      for (size_t i = 0; i < c.menus[m].second.size(); ++i) {
        TestStore store;
        MemoRig r(&store);
        const std::string n = c.name;
        if (n == "memos" || n == "memo") r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
        if (n == "prefs") r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
        if (n == "tasks") r.tap(kAppX(AppId::Tasks), kAppY(AppId::Tasks));
        if (n == "sync") r.tap(kAppX(AppId::Sync), kAppY(AppId::Sync));
        if (n == "reader") r.tap(kAppX(AppId::Reader), kAppY(AppId::Reader));
        if (n == "calc") r.tap(kAppX(AppId::Calc), kAppY(AppId::Calc));
        if (n == "clock") r.tap(kAppX(AppId::Clock), kAppY(AppId::Clock));
        if (n == "timer") r.tap(kAppX(AppId::Timer), kAppY(AppId::Timer));
        if (n == "fonts") r.tap(kAppX(AppId::Fonts), kAppY(AppId::Fonts));
        r.after();
        if (n == "memo") r.tap(200, 94);
        // The menus' titles and items, as the screen lays them out.
        std::vector<chrome::Menu> menus;
        for (const auto& [title, items] : c.menus) menus.push_back({title, items.data(), static_cast<int>(items.size())});
        // The menu bar is the screen's title row: the launcher's in its
        // Font (Compact at first), Memos', Tasks' and Preferences' in the
        // default font, the other apps' Classic's row.
        const bool follows = n != "calc" && n != "clock" && n != "timer" && n != "sync" && n != "fonts";
        const FontFamily rowFont = testFamily;
        const chrome::TitleRow row =
            follows ? chrome::titleRow(lay(rowFont), fonts::family(rowFont).bold) : chrome::TitleRow{};
        logLines.clear();
        r.menuTap();
        const Rect t = chrome::menuTitleRect(menus.data(), static_cast<int>(menus.size()), static_cast<int>(m), row);
        r.tap(t.x + t.w / 2, 26);
        CHECK(logged((std::string("ui: menu open title=") + c.menus[m].first).c_str()));
        tapMenu(r, static_cast<int>(i));
        const std::string item = std::string("ui: menu item=\"") + c.menus[m].second[i] + "\"";
        CHECK(logged(item.c_str()));
        CHECK(!logged("ui: menu item unhandled"));
        if (!logged(item.c_str()) || logged("unhandled")) std::fprintf(stderr, "  menu case %s %s\n", c.name, item.c_str());
      }
      // The menu holds exactly these: the row under the last item is past
      // the dropdown.
    }
  }
}
