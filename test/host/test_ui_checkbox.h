// Preferences' checkboxes (docs/layout.md, "Checkboxes"): the three marks
// to choose from, on and off, alone and on a panel, and the sampler build's
// three side by side. The panels' own tests cover what a tap does.

struct CheckScope {
  chrome::CheckMark mark = chrome::checkMark();
  bool sampler = chrome::checkboxSampler();
  ~CheckScope() {
    chrome::setCheckMark(mark);
    chrome::setCheckboxSampler(sampler);
  }
};

void test_checkboxes() {
  CheckScope scope;
  // The marks alone: nothing in the box while off; while on, each its own
  // black, inside the border's corners, black or white only in both modes.
  constexpr int kSizes[] = {24, 28};  // Compact's line, Classic's
  constexpr int kZ = 6, kGap = 24;
  Sheet sheet(kGap + 4 * (28 * kZ + kGap), kGap + 2 * (28 * kZ + kGap));
  for (int size = 0; size < 2; ++size) {
    const int d = kSizes[size];
    std::vector<std::vector<uint8_t>> seen;
    for (int col = 0; col < 4; ++col) {  // off, then A, B, C
      for (const RenderMode mode : {RenderMode::Gray4, RenderMode::Mono}) {
        Screen sc;
        Surface s = sc.surface(mode);
        s.clear(kWhite);
        const Rect box = {8, 8, d, d};
        chrome::checkBox(s, box, col > 0, static_cast<chrome::CheckMark>(std::max(0, col - 1)));
        int ink = 0;
        std::vector<uint8_t> px;
        for (int y = 0; y < d; ++y)
          for (int x = 0; x < d; ++x) {
            const uint8_t t = s.at(box.x + x, box.y + y);
            CHECK(t == kBlack || t == kWhite);
            px.push_back(t);
            if (x >= 2 && y >= 2 && x < d - 2 && y < d - 2 && t == kBlack) ++ink;
          }
        // The border's cut corners leave a few pixels inside the 2 px.
        CHECK(col == 0 ? ink <= 8 : ink > 2 * d);
        CHECK(s.at(box.x - 1, box.y + d / 2) == kWhite && s.at(box.x, box.y + d / 2) == kBlack);
        CHECK(s.at(box.right() - 1, box.y + d / 2) == kBlack && s.at(box.right(), box.y + d / 2) == kWhite);
        if (mode == RenderMode::Mono) {
          for (const auto& other : seen) CHECK(other != px);
          seen.push_back(px);
          sheet.blitZoom(s, box.x, box.y, d, d, kGap + col * (28 * kZ + kGap), kGap + size * (28 * kZ + kGap), kZ);
        }
      }
    }
  }
  if (testFamily == FontFamily::Classic) CHECK(sheet.writeTo("checkbox-marks-6x", RenderMode::Mono));
  // On a panel: Keyboard's, its checkbox under a picker.
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    const std::string held = o == Orientation::Upright ? "" : "turned-";
    Settings set = heldAs(o);
    ResumeState at;
    at.screen = 3;      // Preferences
    at.prefsPanel = 4;  // Keyboard
    at.clockMs = kDefaultClockSeconds * 1000;
    for (int look = 0; look < 4; ++look) {  // A, B, C, the sampler
      chrome::setCheckboxSampler(look == 3);
      chrome::setCheckMark(static_cast<chrome::CheckMark>(look == 3 ? 0 : look));
      static const char* const kLooks[] = {"a", "b", "c", "sampler"};
      for (const bool on : {false, true}) {
        set.showLowercase = on;
        Rig r(set);
        r.app.restore(at, r.t, at.clockMs);
        CHECK(r.at("screen=prefs:keyboard"));
        renderBoth(r.app, r.t, ("checkbox-" + held + kLooks[look] + (on ? "-on" : "-off")).c_str());
      }
    }
    chrome::setCheckboxSampler(false);
    chrome::setCheckMark(chrome::CheckMark::Tick);
  }
}
