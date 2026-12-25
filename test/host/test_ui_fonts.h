// Fonts' host tests (src/ui/app_fonts.cpp, docs/fonts-app.md), a part of
// test_ui.cpp kept in a file of its own: included there, after the helpers
// it uses (Rig, MemoRig, heldAs, tapSeen, renderBoth, popupItemAt).
#pragma once

namespace {

// Fonts is the launcher's third icon on All.
constexpr Point kFontsIcon = {kAppX(AppId::Fonts), kAppY(AppId::Fonts)};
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
// widest family's name (the drafts' included) and 24 px, a chevron and
// 29 px.
int fontsStyleTextX() {
  int widest = 0;
  for (int i = 0; i < fonts::kShownFamilyCount; ++i)
    widest = std::max(widest, Surface::textWidth(fonts::kStandard, fonts::shownFamilyName(i)));
  return 16 + 29 + widest + 24 + 29;
}
const char* const kFontsStyles[4] = {"Standard", "Bold", "Digits Medium", "Digits Large"};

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
  const Point p = popupItemAt(fontsStyleTextX(), kFontsPickerTop, kFontsStyles, 4, now, {480, 720}, style);
  r.tap(p.x, p.y);
  CHECK(r.at("screen=fonts:") && r.where().find("overlay=none") != std::string::npos);
}

