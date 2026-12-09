// The stippled launcher icons, a design round (docs/launcher.md#stippled-icons):
// the stipple's phase, and the renders the round is judged by. Included by
// test_ui.cpp after test_ui_navigator.h.
#pragma once

namespace stipple_test {

// Restores the icons' style when a test is done with it.
struct StyleScope {
  IconStyle was = iconStyle();
  explicit StyleScope(IconStyle s) { setIconStyle(s); }
  ~StyleScope() { setIconStyle(was); }
};

const char* styleName(IconStyle s) {
  return s == IconStyle::Solid ? "current" : s == IconStyle::StippleA ? "a" : "b";
}

// The part of a launcher cell the icon is drawn in, from the cell's top
// left: every icon's strokes fall inside it.
constexpr Rect kIconBox = {24, 14, 66, 66};

}  // namespace stipple_test

// The stipple is a checkerboard in the screen's phase: shapes side by side,
// or in two calls, or drawn with a shift, line up as one.
void test_stipple_phase() {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  s.clear(kWhite);
  // Two halves of a square, drawn as two polygons, and a shifted ellipse
  // beside them.
  const float left[] = {10, 10, 20, 10, 20, 30, 10, 30};
  const float right[] = {20, 10, 31, 10, 31, 30, 20, 30};
  s.checkerPolygon(left, 4, kBlack, kWhite);
  s.checkerPolygon(right, 4, kBlack, kWhite);
  s.setShiftX(41);
  s.setShiftY(7);
  s.checkerEllipse(0, 3, 20, 20, kBlack, kWhite);
  s.setShiftX(0);
  s.setShiftY(0);
  bool lined = true;
  int dark = 0;
  for (int y = 10; y < 30; ++y)
    for (int x = 10; x < 31; ++x) {
      lined = lined && s.at(x, y) == (((x + y) & 1) ? kWhite : kBlack);
      dark += s.at(x, y) == kBlack;
    }
  CHECK(lined && dark == 21 * 20 / 2);
  // The ellipse, as the screen holds it: every pixel it drew is in phase.
  bool ellipse = true;
  int drawn = 0;
  for (int y = 10; y < 30; ++y)
    for (int x = 41; x < 61; ++x)
      if (s.at(x, y) == kBlack) {
        ++drawn;
        ellipse = ellipse && ((x + y) & 1) == 0;
      }
  CHECK(ellipse && drawn > 100);
  // The polygon fills by the pixels' centers: a triangle's slanted edge
  // leaves no pixel whose center is outside.
  s.clear(kWhite);
  const float tri[] = {0, 0, 40, 0, 0, 40};
  s.checkerPolygon(tri, 3, kBlack, kBlack);
  CHECK(s.at(0, 0) == kBlack && s.at(38, 0) == kBlack && s.at(19, 19) == kBlack && s.at(20, 20) == kWhite &&
        s.at(40, 0) == kWhite);
}

