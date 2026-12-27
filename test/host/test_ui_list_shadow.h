// The border and the stippled shadow of option lists and menus
// (docs/layout.md#lists-and-menus): where they fall, that they stay on the
// area and leave nothing behind, and renders of them over busy screens.

void test_list_shadow() {
  struct Case {
    const char* name;
    int screen, panel;             // the sleep record's
    int memo;                      // opens the list's memo in this row first, unless -1
    int menu;                      // the title's first or second menu, or 0, a picker's list
    int control;                   // Preferences' control tapped, else -1, the title's picker
    int rule;                      // the item a rule is drawn above, or 0
  };
  constexpr int kAction = 100;  // the Side Buttons page's bottom button, for its list of actions
  static const Case kCases[] = {
      {"memos-categories", 1, 0, -1, 0, -1, 4}, {"memos-menu", 1, 0, -1, 1, -1, 0},
      {"memo-menu", 1, 0, 0, 1, -1, 0},         {"memo-categories", 1, 0, 2, 0, -1, 0},
      // Preferences' panels as the sleep record holds them, their number
      // plus 9: Storage, Date and Time, Power, Black Border, Side Buttons.
      {"memo-options", 1, 0, 2, 2, -1, 0},      {"prefs-panels", 3, 15, -1, 0, -1, 0},
      {"prefs-date-time-menu", 3, 13, -1, 1, -1, 0}, {"prefs-auto-sleep", 3, 14, -1, 0, 0, 0},
      {"prefs-black-border", 3, 19, -1, 0, 3, 0}, {"prefs-buttons-actions", 3, 17, -1, 0, kAction, 0},
      {"launcher-options", 0, 0, -1, 2, -1, 0},
  };
  int leftmost = 480;
  for (const int border : {0, 12}) {
    for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
      for (const Case& c : kCases) {
        if (c.control == kAction && o != Orientation::Upright) continue;  // on the panel's second page
        TestStore store;
        Settings set = heldAs(o);
        set.border = Border::all(border);
        Rig r(set, &store, nullptr);
        FakeWifi w;
        r.app.setWifi(&w);
        ResumeState at;
        at.screen = static_cast<uint8_t>(c.screen);
        at.prefsPanel = static_cast<uint8_t>(c.panel);
        at.clockMs = kDefaultClockSeconds * 1000;
        r.app.restore(at, r.t, at.clockMs);
        // The area on the screen as held.
        const Point origin = r.app.screenPoint({0, 0, 0, 0});
        const bool upright = o == Orientation::Upright;
        const int areaW = (upright ? 480 - 2 * border : 800 - border), areaH = (upright ? 800 - border : 480 - 2 * border);
        const auto tapArea = [&](int x, int y) { return tapSeen(r, origin.x + x, origin.y + y); };
        if (c.memo >= 0) tapArea(areaW / 3, lay().listTop() + c.memo * lay().rowH() + 20);
        if (c.control >= 0 && c.control != kAction) {
          for (int k = 0; k < 6; ++k) {
            const Rect q = r.app.prefsControlAt(c.control);
            if (q.y >= lay().titleH() && q.bottom() <= actionBarTop(false, areaH)) break;
            tapArea(areaW - 14, actionBarTop(false, areaH) - 14);  // the scroll bar's Down, over the action bar
          }
        }
        // Drawn as main.cpp does, each draw over the last on one surface.
        Screen sc;
        Surface s = sc.surface(RenderMode::Mono);
        r.app.draw(s, r.t, true);
        const auto pixels = [&] {
          std::vector<uint8_t> px;
          for (int y = 0; y < s.height(); ++y)
            for (int x = 0; x < s.width(); ++x) px.push_back(s.at(x, y) >= 0x80 ? kWhite : kBlack);
          return px;
        };
        const std::vector<uint8_t> before = pixels();
        Screen grayScreen;
        Surface gray = grayScreen.surface(RenderMode::Gray4);
        r.app.draw(gray, r.t, true);
        const std::vector<uint8_t> grayBefore = grayScreen.px;
        if (c.menu) {
          tapArea(60, 20);
          if (c.menu == 2) tapArea(lay().px(230), 20);
        } else if (c.control == kAction) {
          tapControl(r, Control::RightButton);
        } else if (c.control >= 0) {
          const Point q = r.app.tapPoint(r.app.prefsControlAt(c.control));
          r.tap(q.x, q.y);
        } else {
          tapArea(areaW - 60, 20);
        }
        const Rect box = r.app.openListRect();
        CHECK(box.w > 0);
        if (box.w == 0) {
          std::printf("  no list: %s %s\n", c.name, r.where().c_str());
          continue;
        }
        const std::string held = upright ? "" : o == Orientation::RightEdgeUp ? "turned-" : "turned-down-";
        if (border == 0 && o != Orientation::RightEdgeDown) renderBoth(r.app, r.t, ("list-" + held + c.name).c_str());
        r.app.draw(s, r.t, true);
        const std::vector<uint8_t> open = pixels();
        if (border == 0 && upright && c.memo >= 0) {
          // The shadow's corner over the memo's text, enlarged.
          constexpr int kW = 72, kH = 48, kZ = 8;
          Sheet corner(kW * kZ, kH * kZ);
          corner.blitZoom(s, box.right() - kW + 20, box.bottom() - kH + 20, kW, kH, 0, 0, kZ);
          CHECK(corner.writeTo(std::string("list-") + c.name + "-corner-8x", RenderMode::Mono));
        }
        if (border == 0 && upright && c.screen == 0) {
          // The shadow's right side over the launcher's icons, enlarged.
          const int w = 64, h = box.h + 24, z = 5;
          Sheet side(w * z, h * z);
          side.blitZoom(s, box.right() - w / 2, box.bottom() + 24 - h, w, h, 0, 0, z);
          CHECK(side.writeTo(std::string("list-") + c.name + "-side-5x", RenderMode::Mono));
        }
        // The shadow: the box `d` px right and down, black where x + y on
        // the screen is odd and what was there elsewhere, so it is never
        // lighter. Nothing else on the screen changes (but the title row
        // over a menu).
        const int d = chrome::listShadow(lay());
        // On the area.
        const chrome::ListBorder b = chrome::kListBorder;
        const int out = std::max(b.stipple, b.gap);
        CHECK(box.right() + d <= areaW && box.x - out >= 0 && (c.menu || box.y - out >= 0));
        leftmost = std::min(leftmost, box.x);
        CHECK(box.bottom() + d <= areaH);
        const Rect at0 = {origin.x + box.x, origin.y + box.y, box.w, box.h};
        int wrong = 0, stippled = 0, lighter = 0;
        for (int y = c.menu ? at0.y : 0; y < s.height(); ++y)
          for (int x = 0; x < s.width(); ++x) {
            const size_t k = static_cast<size_t>(y) * s.width() + x;
            const Rect area = {origin.x, origin.y, areaW, areaH};
            if (!area.contains(x, y)) {
              wrong += open[k] != before[k];
              continue;
            }
            const int checker = (x + y) & 1 ? kWhite : kBlack;
            if (at0.contains(x, y)) {
              // The border, white inside it; a menu has none at its top.
              int in = std::min({x - at0.x, at0.right() - 1 - x, at0.bottom() - 1 - y});
              if (!c.menu) in = std::min(in, y - at0.y);
              if (in < b.solid && open[k] != kBlack) ++wrong;
              if (in >= b.solid && in < 5 && open[k] != kWhite) ++wrong;
              continue;
            }
            // Just outside it, `n` px on the sides with a border.
            const auto around = [&](int n, int far) {
              const int up = c.menu ? 0 : n;
              return Rect{at0.x - n, at0.y - up, n + at0.w + far, up + at0.h + far}.contains(x, y);
            };
            const bool shadow = Rect{at0.x + d, at0.y + d, at0.w, at0.h}.contains(x, y);
            const int want = around(b.stipple, b.stipple) ? checker
                             : around(b.gap, 0)           ? kWhite
                             : shadow && ((x + y) & 1)    ? kBlack
                                                          : before[k];
            lighter += shadow && open[k] > before[k];
            if (open[k] != want) ++wrong;
            stippled += shadow && open[k] != before[k];
          }
        CHECK(wrong == 0);
        if (wrong) std::printf("  %s%s border=%d: %d px wrong, box %d,%d %dx%d\n", held.c_str(), c.name, border, wrong, box.x, box.y, box.w, box.h);
        CHECK(stippled > 0);
        CHECK(lighter == 0);
        // Gray4's soft shadow only darkens too.
        r.app.draw(gray, r.t, true);
        lighter = 0;
        for (int y = c.menu ? at0.y : 0; y < s.height(); ++y)
          for (int x = 0; x < s.width(); ++x) {
            const size_t k = static_cast<size_t>(y) * s.width() + x;
            lighter += !at0.contains(x, y) && grayScreen.px[k] > grayBefore[k];
          }
        CHECK(lighter == 0);
        if (c.rule) {
          // The rule above an item, as thick as the border.
          const Rect item = r.app.popupItemRect(c.rule);
          const int x = origin.x + item.x + item.w / 2, y = origin.y + item.y - (b.solid + 1) / 2;
          const auto at = [&](int py) { return open[static_cast<size_t>(py) * s.width() + x]; };
          CHECK(at(y - 1) == kWhite && at(y + b.solid + b.stipple) == kWhite);
          for (int k = 0; k < b.solid; ++k) CHECK(at(y + k) == kBlack);
        }
        // Closed by a tap beside it: the screen as it was.
        const Point away = Point{2, areaH - 2};
        CHECK(!box.contains(away.x, away.y));
        tapArea(away.x, away.y);
        CHECK(r.app.openListRect().w == 0);
        r.app.draw(s, r.t, true);
        CHECK(pixels() == before);
      }
    }
  }
  CHECK(leftmost == 8);  // the furthest left a list goes
}