void chooseFontsFamily(Rig& r, int now, int family) {
  CHECK(r.tap(60, kFontsPickerTop + 15) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=font_family"));
  const Point p = popupItemAt(45, kFontsPickerTop, fonts::shownFamilyNames(), fonts::kShownFamilyCount, now,
                              {480, 720}, family);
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

// Where Fonts was left, as a build before 2026-12-03 stored it (as-fonts
// version 1, whose styles were Standard, Bold, Large, Large Bold, Digits
// Medium and Digits Large): Large loads as Standard, Large Bold as Bold,
// and the digits as the digits.
void test_fonts_state_from_large() {
  const AppPrefsSpec* const specs[] = {&kFontsState};
  const uint32_t want[6] = {0, 1, 0, 1, 2, 3};
  for (uint32_t old = 0; old < 6; ++old) {
    AppPrefs p(specs, 1);
    CHECK(p.set(0, 1, old) || old == 0);
    std::vector<uint8_t> rec;
    p.encode(0, rec);
    CHECK(rec[4] == 2);
    rec[4] = 1;
    rec.resize(rec.size() - 4);
    ui::putU32(rec, ui::crc32(rec.data(), rec.size()));
    AppPrefs back(specs, 1);
    CHECK(back.decode(0, rec.data(), rec.size()) == AppPrefsLoad::Loaded);
    CHECK(back.get(0, 1) == want[old]);
  }
  // Opened with a version 1 record of Large Bold: Classic Bold.
  Rig r;
  AppPrefs ap = r.app.appPrefs();
  const int at = ap.find("fonts", AppPrefsKind::Unsaved);
  std::vector<uint8_t> rec;
  ap.set(at, 1, 3);
  ap.encode(at, rec);
  rec[4] = 1;
  rec.resize(rec.size() - 4);
  ui::putU32(rec, ui::crc32(rec.data(), rec.size()));
  CHECK(ap.decode(at, rec.data(), rec.size()) == AppPrefsLoad::Loaded);
  r.app.setAppPrefs(ap);
  openFontsApp(r);
  CHECK(logged("ui: app state load app=fonts font=\"Classic Bold\""));
}

// Each font's cap height and x-height, as the glyph view reads them off
// its H (or 0) and x, are the metrics docs/fonts.md gives.
void test_fonts_metrics() {
  struct Want {
    const Font* f;
    int caps, x;
  };
  const Want want[] = {
      {&fonts::classic::kStandard, 21, 15}, {&fonts::thin::kBold, 21, 15},     {&fonts::compact::kStandard, 14, 10},
      {&fonts::block::kStandard, 21, 16},   {&fonts::kDigitsMedium, 36, 27}, {&fonts::kDigitsLarge, 87, -1},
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
  CHECK(r.at("screen=fonts:characters page=1/3 overlay=none"));
  CHECK(logged("ui: app state load app=fonts font=\"Classic Standard\" view=characters page=1/3 glyph=U+0041"));
  renderBoth(r.app, r.t, "fonts-characters");
  // Down and Up turn the grid's pages.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=2/3"));
  renderBoth(r.app, r.t, "fonts-characters-page2");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=3/3"));
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);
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
    CHECK(logged("ui: fonts font=\"Compact Standard\" why=picker"));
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
  renderBoth(r.app, r.t, "fonts-glyph-compact");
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
  chooseFontsStyle(r, 0, 3);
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
  chooseFontsStyle(r, 3, 0);
  // Compact has kerning pairs, so its samples end with the kerning on and
  // off, which take a second page in some system fonts and not others.
  CHECK(r.at("screen=fonts:samples page=1/"));
  renderBoth(r.app, r.t, "fonts-samples");
  chooseFontsFamily(r, 2, 0);
  chooseFontsStyle(r, 0, 1);
  CHECK(logged("ui: fonts font=\"Classic Bold\" why=picker"));
  renderBoth(r.app, r.t, "fonts-samples-classic-bold");
  // Sizes: the family's two styles and the two digit sets, each with its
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
  CHECK(r.at("screen=fonts:characters page=1/2"));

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
    tapSeen(t, kTurnedAppX(AppId::Fonts), kTurnedAppY(AppId::Fonts));
    t.after();
    CHECK(t.at("screen=fonts:characters page=1/3 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-fonts-characters");
    t.key(Key::BottomButton);
    t.app.setAppPrefs(r.app.appPrefs());
    tapSeen(t, kTurnedAppX(AppId::Fonts), kTurnedAppY(AppId::Fonts));
    t.after();
    CHECK(t.at("screen=fonts:glyph page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-fonts-glyph");
  }
}

// Kerning: a font's pairs move the second character, in every way text is
// measured and drawn; a font without pairs is unchanged.
void test_kerning() {
  const Font& n = fonts::drafts::kNouveau;
  CHECK(n.kernCount == 128);
  for (int i = 1; i < n.kernCount; ++i)
    CHECK((static_cast<uint32_t>(n.kerns[i - 1].left) << 16 | n.kerns[i - 1].right) <
          (static_cast<uint32_t>(n.kerns[i].left) << 16 | n.kerns[i].right));
  CHECK(kerning(n, 'A', 'T') == -2);
  CHECK(kerning(n, 'F', 'a') == -4);
  CHECK(kerning(n, 'T', 'A') != 0);
  CHECK(kerning(n, 'a', 'b') == 0);
  CHECK(kerning(fonts::classic::kStandard, 'A', 'T') == 0);
  CHECK(fonts::classic::kStandard.kernCount == 0 && fonts::block::kStandard.kernCount == 0);
  auto adv = [&](uint32_t c) { return findGlyph(n, c)->advance / 64; };
  CHECK(Surface::textWidth(n, "AT") == adv('A') + adv('T') - 2);
  CHECK(Surface::textWidth(n, "AT", 1) == adv('A') + adv('T') - 2 + 1);
  CHECK(Surface::textWidth(n, "TA") < adv('T') + adv('A'));
  // Drawing moves the T as measuring does: its ink starts 2 px sooner.
  {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear(kWhite);
    CHECK(s.text(n, 10, 10, "AT", kBlack) == 10 + Surface::textWidth(n, "AT"));
    Screen sc2;
    Surface s2 = sc2.surface(RenderMode::Mono);
    s2.clear(kWhite);
    s2.text(n, 10, 10, "A", kBlack);
    s2.text(n, 10 + adv('A') - 2, 10, "T", kBlack);
    bool same = true;
    for (int y = 0; y < 60; ++y)
      for (int x = 0; x < 80; ++x) same = same && s.at(x, y) == s2.at(x, y);
    CHECK(same);
  }
  // The memo editor's measures agree with the drawing: a span's width, and
  // wrapping, kern within a line.
  const std::string text = "AVATAR Fa LT \"Yes\" To Wave";
  CHECK(textSpanWidth(n, text, 0, static_cast<int>(text.size())) == Surface::textWidth(n, text.c_str()));
  std::vector<TextLine> lines;
  wrapText(n, text, Surface::textWidth(n, "AVATAR Fa LT"), lines);
  CHECK(lines.size() >= 2 && lines[0].end == 13);
  // The cursor's place by x: past the kerned pair's middle is after it.
  const TextLine whole = {0, static_cast<int>(text.size())};
  CHECK(offsetAtX(n, text, whole, Surface::textWidth(n, "AV") - 1) == 2);
}

// Round 2's drafts (fonts/drafts/): their own families in Fonts' family
// picker after the System font's, Standard only, never the System font;
// and the test card (Options > Test Card).
void test_fonts_drafts() {
  // The Default font picker is unchanged: the collection's four fonts.
  CHECK(textOptionChoiceCount(TextOption::DefaultFont) == kFontFamilyCount);
  CHECK(fonts::kShownFamilyCount == 5 && std::string(fonts::shownFamilyName(3)) == "Block" &&
        std::string(fonts::shownFamilyName(4)) == "Nouveau (draft)");
  // Every draft has the basic set and the empty box, in code order.
  for (int i = kFontFamilyCount; i < fonts::kShownFamilyCount; ++i) {
    const fonts::Family& fam = fonts::shownFamily(i);
    CHECK(fam.standard && !fam.bold);
    const Font& f = *fam.standard;
    CHECK(f.count == 84 && f.fallback && f.fallback->codepoint == 0xFFFD);
    for (int k = 1; k < f.count; ++k) CHECK(f.glyphs[k - 1].codepoint < f.glyphs[k].codepoint);
    for (uint32_t c = 'a'; c <= 'z'; ++c) CHECK(findGlyph(f, c) && findGlyph(f, c - 32) != nullptr);
    for (uint32_t c = '0'; c <= '9'; ++c) CHECK(findGlyph(f, c) != nullptr);
    // An accented letter outside the basic set draws as its base letter,
    // marked; anything else as the box.
    CHECK(!findGlyph(f, 0xE9) && drawnGlyph(f, 0xE9) == findGlyph(f, 'e') && shownGlyph(f, 0xE9).marked);
    CHECK(drawnGlyph(f, 0x4E2D) == f.fallback);
  }

  TestStore store;
  MemoRig r(&store);
  openFontsApp(r);
  // The family picker: the collection's four, then the draft.
  CHECK(r.tap(60, kFontsPickerTop + 15) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-family-picker-drafts");
  r.tap(240, 700);
  CHECK(r.at("screen=fonts:characters page=1/3 overlay=none"));
  // Block: a font of the collection, not a draft, so its style is kept.
  chooseFontsStyle(r, 0, 1);
  chooseFontsFamily(r, 0, 3);
  CHECK(logged("ui: fonts font=\"Block Bold\" why=picker"));
  // Nouveau: a draft, its grid of 84 on one page, in Standard.
  chooseFontsFamily(r, 3, 4);
  CHECK(logged("ui: fonts font=\"Nouveau (draft) Standard\" why=picker"));
  CHECK(r.at("screen=fonts:characters page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "fonts-characters-draft");
  // Standard is its only style: the style picker lists it alone.
  CHECK(r.tap(fontsStyleTextX() + 10, kFontsPickerTop + 15) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-style-picker-draft");
  {
    // One item: a tap where a second would be closes the list, unchanged.
    const Point second = popupItemAt(fontsStyleTextX(), kFontsPickerTop, kFontsStyles, 4, 0, {480, 720}, 1);
    logLines.clear();
    r.tap(second.x, second.y);
    CHECK(!logged("ui: fonts font="));
    CHECK(r.where().find("overlay=none") != std::string::npos);
  }
  // Samples, kerned, and Sizes.
  const Point samples = fontsViewButton(1), sizes = fontsViewButton(2), chars = fontsViewButton(0);
  CHECK(r.tap(samples.x, samples.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:samples page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "fonts-samples-nouveau");
  // Its last page: a text of kerned pairs, with them and without.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-samples-nouveau-kerning");
  CHECK(r.tap(sizes.x, sizes.y) == Refresh::Fast);
  renderBoth(r.app, r.t, "fonts-sizes-draft");
  // One row: a tap under it chooses nothing.
  CHECK(r.tap(240, kFontsSpecimenTop + 200) == Refresh::None);
  // One character: a typed letter, enlarged.
  CHECK(r.tap(chars.x, chars.y) == Refresh::Fast);
  const Point g = fontsCell(fonts::drafts::kNouveau, fontsIndex(fonts::drafts::kNouveau, 'g'));
  CHECK(r.tap(g.x, g.y) == Refresh::Fast);
  CHECK(logged("glyph=U+0067 why=tap"));
  renderBoth(r.app, r.t, "fonts-glyph-draft");
  r.tap(kFontsDone.x, kFontsDone.y);
  // Back to a System font family: Standard, as the draft was.
  chooseFontsFamily(r, 4, 1);
  CHECK(logged("ui: fonts font=\"Thin Standard\" why=picker"));

  // The test card, from Options.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(logged("ui: menu item=\"Test Card\""));
  CHECK(logged("ui: fonts view=card page=1/1 why=menu"));
  CHECK(r.at("screen=fonts:card page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "fonts-test-card");
  // Another family leaves it as it is (the simulator's ui-fonts case
  // shows it with Compact chosen).
  {
    const std::vector<uint8_t> before = fontsPixels(r.app, r.t);
    chooseFontsFamily(r, 1, 2);
    CHECK(r.at("screen=fonts:card page=1/1 overlay=none"));
    CHECK(!fontsDiffer(before, fontsPixels(r.app, r.t), {0, 120, 480, 520}));
    renderBoth(r.app, r.t, "fonts-test-card-compact");
    chooseFontsFamily(r, 2, 4);
  }
  // It keeps to the specimen's room, above the buttons.
  {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    bool clear = true;
    const int bar = 720 - 8 - 56 - 8 - 2;  // the action bar's rule, at Classic's sizes in every font
    for (int y = bar - 10; y < bar; ++y)
      for (int x = 0; x < 480; ++x) clear = clear && s.at(x, y) == kWhite;
    CHECK(clear);
  }
  // Home and back: it reopens on the card, Nouveau chosen.
  r.key(Key::BottomButton);
  CHECK(logged("ui: app state save app=fonts font=\"Nouveau (draft) Standard\" view=card"));
  const AppPrefs onCard = r.app.appPrefs();
  openFontsApp(r);
  CHECK(r.at("screen=fonts:card page=1/1 overlay=none"));
  // A view's button leaves it.
  CHECK(r.tap(chars.x, chars.y) == Refresh::Fast);
  CHECK(r.at("screen=fonts:characters page=1/1"));

  // Turned: two pages.
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    t.app.setAppPrefs(onCard);
    tapSeen(t, kTurnedAppX(AppId::Fonts), kTurnedAppY(AppId::Fonts));
    t.after();
    CHECK(t.at("screen=fonts:card page=1/2 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-fonts-test-card");
  }
}

}  // namespace

namespace {

// A Latin letter the fonts lack draws as the letter it is built on, with a
// mark under it: ő as o, in every font, measured and kerned as the o.
// Anything with no base letter still draws as the empty box. Writes
// ui-mono-substitute-letters.png (each family's Standard and Bold, at the
// panel's pixels), its 3x crop, and a memo holding such letters.
void test_substitute_letters() {
  // The table: one step of a letter's decomposition, a few by hand.
  CHECK(baseLetter(0x0151) == 'o' && baseLetter(0x0142) == 'l' && baseLetter(0x010D) == 'c');  // ő ł č
  CHECK(baseLetter(0x011F) == 'g' && baseLetter(0x0219) == 's' && baseLetter(0x0131) == 'i');   // ğ ș ı
  CHECK(baseLetter(0x01D6) == 0xFC && baseLetter(0x1E7B) == 0x016B);                            // ǖ to ü, ṻ to ū
  CHECK(baseLetter(0x1EA1) == 'a' && baseLetter(0x1EF9) == 'y');                                // ạ ỹ
  CHECK(baseLetter('o') == 0 && baseLetter(0xF6) == 'o' && baseLetter(0x4E2D) == 0);            // o ö 中
  CHECK(baseLetter(0x0133) == 0 && baseLetter(0x01C6) == 0 && baseLetter(0x014B) == 0);         // ĳ ǆ ŋ: none
  for (const NamedFont& n : allFonts()) {
    const Font& f = *n.font;
    if (!findGlyph(f, 'o') || !findGlyph(f, 'l')) continue;  // the display digits, Glance
    // ő, ł, č, ğ and ș draw as o, l, c, g and s, marked; ǖ as the font's ü.
    const std::pair<uint32_t, uint32_t> pairs[] = {{0x0151, 'o'}, {0x0142, 'l'}, {0x010D, 'c'}, {0x011F, 'g'},
                                                   {0x0219, 's'}, {0x0141, 'L'}, {0x0158, 'R'}};
    for (const auto& [cp, base] : pairs) {
      const Shown sh = shownGlyph(f, cp);
      CHECK(sh.marked && sh.codepoint == base && sh.glyph == findGlyph(f, base));
      CHECK(drawnGlyph(f, cp) == findGlyph(f, base));
    }
    if (findGlyph(f, 0xFC)) CHECK(shownGlyph(f, 0x01D6).codepoint == 0xFC && shownGlyph(f, 0x1E7B).codepoint == 'u');
    // A letter the font has is never marked; one with no base is the box.
    CHECK(!shownGlyph(f, 'o').marked && (!findGlyph(f, 0xF6) || !shownGlyph(f, 0xF6).marked) && !shownGlyph(f, 0x4E2D).marked && shownGlyph(f, 0x4E2D).glyph == f.fallback);
    CHECK(shownGlyph(f, 0x0133).glyph == f.fallback && shownGlyph(f, 0x1F600).glyph == f.fallback);  // ĳ, an emoji
    // Measured as the base letter, alone and in words, with tracking too.
    CHECK(Surface::textWidth(f, "Erd\xC5\x91s") == Surface::textWidth(f, "Erdos"));                 // Erdős
    CHECK(Surface::textWidth(f, "\xC5\x81\xC3\xB3" "d\xC5\xBA", 1) == Surface::textWidth(f, "L\xC3\xB3" "dz", 1));  // Łódź
    const std::string word = "Do\xC4\x9F" "an \xC8\x98" "ahin";  // Doğan Șahin
    CHECK(textSpanWidth(f, word, 0, static_cast<int>(word.size())) == Surface::textWidth(f, "Dogan Sahin"));
  }
  // Kerned as the base letter: Compact kerns T against o, so against ő.
  {
    const Font& c = fonts::compact::kStandard;
    CHECK(kerning(c, 'T', 'o') != 0 && kerning(c, 'T', 0x0151) == kerning(c, 'T', 'o'));
    CHECK(kerning(c, 0x0166, 'o') == kerning(c, 'T', 'o'));  // Ŧ as T
    CHECK(Surface::textWidth(c, "T\xC5\x91") == Surface::textWidth(c, "To"));
    const std::string to = "T\xC5\x91 T\xC5\x91";
    CHECK(textSpanWidth(c, to, 0, static_cast<int>(to.size())) == Surface::textWidth(c, "To To"));
    // The caret's place by x agrees with the drawing: past the ő's middle
    // is after it.
    const TextLine whole = {0, static_cast<int>(to.size())};
    CHECK(offsetAtX(c, to, whole, Surface::textWidth(c, "To") - 1) == 3);
  }
  // Drawn: the base letter's ink, and under it the mark, 1 px tall, one
  // blank row below the baseline, across the letter's ink. In Classic's
  // Standard, ő is o's pixels plus the mark's.
  for (const NamedFont& n : allFonts()) {
    const Font& f = *n.font;
    if (!findGlyph(f, 'o')) continue;
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    sa.clear(kWhite);
    sb.clear(kWhite);
    CHECK(sa.text(f, 10, 100, "\xC5\x91", kBlack) == sb.text(f, 10, 100, "o", kBlack));
    const Glyph& o = *findGlyph(f, 'o');
    const MarkRuns m = markRuns(f, o);
    CHECK(m.runs[0].w == o.w && m.runs[0].x == 0 && m.runs[0].y == f.ascent + 1 && m.runs[1].w == 0);
    int extra = 0;
    bool kept = true;
    for (int y = 90; y < 100 + f.lineHeight + 4; ++y)
      for (int x = 0; x < 60; ++x) {
        const bool inMark = y == 100 + f.ascent + 1 && x >= 10 + o.left && x < 10 + o.left + o.w;
        if (sb.at(x, y) == kBlack) kept = kept && sa.at(x, y) == kBlack;
        if (sa.at(x, y) != sb.at(x, y)) {
          CHECK(inMark && sa.at(x, y) == kBlack);
          ++extra;
        }
      }
    CHECK(kept && extra == o.w);
    // The box is unchanged, unmarked: 中 draws as U+FFFD does.
    sa.clear(kWhite);
    sb.clear(kWhite);
    sa.text(f, 10, 100, "\xE4\xB8\xAD", kBlack);
    sb.text(f, 10, 100, "\xEF\xBF\xBD", kBlack);
    CHECK(a.px == b.px);
    // A descender parts the mark around it with a blank pixel, or, where
    // it leaves no room, the mark crosses it. Either way it is under g.
    const Glyph& g = *findGlyph(f, 'g');
    int marked = 0;
    for (const MarkRun& r : markRuns(f, g)) {
      CHECK(r.w == 0 || (r.x >= 0 && r.x + r.w <= g.w && r.y == f.ascent + 1));
      marked += r.w;
    }
    CHECK(marked >= 2);
  }

  if (testFamily == FontFamily::Classic && !outDir.empty()) {
    // Each family's Standard and Bold, a line each, and a 3x crop of
    // Compact's and Classic's.
    const char* line = "Erd\xC5\x91s, \xC5\x81\xC3\xB3" "d\xC5\xBA, \xC4\x8C" "apek, Dvo\xC5\x99\xC3\xA1k, Do\xC4\x9F" "an";
    constexpr int kW = 480, kLineH = 40, kZ = 3, kCropW = 300;
    std::vector<uint8_t> scratch(static_cast<size_t>(kScreenW) * kScreenH);
    Surface sc(scratch.data(), RenderMode::Mono);
    const int n = kFontFamilyCount * 2;
    Sheet one(kW, n * kLineH);
    for (int k = 0; k < kFontFamilyCount; ++k)
      for (int bold = 0; bold < 2; ++bold) {
        const Font& f = *familyFonts(static_cast<FontFamily>(k))[static_cast<size_t>(bold)].font;
        sc.clear(kWhite);
        sc.text(f, 8, 2, line, kBlack);
        one.blit(sc, 0, 0, kW, kLineH, 0, (k * 2 + bold) * kLineH);
      }
    CHECK(one.writeTo("substitute-letters", RenderMode::Mono));
    const FontFamily crops[] = {FontFamily::Compact, FontFamily::Classic};
    Sheet zoom(kCropW * kZ, 4 * kLineH * kZ);
    int row = 0;
    for (const FontFamily fam : crops)
      for (int bold = 0; bold < 2; ++bold) {
        const Font& f = *familyFonts(fam)[static_cast<size_t>(bold)].font;
        sc.clear(kWhite);
        sc.text(f, 8, 2, "Erd\xC5\x91s, Do\xC4\x9F" "an, \xC5\x81\xC3\xB3" "d\xC5\xBA", kBlack);
        zoom.blitZoom(sc, 0, 0, kCropW, kLineH, 0, row++ * kLineH * kZ, kZ);
      }
    CHECK(zoom.writeTo("substitute-letters-3x", RenderMode::Mono));
  }

  // A memo holding such letters, read, in the family under test.
  TestStore store;
  bool stored = false;
  store.memos.put(0, 1, "Names", {},
                  "Names\nErd\xC5\x91s, \xC5\x81\xC3\xB3" "d\xC5\xBA, \xC4\x8C" "apek, Dvo\xC5\x99\xC3\xA1k, \xC3\x85" "ngstr\xC3\xB6m\n"
                  "Do\xC4\x9F" "an, \xC8\x98" "tef\xC4\x83nescu, Nguy\xE1\xBB\x85n, Wa\xC5\x82\xC4\x99sa\n"
                  "No base letter: \xE4\xB8\xAD\xE6\x96\x87",
                  stored);
  CHECK(stored);
  MemoRig r(&store);
  r.openMemos();
  CHECK(r.tap(200, 64 + 30) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/1 page=1/1 overlay=none kb=off"));
  renderBoth(r.app, r.t, "memo-substitute-letters");
}

}  // namespace
