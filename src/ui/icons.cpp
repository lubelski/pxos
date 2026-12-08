#include "icons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "fonts.h"

namespace ui {

namespace {

// Every coordinate below is from the Figma frame "Launcher, page 1 of 2"
// (and "Page 2, after Down"), less the cell's top-left corner, so each icon
// draws in any cell. Strokes are 4 px, as drawn.
constexpr float kT = 4;

struct Pen {
  Surface& s;
  float ox, oy;
  void rr(float x, float y, float w, float h, float r, float t = kT) const {
    s.strokeRoundRect(ox + x, oy + y, w, h, Corners::all(r), t, kBlack);
  }
  void frr(float x, float y, float w, float h, float r, uint8_t tone = kBlack) const {
    s.fillRoundRect(ox + x, oy + y, w, h, Corners::all(r), tone);
  }
  void ring(float x, float y, float w, float h, float t = kT) const { s.strokeEllipse(ox + x, oy + y, w, h, t, kBlack); }
  void dot(float x, float y, float w, float h, uint8_t tone = kBlack) const {
    s.fillEllipse(ox + x, oy + y, w, h, tone);
  }
  void path(std::initializer_list<float> pts) const {
    float xy[16];
    int n = 0;
    for (auto it = pts.begin(); it != pts.end() && n < 16; ++it, ++n) xy[n] = *it + ((n & 1) ? oy : ox);
    s.polyline(xy, n / 2, kT, kBlack);
  }
};

}  // namespace

const char* appName(AppId id) {
  switch (id) {
    case AppId::Calc:
      return "Calc";
    case AppId::Clock:
      return "Clock";
    case AppId::Memos:
      return "Memos";
    case AppId::Prefs:
      return "Prefs";
    case AppId::Tasks:
      return "Tasks";
    case AppId::Timer:
      return "Timer";
    case AppId::Fonts:
      return "Fonts";
    case AppId::Sync:
      return "Sync";
    case AppId::Reader:
      return "Reader";
    case AppId::Datebook:
      return "Datebook";
  }
  return "";
}

const char* appTitle(AppId id) { return id == AppId::Prefs ? "Preferences" : appName(id); }

const char* appKey(AppId id) {
  switch (id) {
    case AppId::Calc:
      return "calc";
    case AppId::Clock:
      return "clock";
    case AppId::Memos:
      return "memos";
    case AppId::Prefs:
      return "prefs";
    case AppId::Tasks:
      return "tasks";
    case AppId::Timer:
      return "timer";
    case AppId::Fonts:
      return "fonts";
    case AppId::Sync:
      return "sync";
    case AppId::Reader:
      return "reader";
    case AppId::Datebook:
      return "datebook";
  }
  return "";
}

void drawAppIcon(Surface& s, AppId id, int cellX, int cellY) {
  const Pen p{s, static_cast<float>(cellX), static_cast<float>(cellY)};
  switch (id) {
    case AppId::Calc:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 6.19f);
      p.frr(41.53f, 25.34f, 30.94f, 12.38f, 2.06f);
      for (float y : {44.94f, 57.31f})
        for (float x : {41.53f, 52.88f, 64.22f}) p.frr(x, y, 8.25f, 8.25f, 1.03f);
      break;
    case AppId::Clock:
      p.ring(30.19f, 20.19f, 53.63f, 53.63f);
      p.path({57, 30.5f, 57, 47, 68.34f, 54.22f});
      break;
    case AppId::Memos:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
      p.path({43.59f, 34.63f, 70.4f, 34.63f});
      p.path({43.59f, 47, 70.4f, 47});
      p.path({43.59f, 59.38f, 61.12f, 59.38f});
      break;
    case AppId::Prefs:
      for (float x : {40.5f, 57.0f, 73.5f}) p.path({x, 22.25f, x, 71.75f});
      p.dot(33.28f, 48.03f, 14.44f, 14.44f);
      p.dot(49.78f, 25.34f, 14.44f, 14.44f);
      p.dot(66.28f, 54.22f, 14.44f, 14.44f);
      break;
    case AppId::Tasks:
      p.rr(32.25f, 22.25f, 49.5f, 49.5f, 8.25f);
      p.path({42.56f, 47, 52.87f, 58.35f, 72.47f, 35.66f});
      break;
    case AppId::Timer:
      p.path({38.44f, 20.19f, 75.57f, 20.19f, 38.44f, 73.82f, 75.57f, 73.82f, 38.44f, 20.19f});
      break;
    case AppId::Fonts:
      // "Aa", as a font menu's sample: a capital A, its bar, and a small a
      // standing on the same baseline, in the icons' 4 px strokes.
      p.path({30.5f, 72, 45, 22.5f, 59.5f, 72});
      p.path({35.75f, 56, 54.25f, 56});
      p.ring(61, 47.5f, 21, 26.5f);
      p.path({80, 46, 80, 72});
      break;
    case AppId::Sync:
      drawSyncArrows(s, cellX + 57.0f, cellY + 47.0f, 23.0f, kT, kBlack);
      break;
    case AppId::Reader:
      // An open book seen from above: two pages from the spine, each a
      // little lower at its outer edge, with two lines of text on each.
      p.path({57, 29, 47.5f, 24, 31, 24, 31, 67, 47.5f, 67, 57, 72, 57, 29});
      p.path({57, 29, 66.5f, 24, 83, 24, 83, 67, 66.5f, 67, 57, 72});
      p.path({37.5f, 37, 50.5f, 37});
      p.path({37.5f, 48, 50.5f, 48});
      p.path({63.5f, 37, 76.5f, 37});
      p.path({63.5f, 48, 76.5f, 48});
      break;
    case AppId::Datebook:
      // A page of a desk calendar: its two rings at the top, the band under
      // them, and one day marked, in the icons' 4 px strokes.
      p.rr(32.25f, 25.25f, 49.5f, 46.5f, 6.19f);
      p.path({32.25f, 37.5f, 81.75f, 37.5f});
      p.path({45, 19, 45, 31});
      p.path({69, 19, 69, 31});
      p.frr(60.5f, 50, 11, 11, 1.03f);
      break;
  }
}

