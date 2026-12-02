// Fonts' host tests (src/ui/app_fonts.cpp, docs/fonts-app.md), a part of
// test_ui.cpp kept in a file of its own: included there, after the helpers
// it uses (Rig, MemoRig, heldAs, tapSeen, renderBoth, popupItemAt).
#pragma once

namespace {

// Fonts is the launcher's third icon on All.
constexpr Point kFontsIcon = {kCell(2), kRow(0)};
constexpr int kFontsPickerTop = 68, kFontsSpecimenTop = 120;

// Upright with the keyboard closed. The buttons' row is at y 648, 56 px
// tall: the views' push buttons, each its name's width in the System font
// and 18 px either side, from x 16; the glyph view's Done (130 px), then
// Previous and Next (72 px), 16 px apart.
Point fontsViewButton(int i) {
  const char* const names[3] = {"Characters", "Samples", "Sizes"};
  int x = 16;
  for (int k = 0; k < i; ++k) x += Surface::textWidth(fonts::kStandard, names[k]) + 36;
  return {x + (Surface::textWidth(fonts::kStandard, names[i]) + 36) / 2, 676};
}
constexpr Point kFontsDone = {81, 676}, kFontsPrevious = {198, 676}, kFontsNext = {286, 676};

// The pickers' values: the family's text at x 45, the style's after the
// widest family's name and 24 px, a chevron and 29 px.
int fontsStyleTextX() {
  int widest = 0;
  for (int i = 0; i < kFontFamilyCount; ++i)
    widest = std::max(widest, Surface::textWidth(fonts::kStandard, fontFamilyName(static_cast<FontFamily>(i))));
  return 16 + 29 + widest + 24 + 29;
}
const char* const kFontsStyles[6] = {"Standard", "Bold", "Large", "Large Bold", "Digits Medium", "Digits Large"};

// The grid upright: cells the widest glyph and 14 px across, spread over
// the 428 px from x 16, and the line and 12 px down, from y 120 to 10 px
// above the buttons. The middle of glyph `i`'s cell, on its page.
Point fontsCell(const Font& f, int i) {
  int adv = 1;
  for (int k = 0; k < f.count; ++k) adv = std::max(adv, static_cast<int>(f.glyphs[k].advance / 64));
  const int cols = 428 / (adv + 14), cellW = 428 / cols, cellH = f.lineHeight + 12;
  const int rows = (648 - 10 - kFontsSpecimenTop) / cellH, k = i % (cols * rows);
  return {16 + (k % cols) * cellW + cellW / 2, kFontsSpecimenTop + (k / cols) * cellH + cellH / 2};
}
int fontsIndex(const Font& f, uint32_t c) {
  for (int i = 0; i < f.count; ++i)
    if (f.glyphs[i].codepoint == c) return i;
  return -1;
}

void openFontsApp(Rig& r) {
  CHECK(r.tap(kFontsIcon.x, kFontsIcon.y) == Refresh::Fast);
  CHECK(logged("ui: press app=Fonts"));
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=fonts:"));
}

void chooseFontsStyle(Rig& r, int now, int style) {
  CHECK(r.tap(fontsStyleTextX() + 10, kFontsPickerTop + 15) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=font_style"));
  const Point p = popupItemAt(fontsStyleTextX(), kFontsPickerTop, kFontsStyles, 6, now, {480, 720}, style);
  r.tap(p.x, p.y);
  CHECK(r.at("screen=fonts:") && r.where().find("overlay=none") != std::string::npos);
}

void chooseFontsFamily(Rig& r, int now, int family) {
  CHECK(r.tap(60, kFontsPickerTop + 15) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=font_family"));
  const Point p = popupItemAt(45, kFontsPickerTop, textOptionChoiceNames(TextOption::SystemFont), kFontFamilyCount,
                              now, {480, 720}, family);
  r.tap(p.x, p.y);
  CHECK(r.at("screen=fonts:") && r.where().find("overlay=none") != std::string::npos);
}

// The screen as drawn, upright, a byte a pixel.
std::vector<uint8_t> fontsPixels(const App& a, uint32_t t) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  a.draw(s, t);
  std::vector<uint8_t> out;
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) out.push_back(s.at(x, y));
  return out;
}
// Whether two screens differ inside `r`.
bool fontsDiffer(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const Rect& r) {
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x)
      if (a[static_cast<size_t>(y * kScreenW + x)] != b[static_cast<size_t>(y * kScreenW + x)]) return true;
  return false;
}

