// The stippled shadow of option lists and menus (docs/layout.md#lists-and-
// menus): where it falls, that it stays on the area and leaves nothing
// behind, and renders of it over busy screens.

void test_list_shadow() {
  struct Case {
    const char* name;
    int screen, panel;             // the sleep record's
    bool memo;                     // opens the list's first memo first
    bool menu;                     // the title's menu, not a picker's list
    int control;                   // Preferences' control tapped, else -1, the title's picker
  };
  constexpr int kAction = 100;  // the Buttons panel's bottom button, for its list of actions
  static const Case kCases[] = {
      {"memos-categories", 1, 0, false, false, -1}, {"memos-menu", 1, 0, false, true, -1},
      {"memo-menu", 1, 0, true, true, -1},          {"prefs-panels", 3, 3, false, false, -1},
      {"prefs-general-menu", 3, 0, false, true, -1}, {"prefs-auto-sleep", 3, 0, false, false, 2},
      {"prefs-black-border", 3, 7, false, false, 3}, {"prefs-buttons-actions", 3, 1, false, false, kAction},
  };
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
        const int areaW = (upright ? 480 - 2 * border : 720 - border), areaH = (upright ? 720 - border : 480 - 2 * border);
        const auto tapArea = [&](int x, int y) { return tapSeen(r, origin.x + x, origin.y + y); };
        if (c.memo) tapArea(areaW / 3, lay().listTop() + 20);
        if (c.control >= 0 && c.control != kAction) {
          for (int k = 0; k < 6; ++k) {
            const Rect q = r.app.prefsControlAt(c.control);
            if (q.y >= lay().titleH() && q.bottom() <= areaH - lay().px(16) - lay().tapH(56) - 8) break;
            tapArea(areaW - 14, areaH - 14);  // the scroll bar's Down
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
        if (c.menu) {
          tapArea(60, 20);
        } else if (c.control == kAction) {
          tapControl(r, Control::BottomButton);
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
        if (border == 0 && upright && c.memo) {
          // The shadow's corner over the memo's text, enlarged.
          constexpr int kW = 72, kH = 48, kZ = 8;
          Sheet corner(kW * kZ, kH * kZ);
          corner.blitZoom(s, box.right() - kW + 20, box.bottom() - kH + 20, kW, kH, 0, 0, kZ);
          CHECK(corner.writeTo(std::string("list-") + c.name + "-corner-8x", RenderMode::Mono));
        }
        // The shadow: the box `d` px right and down, black where x + y on
        // the screen is even and white elsewhere. Nothing else on the
        // screen changes (but the title row over a menu).
        const int d = chrome::listShadow(lay());
        // On the area, but for a menu longer than it is (Preferences' Panel
        // menu, turned at Classic's line).
        CHECK(box.right() + d <= areaW && box.x >= 0);
        CHECK(box.bottom() + d <= areaH || (c.menu && box.bottom() > areaH));
        const Rect at0 = {origin.x + box.x, origin.y + box.y, box.w, box.h};
        int wrong = 0, stippled = 0;
        for (int y = c.menu ? at0.y : 0; y < s.height(); ++y)
          for (int x = 0; x < s.width(); ++x) {
            const size_t k = static_cast<size_t>(y) * s.width() + x;
            if (at0.contains(x, y)) {
              // The 1 px border; a menu has none at its top.
              const bool edge = x == at0.x || x == at0.right() - 1 || y == at0.bottom() - 1 || (!c.menu && y == at0.y);
              if (edge && open[k] != kBlack) ++wrong;
              if (x == at0.x + 1 && y == at0.y + at0.h / 2 && open[k] != kWhite) ++wrong;
              continue;
            }
            const bool shadow = Rect{at0.x + d, at0.y + d, at0.w, at0.h}.contains(x, y) &&
                                Rect{origin.x, origin.y, areaW, areaH}.contains(x, y);
            const uint8_t want = !shadow ? before[k] : static_cast<uint8_t>((x + y) & 1 ? kWhite : kBlack);
            if (open[k] != want) ++wrong;
            stippled += shadow && open[k] != before[k];
          }
        CHECK(wrong == 0);
        if (wrong) std::printf("  %s%s border=%d: %d px wrong, box %d,%d %dx%d\n", held.c_str(), c.name, border, wrong, box.x, box.y, box.w, box.h);
        CHECK(stippled > 0);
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
}