void drawSyncArrows(Surface& s, float cx, float cy, float r, float t, uint8_t tone) {
  // Two arcs of 140 degrees, one over the top and one under, each ending
  // in an open arrowhead pointing on round the circle.
  constexpr float kPi = 3.14159265f;
  for (int half = 0; half < 2; ++half) {
    const float a0 = (half == 0 ? 200.0f : 20.0f) * kPi / 180, a1 = a0 + 140.0f * kPi / 180;
    constexpr int kSteps = 24;
    float pts[2 * (kSteps + 1)];
    for (int i = 0; i <= kSteps; ++i) {
      const float a = a0 + (a1 - a0) * i / kSteps;
      pts[2 * i] = cx + r * std::cos(a);
      pts[2 * i + 1] = cy + r * std::sin(a);
    }
    s.polyline(pts, kSteps + 1, t, tone);
    // The head at the arc's end: two strokes back from the tip, either
    // side of the way it travels.
    const float tipX = pts[2 * kSteps], tipY = pts[2 * kSteps + 1];
    const float dx = -std::sin(a1), dy = std::cos(a1);  // the way round, at the tip
    const float nx = std::cos(a1), ny = std::sin(a1);   // outward
    const float len = r * 0.45f;
    const float head[] = {tipX - dx * len + nx * len * 0.7f, tipY - dy * len + ny * len * 0.7f, tipX, tipY,
                          tipX - dx * len - nx * len * 0.7f, tipY - dy * len - ny * len * 0.7f};
    s.polyline(head, 3, t, tone);
  }
}

// The device bar's icons, from the design. They were drawn for v0.1's bar,
// centered on y 760; each is moved by the distance from its v0.1 center to
// (cx, cy), so the bar can put them anywhere, upright.
constexpr float kBarIconY = 760;

void drawChevron(Surface& s, float cx, float cy, Arrow a, uint8_t tone) {
  // The point and the two ends, drawn for Up and turned to `a`.
  const float along = a == Arrow::Up || a == Arrow::Left ? -1.0f : 1.0f;  // toward the point
  const bool across = a == Arrow::Left || a == Arrow::Right;
  float pts[6] = {-7, -3.5f * along, 0, 3.5f * along, 7, -3.5f * along};
  for (int i = 0; i < 3; ++i) {
    const float u = pts[2 * i], v = pts[2 * i + 1];
    pts[2 * i] = cx + (across ? v : u);
    pts[2 * i + 1] = cy + (across ? u : v);
  }
  s.polyline(pts, 3, 3, tone);
}