// Each font's cap height and x-height, as the glyph view reads them off
// its H (or 0) and x, are the metrics docs/fonts.md gives.
void test_fonts_metrics() {
  struct Want {
    const Font* f;
    int caps, x;
  };
  const Want want[] = {
      {&fonts::classic::kStandard, 21, 15}, {&fonts::classic::kLargeBold, 27, 21}, {&fonts::thin::kBold, 21, 15},
      {&fonts::thin::kLarge, 27, 21},       {&fonts::medium::kStandard, 16, 12},  {&fonts::medium::kLarge, 20, 14},
      {&fonts::kDigitsMedium, 36, 27},      {&fonts::kDigitsLarge, 87, -1},
  };
  for (const Want& w : want) {
    const Glyph* h = findGlyph(*w.f, 'H') ? findGlyph(*w.f, 'H') : findGlyph(*w.f, '0');
    const Glyph* x = findGlyph(*w.f, 'x');
    CHECK(h && -h->top == w.caps);
    CHECK(w.x < 0 ? x == nullptr : x && -x->top == w.x);
  }
}

void test_fonts_app() {
  TestStore store;
  MemoRig r(&store);
  // Fonts is in Utilities with Calc, Clock and Timer, and opens on its
  // grid of Classic Standard: every glyph, a page at a time.
  CHECK(r.app.categories().memberOf(kCatLauncher, "fonts") == catNumber(r.app, kCatLauncher, "Utilities"));
  openFontsApp(r);
  CHECK(r.at("screen=fonts:characters page=1/2 overlay=none"));
  CHECK(logged("ui: app state load app=fonts font=\"Classic Standard\" view=characters page=1/2 glyph=U+0041"));
  renderBoth(r.app, r.t, "fonts-characters");
  // Down and Up turn the grid's pages.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=2/2"));
  renderBoth(r.app, r.t, "fonts-characters-page2");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);

  // A glyph opens enlarged: é, on the grid's second page.
  const Font& classic = fonts::classic::kStandard;
  r.tap(kBarDown, kBarY);
  const Point e = fontsCell(classic, fontsIndex(classic, 0xE9));
  CHECK(r.tap(e.x, e.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:glyph page=1/1 overlay=none"));
  CHECK(logged("ui: fonts view=glyph page=1/1 glyph=U+00E9 why=tap"));
  renderBoth(r.app, r.t, "fonts-glyph");
  // Next and Previous step through the glyphs, and Up and Down too,
  // round from the last to the first.
  CHECK(r.tap(kFontsNext.x, kFontsNext.y) == Refresh::Fast);
  CHECK(logged("ui: fonts glyph U+00EA index="));
  CHECK(r.tap(kFontsPrevious.x, kFontsPrevious.y) == Refresh::Fast);
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);
  CHECK(logged("ui: fonts glyph U+00E8 index="));
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  // Another family keeps the glyph and the controls where they were: only
  // the specimen and the family's name change.
  {
    const std::vector<uint8_t> before = fontsPixels(r.app, r.t);
    chooseFontsFamily(r, 0, 2);
    CHECK(logged("ui: fonts font=\"Medium Standard\" why=picker"));
    CHECK(r.at("screen=fonts:glyph page=1/1 overlay=none"));
    const std::vector<uint8_t> after = fontsPixels(r.app, r.t);
    // The title row, the style picker, the rule and the buttons stay put;
    // the family's value and the specimen change.
    CHECK(!fontsDiffer(before, after, {0, 0, 480, 56}));
    CHECK(!fontsDiffer(before, after, {fontsStyleTextX() - 40, 56, 480 - fontsStyleTextX() + 40, 64}));
    CHECK(!fontsDiffer(before, after, {0, 640, 480, 80}));
    CHECK(fontsDiffer(before, after, {0, 56, fontsStyleTextX() - 40, 54}));
    CHECK(fontsDiffer(before, after, {0, 120, 480, 520}));
  }
  renderBoth(r.app, r.t, "fonts-glyph-medium");
  // The family picker lists each family in itself, as Preferences' System
  // font picker does.
  CHECK(r.tap(60, kFontsPickerTop + 15) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-family-picker");
  r.tap(240, 600);  // outside: closed
  CHECK(r.at("screen=fonts:glyph page=1/1 overlay=none"));
  // Done: back to the grid, on the page that holds the glyph.
  CHECK(r.tap(kFontsDone.x, kFontsDone.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=2/2"));

  // The style picker, and the display digits: their own glyphs, the same
  // whichever family is chosen.
  CHECK(r.tap(fontsStyleTextX() + 10, kFontsPickerTop + 15) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-style-picker");
  r.tap(240, 600);
  chooseFontsStyle(r, 0, 5);
  CHECK(logged("ui: fonts font=\"Digits Large\" why=picker"));
  CHECK(r.at("screen=fonts:characters page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "fonts-digits-large");
  const Point nine = fontsCell(fonts::kDigitsLarge, fontsIndex(fonts::kDigitsLarge, '9'));
  CHECK(r.tap(nine.x, nine.y) == Refresh::Fast);
  CHECK(logged("glyph=U+0039 why=tap"));
  renderBoth(r.app, r.t, "fonts-glyph-digits-large");
  r.tap(kFontsDone.x, kFontsDone.y);

  // Samples: sample text set in the font; the digits' are the times and
  // numbers they are drawn for.
  const Point samples = fontsViewButton(1), sizes = fontsViewButton(2), chars = fontsViewButton(0);
  CHECK(r.tap(samples.x, samples.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:samples page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "fonts-samples-digits-large");
  chooseFontsStyle(r, 5, 0);
  CHECK(r.at("screen=fonts:samples page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "fonts-samples");
  chooseFontsFamily(r, 2, 0);
  chooseFontsStyle(r, 0, 3);
  CHECK(logged("ui: fonts font=\"Classic Large Bold\" why=picker"));
  renderBoth(r.app, r.t, "fonts-samples-classic-large-bold");
  // Sizes: the family's four styles and the two digit sets, each with its
  // line's height; a row chooses its style.
  CHECK(r.tap(sizes.x, sizes.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:sizes page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "fonts-sizes");
  CHECK(r.tap(240, kFontsSpecimenTop + 20) == Refresh::Fast);
  CHECK(logged("ui: fonts font=\"Classic Standard\" why=sizes"));
  chooseFontsFamily(r, 0, 1);
  renderBoth(r.app, r.t, "fonts-sizes-thin");
  // The views' buttons keep their places from view to view: the screen
  // differs only in the specimen and the chosen button.
  CHECK(r.tap(chars.x, chars.y) == Refresh::Fast);
  CHECK(r.tap(chars.x, chars.y) == Refresh::None);
  CHECK(r.at("screen=fonts:characters page=1/3"));

  // The keyboard: a character typed opens it enlarged.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=1/") && r.where().find("kb=letters") != std::string::npos);
  renderBoth(r.app, r.t, "fonts-keyboard");
  CHECK(r.type("g") != Refresh::None);
  CHECK(r.at("screen=fonts:glyph"));
  CHECK(logged("ui: fonts glyph U+0067"));
  CHECK(logged("from=keyboard"));
  r.tap(kBarKeyboard, kBarY);

  // It changes no settings and no records.
  CHECK(!r.app.takeSettingsChanged());

  // Home, and back: where it was left (as-fonts).
  r.key(Key::BottomButton);
  CHECK(logged("ui: app state save app=fonts font=\"Thin Standard\" view=glyph"));
  CHECK(r.app.takeAppPrefsChanged() != 0);
  openFontsApp(r);
  CHECK(r.at("screen=fonts:glyph page=1/1 overlay=none"));
  CHECK(logged("ui: app state load app=fonts font=\"Thin Standard\" view=glyph"));
  // A deep sleep comes back to it too.
  r.app.sleep(r.t, 80);
  CHECK(r.app.resumeState(r.t).screen == 11);
  {
    Rig w;
    w.app.setAppPrefs(r.app.appPrefs());
    w.app.restore(r.app.resumeState(r.t), w.t, r.app.resumeState(r.t).clockMs);
    CHECK(w.at("screen=fonts:glyph page=1/1 overlay=none"));
  }
  r.app.wake(r.t + 1000, r.app.clockMs(r.t));

  // Turned: the grid six columns wider, the glyph with its facts beside it.
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    tapSeen(t, 2 * 115 + 57, 56 + 60);
    t.after();
    CHECK(t.at("screen=fonts:characters page=1/3 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-fonts-characters");
    t.key(Key::BottomButton);
    t.app.setAppPrefs(r.app.appPrefs());
    tapSeen(t, 2 * 115 + 57, 56 + 60);
    t.after();
    CHECK(t.at("screen=fonts:glyph page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-fonts-glyph");
  }
}

}  // namespace