// Every icon, each style, enlarged and 1:1, upright and inverted (as the
// 5-way navigator's focus shows it); then the launcher in each style,
// upright, turned and with a cell focused.
void test_icon_stipple() {
  using stipple_test::kIconBox;
  using stipple_test::StyleScope;
  using stipple_test::styleName;
  CHECK(iconStyle() == IconStyle::Picks);  // unless the build says otherwise
  const IconStyle styles[] = {IconStyle::Solid, IconStyle::StippleA, IconStyle::StippleB};
  // Fonts and Sync stay solid; every other icon changes in A.
  for (const AppId id : kApps) {
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    sa.clear(kWhite);
    sb.clear(kWhite);
    {
      StyleScope st(IconStyle::Solid);
      drawAppIcon(sa, id, 0, 0);
    }
    {
      StyleScope st(IconStyle::StippleA);
      drawAppIcon(sb, id, 0, 0);
    }
    const bool same = a.px == b.px;
    CHECK(same == (id == AppId::Fonts || id == AppId::Sync));
  }
  // The renders. The icons do not depend on the font, so only Classic's
  // pass writes them; the launcher's are written in every pass.
  constexpr int kZ = 4, kSheetZ = 3, kGap = 24;
  const int bw = kIconBox.w, bh = kIconBox.h;
  for (const RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    if (testFamily != FontFamily::Classic) break;
    // The sheet: a row an icon, columns Current, A, B, then A and B
    // inverted, each at 3x.
    const int cellW = bw * kSheetZ + kGap, cellH = bh * kSheetZ + kGap;
    Sheet sheet(kGap + 5 * cellW, kGap + kAppCount * cellH);
    for (int row = 0; row < kAppCount; ++row) {
      const AppId id = kApps[row];
      for (int col = 0; col < 5; ++col) {
        const IconStyle style = styles[col < 3 ? col : col - 2];
        const bool inverted = col >= 3;
        StyleScope st(style);
        Screen sc;
        Surface s = sc.surface(mode);
        s.clear(kWhite);
        drawAppIcon(s, id, 0, 0);
        if (inverted) s.invert(kIconBox);
        sheet.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, kGap + col * cellW, kGap + row * cellH, kSheetZ);
        if (mode != RenderMode::Mono || inverted) continue;
        // One file an icon and style, for the design page: 4x and 1:1,
        // upright and inverted.
        const std::string base = std::string("icon-") + appKey(id) + "-" + styleName(style);
        for (const bool inv : {false, true}) {
          if (inv) {
            s.clear(kWhite);
            drawAppIcon(s, id, 0, 0);
            s.invert(kIconBox);
          }
          Sheet big(bw * kZ, bh * kZ), one(bw, bh);
          big.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0, kZ);
          one.blit(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0);
          const std::string name = base + (inv ? "-inverted" : "");
          CHECK(big.writeTo(name + "-x4", mode));
          CHECK(one.writeTo(name, mode));
        }
      }
    }
    CHECK(sheet.writeTo("icons-stipple-sheet", mode));
  }
  // The launcher in each style: upright, turned, and with Clock focused
  // (the 5-way Nav layout), upright and turned; the focused cell also
  // enlarged.
  for (const IconStyle style : styles) {
    StyleScope st(style);
    const std::string tag = std::string("launcher-stipple-") + styleName(style);
    {
      Rig r;
      renderBoth(r.app, r.t, tag.c_str());
    }
    {
      Settings t = testDefaults();
      t.orientation = t.lastTurned = Orientation::RightEdgeUp;
      Rig r(t);
      renderBoth(r.app, r.t, (tag + "-turned").c_str());
    }
    for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
      Rig r(navigatorAs(o));
      CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1");
      CHECK(nav(r, NavMove::Right) == Refresh::Fast && focusOf(r) == "2");  // Clock
      const std::string name = tag + "-focus" + (o == Orientation::Upright ? "" : "-turned");
      renderBoth(r.app, r.t, name.c_str());
      if (o != Orientation::Upright) continue;
      for (const RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
        Screen sc;
        Surface s = sc.surface(mode);
        r.app.draw(s, r.t);
        const Rect f = r.app.focusRectOnScreen();
        Sheet zoom(f.w * kZ, f.h * kZ);
        zoom.blitZoom(s, f.x, f.y, f.w, f.h, 0, 0, kZ);
        CHECK(zoom.writeTo(name + "-cell-x4", mode));
      }
    }
  }
}

// Round 2: Clock as the test case for how the fill meets the outline.
// Each variant enlarged and 1:1, upright and inverted, a sheet of them, and
// the sampler build's launcher.
void test_clock_fill_variants() {
  using stipple_test::kIconBox;
  // Each variant differs from the reference, and from every other.
  std::vector<std::vector<uint8_t>> seen;
  for (const StippleVariant& v : kClockVariants) {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear(kWhite);
    drawClockVariant(s, v, 0, 0);
    for (const auto& o : seen) CHECK(o != sc.px);
    seen.push_back(sc.px);
  }
  // Flush, the owner's pick, is Proposed A's Clock now, pixel for pixel.
  {
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    sa.clear(kWhite);
    sb.clear(kWhite);
    drawClockVariant(sa, kClockVariants[1], 0, 0);
    stipple_test::StyleScope st(IconStyle::StippleA);
    drawAppIcon(sb, AppId::Clock, 0, 0);
    CHECK(a.px == b.px);
  }
  constexpr int kZ = 4, kSheetZ = 3, kGap = 24;
  const int bw = kIconBox.w, bh = kIconBox.h;
  if (testFamily == FontFamily::Classic) {
    Sheet sheet(kGap + kClockVariantCount * (bw * kSheetZ + kGap), kGap + 2 * (bh * kSheetZ + kGap));
    for (int i = 0; i < kClockVariantCount; ++i)
      for (const bool inv : {false, true}) {
        Screen sc;
        Surface s = sc.surface(RenderMode::Mono);
        s.clear(kWhite);
        drawClockVariant(s, kClockVariants[i], 0, 0);
        if (inv) s.invert(kIconBox);
        sheet.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, kGap + i * (bw * kSheetZ + kGap),
                       kGap + (inv ? 1 : 0) * (bh * kSheetZ + kGap), kSheetZ);
        Sheet big(bw * kZ, bh * kZ), one(bw, bh);
        big.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0, kZ);
        one.blit(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0);
        const std::string name = "icon-clock-v" + std::to_string(i + 1) + (inv ? "-inverted" : "");
        CHECK(big.writeTo(name + "-x4", RenderMode::Mono));
        CHECK(one.writeTo(name, RenderMode::Mono));
      }
    CHECK(sheet.writeTo("clock-fill-variants-sheet", RenderMode::Mono));
  }
  // The sampler build's launcher: the variants in the cells, labelled.
  setStippleSampler(true);
  {
    Rig r;
    renderBoth(r.app, r.t, "launcher-stipple-sampler");
    Settings t = testDefaults();
    t.orientation = t.lastTurned = Orientation::RightEdgeUp;
    Rig q(t);
    renderBoth(q.app, q.t, "launcher-stipple-sampler-turned");
  }
  setStippleSampler(false);
}