namespace {

// Where the Keyboard icon's chevron is centered: 4 px past the keyboard's
// edge on the side it points to. The keyboard itself never moves.
constexpr float kKeyboardChevronGap = 4, kChevronHalfDepth = 3.5f;
void keyboardChevronCenter(float cx, float cy, Arrow a, float& x, float& y) {
  // The keyboard's edges, from (cx, cy): its outline is 37.5 x 21.25,
  // 18.75 either side and from 10 above to 11.25 below.
  constexpr float kOut = kKeyboardChevronGap + kChevronHalfDepth;
  x = cx;
  y = cy;
  switch (a) {
    case Arrow::Up:
      y = cy - 10 - kOut;
      break;
    case Arrow::Down:
      y = cy + 11.25f + kOut;
      break;
    case Arrow::Left:
      x = cx - 18.75f - kOut;
      break;
    case Arrow::Right:
      x = cx + 18.75f + kOut;
      break;
  }
}

}  // namespace

Rect keyboardChevronBox(float cx, float cy, Arrow a) {
  // The chevron reaches 8.5 px across and 5 px along from its center, with
  // its strokes' round ends; a pixel more each way for their soft edge.
  float x, y;
  keyboardChevronCenter(cx, cy, a, x, y);
  const bool across = a == Arrow::Left || a == Arrow::Right;
  const float hw = across ? 6 : 9.5f, hh = across ? 9.5f : 6;
  const int x0 = static_cast<int>(std::floor(x - hw)), y0 = static_cast<int>(std::floor(y - hh));
  const int x1 = static_cast<int>(std::ceil(x + hw)), y1 = static_cast<int>(std::ceil(y + hh));
  return {x0, y0, x1 - x0, y1 - y0};
}

void drawKeyboardIcon(Surface& s, float cx, float cy, Orientation held, bool open) {
  // The keyboard, 37.5 x 21.25 as the design drew it, always at the same
  // place around (cx, cy), open or closed, held any way (owner's direction,
  // 2026-11-30: "minimize jumpiness"). Only while it is open is there a
  // chevron, saying it will close: "no chevron saying to extend the
  // keyboard. chevron appears to 'retract'" (owner, 2026-11-30).
  const float d = cx - 300, e = cy - kBarIconY;
  s.strokeRoundRect(281.25f + d, 750 + e, 37.5f, 21.25f, Corners::all(3.13f), 3, kWhite);
  for (float y : {753.75f, 759.38f})
    for (float x : {285.63f, 291.88f, 298.13f, 304.38f, 310.63f})
      s.fillRoundRect(x + d, y + e, 3.75f, 3.75f, Corners::all(0.63f), kWhite);
  s.fillRoundRect(291.25f + d, 765.63f + e, 17.5f, 2.5f, Corners::all(0), kWhite);
  if (!open) return;
  const Arrow toward = keyboardCloseArrow(held);
  float x, y;
  keyboardChevronCenter(cx, cy, toward, x, y);
  drawChevron(s, x, y, toward);
}

void drawUpIcon(Surface& s, float cx, float cy) {
  const float e = cy - kBarIconY;
  s.fillTriangle(cx, 750 + e, cx + 18, 772 + e, cx - 18, 772 + e, kWhite);
}
void drawDownIcon(Surface& s, float cx, float cy) {
  const float e = cy - kBarIconY;
  s.fillTriangle(cx - 18, 750 + e, cx + 18, 750 + e, cx, 772 + e, kWhite);
}
void drawScrollIcon(Surface& s, float cx, float cy) {
  const float e = cy - kBarIconY;
  s.fillTriangle(cx, 740 + e, cx + 13, 756 + e, cx - 13, 756 + e, kWhite);
  s.fillTriangle(cx - 13, 764 + e, cx + 13, 764 + e, cx, 780 + e, kWhite);
}

