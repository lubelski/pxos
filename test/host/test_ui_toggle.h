// Preferences' toggles (docs/layout.md, "Toggles"): the control alone in
// both states, and the rows that have one. What a tap does is in the
// panels' own tests (test_ui.cpp).

void test_toggles() {
  struct Row {
    const char* name;
    int panel, control;
    void (*set)(Settings&, FakeWifi&, bool);
  };
  static const Row kRows[] = {
      // By the sleep record's numbers, the panel's plus 9: Developer,
      // Screen, Wi-Fi.
      {"dev-mode", 16, 0, [](Settings& s, FakeWifi&, bool on) { s.developerMode = on; }},
      {"light", 10, 3, [](Settings& s, FakeWifi&, bool on) { s.lightOn = on; }},
      {"wifi", 9, 0, [](Settings&, FakeWifi& w, bool on) { w.on = on; }},
  };
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    const int areaW = o == Orientation::Upright ? 480 : 800;
    const std::string held = o == Orientation::Upright ? "" : "turned-";
    for (const Row& row : kRows) {
      Rect control[2];
      std::vector<uint8_t> px[2];
      for (const bool on : {false, true}) {
        Settings set = heldAs(o);
        FakeWifi w;
        row.set(set, w, on);
        Rig r(set);
        r.app.setWifi(&w);
        ResumeState at;
        at.screen = 3;  // Preferences
        at.prefsPanel = static_cast<uint8_t>(row.panel);
        at.clockMs = kDefaultClockSeconds * 1000;
        r.app.restore(at, r.t, at.clockMs);
        // Paged to the row: Screen's Light is on its second page turned.
        const int window = o == Orientation::Upright ? actionBarTop() : 480 - 72 - 8;
        for (int k = 0; k < 4 && r.app.prefsToggleAt(row.control).bottom() > window; ++k) r.downKey();
        renderBoth(r.app, r.t, ("toggle-" + held + row.name + (on ? "-on" : "-off")).c_str());
        const Rect c = r.app.prefsToggleAt(row.control);
        control[on] = c;
        // Its right edge is the pickers' boxes'.
        CHECK(c.right() == areaW - 28 - lay().px(8));
        // The targets: the row's height, meeting at the control's middle,
        // No's past its left edge and Yes's to the area's right.
        const Rect no = r.app.prefsToggleWordAt(row.control, 0), yes = r.app.prefsToggleWordAt(row.control, 1);
        CHECK(no.right() == yes.x && yes.x == c.x + c.w / 2 && no.x < c.x && yes.right() == areaW);
        CHECK(no.h >= kTouchMin && no.h == yes.h && no.y <= c.y && no.bottom() >= c.bottom());
        CHECK(no.w >= kTouchMin && yes.w >= kTouchMin);
        // The block is on the side selected, inside a white ring all round.
        Screen sc;
        Surface s = sc.surface(RenderMode::Mono);
        r.app.draw(s, r.t);
        const Rect block = chrome::toggleBlock(c, on ? 1 : 0), other = chrome::toggleBlock(c, on ? 0 : 1);
        CHECK(block.w == other.w && block.h == other.h);
        CHECK(s.at(block.x + 4, block.y + 4) == kBlack && s.at(other.x + 4, other.y + 4) == kWhite);
        for (int d = 1; d <= 5; ++d) {
          CHECK(s.at(block.x + block.w / 2, c.y + d) == kWhite);
          CHECK(s.at(block.x + block.w / 2, c.bottom() - 1 - d) == kWhite);
          CHECK(s.at(on ? c.right() - 1 - d : c.x + d, c.y + c.h / 2) == kWhite);
        }
        CHECK(s.at(c.x + c.w / 4, c.y) == kBlack && s.at(c.x, c.y + c.h / 2) == kBlack);
        for (int y = c.y; y < c.bottom(); ++y)
          for (int x = c.x; x < c.right(); ++x) px[on].push_back(s.at(x, y));
      }
      CHECK(control[0].x == control[1].x && control[0].y == control[1].y && control[0].w == control[1].w &&
            control[0].h == control[1].h);
      // Only the block moves: in the two states, each pixel inside either
      // block's place is the other's, and every pixel outside is the same.
      const Rect c = control[0], a = chrome::toggleBlock(c, 0), b = chrome::toggleBlock(c, 1);
      for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
          const bool inside = y >= a.y - c.y && y < a.bottom() - c.y && x >= a.x - c.x && x < b.right() - c.x;
          const size_t k = static_cast<size_t>(y) * c.w + x;
          if (!inside) CHECK(px[0][k] == px[1][k]);
        }
    }
  }
  // Close up: both states, in this pass's font.
  const Size size = chrome::toggleSize(lay());
  constexpr int kZ = 5, kGap = 20;
  Sheet sheet(size.w * kZ + 2 * kGap, 2 * size.h * kZ + 3 * kGap);
  for (int on = 0; on < 2; ++on) {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear(kWhite);
    chrome::toggle(s, {8, 8, size.w, size.h}, on);
    sheet.blitZoom(s, 8, 8, size.w, size.h, kGap, kGap + on * (size.h * kZ + kGap), kZ);
  }
  CHECK(sheet.writeTo("toggle-close-5x", RenderMode::Mono));
}