// Round 4: the picks, the icons as shipped. Each icon enlarged and 1:1,
// upright and inverted; Memos' three line mixes; a sheet; the launcher
// upright, turned and with Tasks focused, and the focused cell enlarged.
void test_icon_picks() {
  using stipple_test::kIconBox;
  CHECK(iconStyle() == IconStyle::Picks);
  constexpr int kZ = 4, kSheetZ = 3, kGap = 24;
  const int bw = kIconBox.w, bh = kIconBox.h;
  auto writeIcon = [&](const std::string& base, auto draw) {
    for (const bool inv : {false, true}) {
      Screen sc;
      Surface s = sc.surface(RenderMode::Mono);
      s.clear(kWhite);
      draw(s);
      if (inv) s.invert(kIconBox);
      Sheet big(bw * kZ, bh * kZ), one(bw, bh);
      big.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0, kZ);
      one.blit(s, kIconBox.x, kIconBox.y, bw, bh, 0, 0);
      const std::string name = base + (inv ? "-inverted" : "");
      CHECK(big.writeTo(name + "-x4", RenderMode::Mono));
      CHECK(one.writeTo(name, RenderMode::Mono));
    }
  };
  // The mixes differ from each other, and mix 0 is what Picks draws.
  {
    std::vector<std::vector<uint8_t>> seen;
    for (int m = 0; m < kMemosMixCount; ++m) {
      Screen sc;
      Surface s = sc.surface(RenderMode::Mono);
      s.clear(kWhite);
      drawMemosMix(s, m, 0, 0);
      for (const auto& o : seen) CHECK(o != sc.px);
      seen.push_back(sc.px);
    }
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear(kWhite);
    drawAppIcon(s, AppId::Memos, 0, 0);
    CHECK(sc.px == seen[0]);
  }
  if (testFamily == FontFamily::Classic) {
    for (const RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
      const int cellW = bw * kSheetZ + kGap, cellH = bh * kSheetZ + kGap;
      Sheet sheet(kGap + kAppCount * cellW, kGap + 2 * cellH);
      for (int i = 0; i < kAppCount; ++i)
        for (const bool inv : {false, true}) {
          Screen sc;
          Surface s = sc.surface(mode);
          s.clear(kWhite);
          drawAppIcon(s, kApps[i], 0, 0);
          if (inv) s.invert(kIconBox);
          sheet.blitZoom(s, kIconBox.x, kIconBox.y, bw, bh, kGap + i * cellW, kGap + (inv ? cellH : 0), kSheetZ);
        }
      CHECK(sheet.writeTo("icons-picks-sheet", mode));
    }
    for (const AppId id : kApps)
      writeIcon(std::string("icon-") + appKey(id) + "-picks", [&](Surface& s) { drawAppIcon(s, id, 0, 0); });
    for (int m = 0; m < kMemosMixCount; ++m)
      writeIcon("icon-memos-mix" + std::to_string(m + 1), [&](Surface& s) { drawMemosMix(s, m, 0, 0); });
  }
  {
    Rig r;
    renderBoth(r.app, r.t, "launcher-picks");
    Settings t = testDefaults();
    t.orientation = t.lastTurned = Orientation::RightEdgeUp;
    Rig q(t);
    renderBoth(q.app, q.t, "launcher-picks-turned");
  }
  {
    // Tasks is the ninth app: Go, then down twice to the third row.
    Rig r(navigatorAs());
    CHECK(nav(r, NavMove::Go) == Refresh::Fast && focusOf(r) == "1");
    CHECK(nav(r, NavMove::Down) == Refresh::Fast);
    CHECK(nav(r, NavMove::Down) == Refresh::Fast && focusOf(r) == "9");
    renderBoth(r.app, r.t, "launcher-picks-focus");
    for (const RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
      Screen sc;
      Surface s = sc.surface(mode);
      r.app.draw(s, r.t);
      const Rect f = r.app.focusRectOnScreen();
      Sheet zoom(f.w * kZ, f.h * kZ);
      zoom.blitZoom(s, f.x, f.y, f.w, f.h, 0, 0, kZ);
      CHECK(zoom.writeTo("launcher-picks-focus-cell-x4", mode));
    }
  }
}