namespace {

constexpr float kPi = 3.14159265f;

// The redrawn bar icons (Figma page "Prefs index", rows 4a, 4c and 4d) are
// given in the design's 80 x 80 slot at 1:1, (40, 40) its middle, where
// their 3 px strokes are centered on whole coordinates. Each is drawn half
// a pixel right of and below that, so a stroke's edges fall on whole
// pixels and stay crisp in Mono. `mirror` draws it left for right, about
// the slot's middle.
struct SlotPen {
  Surface& s;
  float ox, oy;
  bool mirror;
  SlotPen(Surface& surface, float cx, float cy, bool m = false)
      : s(surface), ox(cx - 40 + 0.5f), oy(cy - 40 + 0.5f), mirror(m) {}
  float x(float fx) const { return ox + (mirror ? 80 - fx : fx); }
  float y(float fy) const { return oy + fy; }
  // The box from (x0, y0) to (x1, y1), left and right as drawn.
  void box(float x0, float x1, float& left, float& w) const {
    left = std::min(x(x0), x(x1));
    w = std::fabs(x(x1) - x(x0));
  }
  Corners corners(Corners c) const { return mirror ? Corners{c.tr, c.tl, c.bl, c.br} : c; }
  // A 3 px outline centered on the box from (x0, y0) to (x1, y1), its
  // corners of radius r there.
  void stroke(float x0, float y0, float x1, float y1, float r, uint8_t tone) const {
    float left, w;
    box(x0, x1, left, w);
    s.strokeRoundRect(left - 1.5f, y(y0) - 1.5f, w + 3, y1 - y0 + 3, Corners::all(r + 1.5f), 3, tone);
  }
  // The box from (x0, y0) to (x1, y1) filled, these being its outer edges.
  void fill(float x0, float y0, float x1, float y1, Corners r, uint8_t tone) const {
    float left, w;
    box(x0, x1, left, w);
    s.fillRoundRect(left, y(y0), w, y1 - y0, corners(r), tone);
  }
  // The same outline as dots, for Mono, which has no gray: a 3 px square
  // at each corner and about every 6 px between, as the design's Mono
  // drawing dots it.
  void dots(float x0, float y0, float x1, float y1, uint8_t tone) const {
    auto dot = [&](float fx, float fy) {
      const int px = static_cast<int>(std::floor(x(std::round(fx)) - 1.5f + 0.5f));
      const int py = static_cast<int>(std::floor(y(std::round(fy)) - 1.5f + 0.5f));
      s.fill({px, py, 3, 3}, tone);
    };
    auto side = [&](float ax, float ay, float bx, float by) {
      const float len = std::fabs(bx - ax) + std::fabs(by - ay);
      const int n = std::max(1, static_cast<int>(std::lround(len / 6)));
      for (int i = 0; i < n; ++i) dot(ax + (bx - ax) * i / n, ay + (by - ay) * i / n);
    };
    side(x0, y0, x1, y0);
    side(x1, y0, x1, y1);
    side(x1, y1, x0, y1);
    side(x0, y1, x0, y0);
  }
  void line(float x0, float y0, float x1, float y1, uint8_t tone = kWhite) const {
    s.line(x(x0), y(y0), x(x1), y(y1), 3, tone);
  }
};

}  // namespace

void drawFullRefreshIcon(Surface& s, float cx, float cy) {
  // The screen caught mid-flash (design row 4c, "the flash"): a page 32 x
  // 40, its top-left half solid and the rest still showing three lines.
  const SlotPen p(s, cx, cy);
  p.s.fillTriangle(p.x(24), p.y(20), p.x(56), p.y(20), p.x(24), p.y(60), kWhite);
  p.stroke(24, 20, 56, 60, 3, kWhite);
  p.line(43, 42, 51, 42);
  p.line(38, 48, 51, 48);
  p.line(33, 54, 51, 54);
}

void drawRotationIcon(Surface& s, float cx, float cy, Orientation held, Orientation to) {
  // The screen it will become (design row 4a): the next orientation solid,
  // its bar edge an 11 px band, over the outline of the one held now,
  // faint, the two sharing their lower-left corner. Upright and right edge
  // up as drawn; right edge down the mirror image, its band on the left.
  const SlotPen p(s, cx, cy, held == Orientation::RightEdgeDown || to == Orientation::RightEdgeDown);
  // Outlines' centers: tall 20 x 36, wide 36 x 20.
  struct Box {
    float x0, y0, x1, y1;
  };
  constexpr Box kTall = {22, 22, 42, 58}, kWide = {22, 38, 58, 58};
  const bool nextTall = !turned(to);
  const Box now = nextTall ? kWide : kTall, next = nextTall ? kTall : kWide;
  // Gray4 draws the faint outline light gray, the design's #8c8c8c at the
  // panel's nearest level; Mono dots it.
  if (s.gray()) {
    p.stroke(now.x0, now.y0, now.x1, now.y1, 2, kLight);
  } else {
    p.dots(now.x0, now.y0, now.x1, now.y1, kWhite);
  }
  p.fill(next.x0 - 1.5f, next.y0 - 1.5f, next.x1 + 1.5f, next.y1 + 1.5f, Corners::all(3.5f), kBlack);
  p.stroke(next.x0, next.y0, next.x1, next.y1, 2, kWhite);
  constexpr float kBand = 13;  // from the outline's outer edge
  if (nextTall) {  // upright: the bar along the bottom
    p.fill(next.x0 - 1.5f, next.y1 + 1.5f - kBand, next.x1 + 1.5f, next.y1 + 1.5f, {0, 0, 3.5f, 3.5f}, kWhite);
  } else {  // turned: the bar at the side, right as drawn
    p.fill(next.x1 + 1.5f - kBand, next.y0 - 1.5f, next.x1 + 1.5f, next.y1 + 1.5f, {0, 3.5f, 3.5f, 0}, kWhite);
  }
}

void drawHomeIcon(Surface& s, float cx, float cy) {
  // The launcher's grid under a small roof (design row R2-3, "Proposed A:
  // a light roof, 2 px"), the drawing's own size, in the design's 80 x 80
  // slot with (40, 40) its middle: a 2 px roof over three tiles across and
  // two down, each a 10 x 10 ring of 3 px with 2 px corners, 13 px apart.
  // The same held any way, as the other icons that picture a thing
  // (owner, 2026-11-30: "it's the same 'arrow' whether it's rotated or
  // not. just use your propsal A icon"). The strokes' edges fall on whole
  // pixels as drawn, so no half-pixel shift.
  const float ox = cx - 40, oy = cy - 40;
  const float roof[] = {ox + 20, oy + 32, ox + 40, oy + 22, ox + 60, oy + 32};
  s.polyline(roof, 3, 2, kWhite);
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 3; ++c) s.strokeRoundRect(ox + 22 + 13 * c, oy + 36 + 13 * r, 10, 10, Corners::all(2), 3, kWhite);
}

void drawMenuIcon(Surface& s, float cx, float cy) {
  // The menu bar and its list (design row 4d): a solid bar across the top,
  // and a list hanging from it with three lines, meeting the bar in one
  // line as the menus' dropdowns do.
  const SlotPen p(s, cx, cy);
  p.fill(14.5f, 20.5f, 65.5f, 31.5f, Corners::all(2.5f), kWhite);
  const float list[] = {p.x(22), p.y(30), p.x(22), p.y(57), p.x(47), p.y(57), p.x(47), p.y(30)};
  s.polyline(list, 4, 3, kWhite);
  p.line(27, 38, 42, 38);
  p.line(27, 44, 42, 44);
  p.line(27, 50, 37, 50);
}

void drawLightIcon(Surface& s, float cx, float cy) {
  // A ring of radius 7 and eight rays from 11 to 16 px out, 3 px strokes,
  // white on the bar. Original drawing, about 32 px like the others.
  s.strokeEllipse(cx - 8.5f, cy - 8.5f, 17, 17, 3, kWhite);
  for (int i = 0; i < 8; ++i) {
    const float a = i * kPi / 4;
    const float c = std::cos(a), sn = std::sin(a);
    s.line(cx + 12 * c, cy + 12 * sn, cx + 16 * c, cy + 16 * sn, 3, kWhite);
  }
}

void drawEscIcon(Surface& s, float cx, float cy) {
  // A 2 px shaft from lower right to upper left, 26 px across, and an open
  // head of two 11 px strokes along the edges at the tip. Original drawing.
  const float h = 10;  // half the shaft's run on each axis
  const float tx = cx - h, ty = cy - h;
  s.line(cx + h, cy + h, tx, ty, 2, kWhite);
  const float head[] = {tx + 11, ty, tx, ty, tx, ty + 11};
  s.polyline(head, 3, 2, kWhite);
}

void drawNavigatorIcon(Surface& s, float cx, float cy) {
  // The triangles 9 px deep and 16 across, their points 33 px from the
  // middle; the ring 20 px across in 3 px strokes (the round 2 drawing).
  constexpr float kTip = 33, kDeep = 9, kHalf = 8;
  s.fillTriangle(cx, cy - kTip, cx + kHalf, cy - kTip + kDeep, cx - kHalf, cy - kTip + kDeep, kWhite);
  s.fillTriangle(cx - kHalf, cy + kTip - kDeep, cx + kHalf, cy + kTip - kDeep, cx, cy + kTip, kWhite);
  s.fillTriangle(cx - kTip, cy, cx - kTip + kDeep, cy - kHalf, cx - kTip + kDeep, cy + kHalf, kWhite);
  s.fillTriangle(cx + kTip, cy, cx + kTip - kDeep, cy + kHalf, cx + kTip - kDeep, cy - kHalf, kWhite);
  s.strokeEllipse(cx - 10, cy - 10, 20, 20, 3, kWhite);
}

// The keyboard's icons. Original drawings, not taken from a font. Each is
// a few 3 px strokes around (cx, cy); callers put (cx, cy) on a pixel's
// center, so the straight strokes cover whole pixels and stay crisp in Mono.
constexpr float kKeyStroke = 3;

void drawShiftKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  const float arrow[] = {cx,     cy - 13, cx + 13, cy,      cx + 6, cy,     cx + 6,
                         cy + 12, cx - 6,  cy + 12, cx - 6,  cy,     cx - 13, cy,
                         cx,     cy - 13};
  s.polyline(arrow, 8, kKeyStroke, tone);
}

void drawDeleteKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  const float key[] = {cx - 17, cy, cx - 7, cy - 11, cx + 16, cy - 11, cx + 16, cy + 11, cx - 7, cy + 11, cx - 17, cy};
  s.polyline(key, 6, kKeyStroke, tone);
  s.line(cx - 1, cy - 5, cx + 9, cy + 5, kKeyStroke, tone);
  s.line(cx - 1, cy + 5, cx + 9, cy - 5, kKeyStroke, tone);
}

void drawReturnKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  const float stem[] = {cx + 14, cy - 12, cx + 14, cy + 4, cx - 13, cy + 4};
  s.polyline(stem, 3, kKeyStroke, tone);
  const float head[] = {cx - 5, cy - 4, cx - 13, cy + 4, cx - 5, cy + 12};
  s.polyline(head, 3, kKeyStroke, tone);
}

void drawSpaceKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  const float box[] = {cx - 17, cy - 4, cx - 17, cy + 5, cx + 17, cy + 5, cx + 17, cy - 4};
  s.polyline(box, 4, kKeyStroke, tone);
}

void drawTabKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  s.line(cx - 15, cy, cx + 8, cy, kKeyStroke, tone);
  const float head[] = {cx + 1, cy - 7, cx + 8, cy, cx + 1, cy + 7};
  s.polyline(head, 3, kKeyStroke, tone);
  s.line(cx + 14, cy - 9, cx + 14, cy + 9, kKeyStroke, tone);
}

int drawBattery(Surface& s, int x, int percent, bool charging, int mid) {
  s.strokeRoundRect(x, mid - 12, 44, 24, Corners::all(4), 3, kBlack);
  s.fill({x + 44, mid - 6, 5, 12}, kBlack);
  const int bars = batteryBars(percent);
  if (bars < 0) {
    // Not known: an empty outline with a question mark, never a level.
    s.textCentered(fonts::kBold, x + 3, 38, mid - fonts::kBold.lineHeight / 2, "?", kBlack);
  } else if (bars > 0) {
    // The fill, a quarter at a time across the 32 px inside the outline's
    // 3 px gap: three quarters is the design's drawing.
    s.fill({x + 6, mid - 6, 8 * bars, 12}, kBlack);
  }
  if (!charging) return x + 49;
  // Charging: a lightning bolt after the tip, 14 x 22, apart from the
  // fill so it reads at any level.
  const float cx = x + 61, cy = static_cast<float>(mid);
  const float p[12] = {cx + 4, cy - 11, cx - 7, cy + 2, cx, cy + 2, cx - 4, cy + 11, cx + 7, cy - 2, cx, cy - 2};
  s.fillTriangle(p[0], p[1], p[2], p[3], p[4], p[5], kBlack);
  s.fillTriangle(p[0], p[1], p[4], p[5], p[10], p[11], kBlack);
  s.fillTriangle(p[4], p[5], p[6], p[7], p[8], p[9], kBlack);
  s.fillTriangle(p[4], p[5], p[8], p[9], p[10], p[11], kBlack);
  return x + 68;
}

void formatBattery(int percent, bool charging, char* out, size_t len) {
  if (percent < 0) {
    std::snprintf(out, len, "%s", charging ? "Charging" : "Unknown");
  } else {
    std::snprintf(out, len, charging ? "%d%%, charging" : "%d%%", percent);
  }
}

}  // namespace ui
