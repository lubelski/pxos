#include "icons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "fonts.h"

#ifndef X4_UI_STIPPLE_ICONS
#define X4_UI_STIPPLE_ICONS 3
#endif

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
  void path(std::initializer_list<float> pts, float t = kT, uint8_t tone = kBlack) const {
    float xy[16];
    int n = 0;
    for (auto it = pts.begin(); it != pts.end() && n < 16; ++it, ++n) xy[n] = *it + ((n & 1) ? oy : ox);
    s.polyline(xy, n / 2, t, tone);
  }
  // A solid mark drawn over a stippled part: first a white edge a pixel
  // wide all round it, so the mark keeps its outline against the dots.
  void haloPath(std::initializer_list<float> pts) const {
    path(pts, kT + 2 * kHalo, kWhite);
    path(pts);
  }
  void haloDot(float x, float y, float w, float h) const {
    dot(x - kHalo, y - kHalo, w + 2 * kHalo, h + 2 * kHalo, kWhite);
    dot(x, y, w, h);
  }
  void haloBox(float x, float y, float w, float h, float r) const {
    frr(x - kHalo, y - kHalo, w + 2 * kHalo, h + 2 * kHalo, r + kHalo, kWhite);
    frr(x, y, w, h, r);
  }
  // The stipple, whole pixels, the screen's phase (Surface::checker()).
  void grayBox(float x, float y, float w, float h, float r) const {
    uint8_t a, b;
    stippleTones(s, a, b);
    s.checkerRoundRect(ox + x, oy + y, w, h, r, a, b);
  }
  void grayOval(float x, float y, float w, float h) const {
    uint8_t a, b;
    stippleTones(s, a, b);
    s.checkerEllipse(ox + x, oy + y, w, h, a, b);
  }
  void grayShape(std::initializer_list<float> pts) const {
    float xy[32];
    int n = 0;
    for (auto it = pts.begin(); it != pts.end() && n < 32; ++it, ++n) xy[n] = *it + ((n & 1) ? oy : ox);
    grayShape(xy, n / 2);
  }
  void grayShape(const float* xy, int n) const {  // xy already in the surface's coordinates
    uint8_t a, b;
    stippleTones(s, a, b);
    s.checkerPolygon(xy, n, a, b);
  }
  // A stroked shape's inside, flush with its stroke: where an outline's
  // stipple goes. For a box drawn with rr().
  void grayInside(float x, float y, float w, float h, float r) const {
    constexpr float in = kFlush;
    grayBox(x + in, y + in, w - 2 * in, h - 2 * in, std::max(0.0f, r - in));
  }
  // A 4 px stroke of stipple, as path() draws a solid one: the line from
  // (x0, y0) to (x1, y1), straight across or down, its ends square.
  void grayBar(float x0, float y0, float x1, float y1) const {
    const float h = kT / 2;
    grayBox(std::min(x0, x1) - h, std::min(y0, y1) - h, std::fabs(x1 - x0) + kT, std::fabs(y1 - y0) + kT, 0);
  }

  static constexpr float kHalo = 1;
  // How far a gray area starts inside a stroke's outer edge (a box's,
  // kFlush) or its middle line (a path's, kFlushPath): half a pixel short
  // of the stroke's inner edge, so the stroke, drawn after, covers the
  // gray's edge and no white is left between them (owner's choice, round
  // 2, "Flush": "clock #2 is a solid winner"). Round 1 left a pixel of
  // white there (kT + kHalo).
  static constexpr float kFlush = kT - 0.5f;
  static constexpr float kFlushPath = kT / 2 - 0.5f;
};

// The polygon through `in`'s n points with every edge moved `d` px toward
// its inside, the corners where the moved edges meet: the inside of a
// shape outlined by a path() round those points, less the stroke's half
// (flush, Pen::kFlushPath). Offsets by (ox, oy) as it goes. n at most 16.
int insetPolygon(const float* in, int n, float d, float ox, float oy, float* out) {
  float area = 0;
  for (int i = 0; i < n; ++i) {
    const int j = (i + 1) % n;
    area += in[2 * i] * in[2 * j + 1] - in[2 * j] * in[2 * i + 1];
  }
  const float side = area > 0 ? 1.0f : -1.0f;  // which hand the inside is on
  struct Line {
    float px, py, dx, dy;
  };
  Line lines[16];
  for (int i = 0; i < n; ++i) {
    const int j = (i + 1) % n;
    float dx = in[2 * j] - in[2 * i], dy = in[2 * j + 1] - in[2 * i + 1];
    const float len = std::sqrt(dx * dx + dy * dy);
    dx /= len;
    dy /= len;
    // The inward normal: left of the way round for a clockwise (on screen,
    // y down, area > 0) outline.
    const float nx = -dy * side, ny = dx * side;
    lines[i] = {in[2 * i] + nx * d, in[2 * i + 1] + ny * d, dx, dy};
  }
  for (int i = 0; i < n; ++i) {
    const Line& a = lines[(i + n - 1) % n];
    const Line& b = lines[i];
    const float den = a.dx * b.dy - a.dy * b.dx;
    float x = b.px, y = b.py;
    if (std::fabs(den) > 1e-4f) {
      const float t = ((b.px - a.px) * b.dy - (b.py - a.py) * b.dx) / den;
      x = a.px + a.dx * t;
      y = a.py + a.dy * t;
    }
    out[2 * i] = x + ox;
    out[2 * i + 1] = y + oy;
  }
  return n;
}

IconStyle gIconStyle = static_cast<IconStyle>(X4_UI_STIPPLE_ICONS);

}  // namespace

bool gStippleSampler = X4_UI_STIPPLE_SAMPLER != 0;
bool stippleSampler() { return gStippleSampler; }
void setStippleSampler(bool on) { gStippleSampler = on; }

void setIconStyle(IconStyle style) { gIconStyle = style; }
IconStyle iconStyle() { return gIconStyle; }

void stippleTones(const Surface& s, uint8_t& a, uint8_t& b) {
  if (s.gray()) {
    a = b = kLight;
  } else {
    a = kBlack;
    b = kWhite;
  }
}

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
    case AppId::Drive:
      return "Drive";
    case AppId::Files:
      return "Files";
    case AppId::Browser:
      return "Browser";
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
    case AppId::Drive:
      return "drive";
    case AppId::Files:
      return "files";
    case AppId::Browser:
      return "browser";
  }
  return "";
}

namespace {

// Drive's card (drawDriveMark): a memory card 44 x 56 px with its top-right
// corner cut, three contacts along its top, and the label below them gray
// when `gray`, flush to the outline. In the cell's coordinates, centered on
// (57, 47).
void drawDriveCard(const Pen& p, bool gray) {
  constexpr float kL = 35, kR = 79, kTop = 19, kBottom = 75, kCut = 14, kLabel = 45;
  if (gray)
    p.grayBox(kL + Pen::kFlushPath, kLabel, kR - kL - 2 * Pen::kFlushPath, kBottom - Pen::kFlushPath - kLabel, 0);
  p.path({kL, kTop, kR - kCut, kTop, kR, kTop + kCut, kR, kBottom, kL, kBottom, kL, kTop});
  for (float x : {42.0f, 50.0f, 58.0f}) p.frr(x, kTop + 7, 4, 12, 0);
}

// Browser's globe: its outline, a meridian and the equator, and the
// meridian's inside gray when `gray`.
void drawBrowserGlobe(const Pen& p, bool gray) {
  if (gray) p.grayOval(47.5f + Pen::kFlush, 22.5f + Pen::kFlush, 19 - 2 * Pen::kFlush, 49 - 2 * Pen::kFlush);
  p.ring(32.5f, 22.5f, 49, 49);
  p.ring(47.5f, 22.5f, 19, 49);
  p.path({32.5f, 47, 81.5f, 47});
}

// Files' folder, its inside gray when `gray`.
void drawFilesFolder(const Pen& p, bool gray) {
  if (gray) {
    const float outline[] = {31, 67, 31, 29, 36, 25, 49, 25, 55, 32, 83, 32, 83, 67};
    float xy[14];
    insetPolygon(outline, 7, Pen::kFlushPath, p.ox, p.oy, xy);
    p.grayShape(xy, 7);
  }
  p.path({31, 67, 31, 29, 36, 25, 49, 25, 55, 32, 83, 32, 83, 67, 31, 67});
}

}  // namespace

void drawDriveMark(Surface& s, int cx, int cy, bool gray) {
  drawDriveCard(Pen{s, static_cast<float>(cx - 57), static_cast<float>(cy - 47)}, gray);
}

namespace {

// The stippled icons, a design round (docs/launcher.md#stippled-icons).
// Each draws its gray part first, then its strokes over it. The gray runs
// flush to an outline (Pen::kFlush), and a solid mark that sits on the
// gray gets a white edge a pixel wide (Pen::halo...). `b` is the second proposal.
void drawStippledIcon(const Pen& p, AppId id, bool b) {
  switch (id) {
    case AppId::Calc:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 6.19f);
      if (!b) {
        // A: the display gray, the keys solid.
        p.grayBox(41.53f, 25.34f, 30.94f, 12.38f, 2.06f);
        for (float y : {44.94f, 57.31f})
          for (float x : {41.53f, 52.88f, 64.22f}) p.frr(x, y, 8.25f, 8.25f, 1.03f);
      } else {
        // B: the case's face gray, the display and keys solid on it.
        p.grayInside(34.31f, 18.13f, 45.38f, 57.75f, 6.19f);
        p.haloBox(41.53f, 25.34f, 30.94f, 12.38f, 2.06f);
        for (float y : {44.94f, 57.31f})
          for (float x : {41.53f, 52.88f, 64.22f}) p.haloBox(x, y, 8.25f, 8.25f, 1.03f);
      }
      return;
    case AppId::Clock: {
      constexpr float kX = 30.19f, kY = 20.19f, kD = 53.63f, kIn = Pen::kFlush;
      if (!b) {
        // A: the face gray, the hands solid on it.
        p.grayOval(kX + kIn, kY + kIn, kD - 2 * kIn, kD - 2 * kIn);
      } else {
        // B: the face white, the time from twelve round to the long hand
        // gray, a wedge.
        constexpr float kPi = 3.14159265f;
        const float cx = p.ox + 57, cy = p.oy + 47, r = kD / 2 - kIn;
        const float a0 = -kPi / 2, a1 = std::atan2(54.22f - 47, 68.34f - 57);
        float xy[32];
        xy[0] = cx;
        xy[1] = cy;
        constexpr int kSteps = 14;
        for (int i = 0; i <= kSteps; ++i) {
          const float a = a0 + (a1 - a0) * i / kSteps;
          xy[2 + 2 * i] = cx + r * std::cos(a);
          xy[3 + 2 * i] = cy + r * std::sin(a);
        }
        p.grayShape(xy, kSteps + 2);
      }
      p.ring(kX, kY, kD, kD);
      p.haloPath({57, 30.5f, 57, 47, 68.34f, 54.22f});
      return;
    }
    case AppId::Memos:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
      if (!b) {
        // A: the page gray, its lines solid.
        p.grayInside(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
        p.haloPath({43.59f, 34.63f, 70.4f, 34.63f});
        p.haloPath({43.59f, 47, 70.4f, 47});
        p.haloPath({43.59f, 59.38f, 61.12f, 59.38f});
      } else {
        // B: the page white, its lines gray, as pencil.
        p.grayBar(43.59f, 34.63f, 70.4f, 34.63f);
        p.grayBar(43.59f, 47, 70.4f, 47);
        p.grayBar(43.59f, 59.38f, 61.12f, 59.38f);
      }
      return;
    case AppId::Prefs: {
      // The sliders' knobs, centers (x, y), 14.44 px across.
      constexpr float kX[] = {40.5f, 57.0f, 73.5f}, kY[] = {55.25f, 32.56f, 61.44f}, kR = 7.22f;
      for (int i = 0; i < 3; ++i) {
        if (!b) {
          // A: the tracks gray, the knobs solid.
          p.grayBar(kX[i], 22.25f, kX[i], 71.75f);
        } else {
          // B: each track solid below its knob, gray above: a level.
          p.grayBar(kX[i], 22.25f, kX[i], kY[i]);
          p.path({kX[i], kY[i], kX[i], 71.75f});
        }
        p.haloDot(kX[i] - kR, kY[i] - kR, 2 * kR, 2 * kR);
      }
      return;
    }
    case AppId::Tasks:
      // One proposal: the box gray, the tick solid on it.
      p.grayInside(32.25f, 22.25f, 49.5f, 49.5f, 8.25f);
      p.rr(32.25f, 22.25f, 49.5f, 49.5f, 8.25f);
      p.haloPath({42.56f, 47, 52.87f, 58.35f, 72.47f, 35.66f});
      return;
    case AppId::Timer: {
      // The sand: A in the upper bulb, still to run; B in the lower, run
      // out. Each bulb is a triangle with its point at the waist.
      const float upper[] = {38.44f, 20.19f, 75.57f, 20.19f, 57.0f, 47.0f};
      const float lower[] = {57.0f, 47.0f, 75.57f, 73.82f, 38.44f, 73.82f};
      float xy[6];
      insetPolygon(b ? lower : upper, 3, Pen::kFlushPath, p.ox, p.oy, xy);
      p.grayShape(xy, 3);
      p.path({38.44f, 20.19f, 75.57f, 20.19f, 38.44f, 73.82f, 75.57f, 73.82f, 38.44f, 20.19f});
      return;
    }
    case AppId::Reader: {
      // A: the pages gray, the lines solid on them; B: the pages white,
      // the lines gray.
      if (!b) {
        const float left[] = {57, 29, 47.5f, 24, 31, 24, 31, 67, 47.5f, 67, 57, 72};
        const float right[] = {57, 29, 57, 72, 66.5f, 67, 83, 67, 83, 24, 66.5f, 24};
        float xy[12];
        insetPolygon(left, 6, Pen::kFlushPath, p.ox, p.oy, xy);
        p.grayShape(xy, 6);
        insetPolygon(right, 6, Pen::kFlushPath, p.ox, p.oy, xy);
        p.grayShape(xy, 6);
      }
      p.path({57, 29, 47.5f, 24, 31, 24, 31, 67, 47.5f, 67, 57, 72, 57, 29});
      p.path({57, 29, 66.5f, 24, 83, 24, 83, 67, 66.5f, 67, 57, 72});
      for (float y : {37.0f, 48.0f})
        for (float x : {37.5f, 63.5f}) {
          if (!b) {
            p.haloPath({x, y, x + 13, y});
          } else {
            p.grayBar(x, y, x + 13, y);
          }
        }
      return;
    }
    case AppId::Datebook:
      if (!b) {
        // A: the band under the rings gray.
        p.grayBox(32.25f + Pen::kFlush, 25.25f + Pen::kFlush, 49.5f - 2 * Pen::kFlush,
                  37.5f - Pen::kFlushPath - (25.25f + Pen::kFlush), 0);
      } else {
        // B: the page under the band gray, the marked day solid on it.
        p.grayInside(32.25f, 25.25f, 49.5f, 46.5f, 6.19f);
        p.frr(32.25f + kT, 25.25f + kT, 49.5f - 2 * kT, 37.5f + Pen::kFlushPath - 25.25f - kT, 0, kWhite);
      }
      p.rr(32.25f, 25.25f, 49.5f, 46.5f, 6.19f);
      p.path({32.25f, 37.5f, 81.75f, 37.5f});
      for (float x : {45.0f, 69.0f}) {
        if (!b) {
          p.haloPath({x, 19, x, 31});
        } else {
          p.path({x, 19, x, 31});
        }
      }
      if (!b) {
        p.frr(60.5f, 50, 11, 11, 1.03f);
      } else {
        p.haloBox(60.5f, 50, 11, 11, 1.03f);
      }
      return;
    case AppId::Drive:
      // One proposal: the label gray, the contacts solid.
      drawDriveCard(p, true);
      return;
    case AppId::Files:
      // One proposal: the folder's inside gray.
      drawFilesFolder(p, true);
      return;
    case AppId::Browser:
      drawBrowserGlobe(p, true);
      return;
    case AppId::Fonts:
    case AppId::Sync:
      return;  // solid in every style: drawn by drawAppIcon
  }
}

// A whole-pixel ellipse of stipple at the given density, in the screen's
// phase: 50% is checkerEllipse(); 25% is black where x and y on the screen
// are both even, 75% white only there.
void stippleOval(Surface& s, float x, float y, float w, float h, int density, bool flip) {
  if (density == 50 || s.gray()) {
    uint8_t a, b;
    stippleTones(s, a, b);
    if (flip) std::swap(a, b);
    s.checkerEllipse(x, y, w, h, a, b);
    return;
  }
  const float cx = x + w / 2, cy = y + h / 2, rx = w / 2, ry = h / 2;
  for (int py = static_cast<int>(std::floor(y)); py < static_cast<int>(std::ceil(y + h)); ++py)
    for (int px = static_cast<int>(std::floor(x)); px < static_cast<int>(std::ceil(x + w)); ++px) {
      const float u = (px + 0.5f - cx) / rx, v = (py + 0.5f - cy) / ry;
      if (u * u + v * v > 1) continue;
      const int sx = px + s.shiftX(), sy = py + s.shiftY();
      const bool corner = ((sx & 1) == 0) && ((sy & 1) == 0);
      const bool black = density < 50 ? corner : !corner;
      s.fill({px, py, 1, 1}, black ? kBlack : kWhite);
    }
}

bool hasStipple(AppId id) { return id != AppId::Fonts && id != AppId::Sync; }

// A gray stroke `w` wide along the path through n points (xy pairs, the
// icon's coordinates), its ends and joins round: a quad a segment and a
// disc at each point, all in the one checkerboard.
void grayStroke(const Pen& p, std::initializer_list<float> pts, float w) {
  float xy[16];
  int n = 0;
  for (auto it = pts.begin(); it != pts.end() && n < 16; ++it, ++n) xy[n] = *it;
  n /= 2;
  const float h = w / 2;
  for (int i = 0; i < n; ++i) p.grayOval(xy[2 * i] - h, xy[2 * i + 1] - h, w, w);
  for (int i = 0; i + 1 < n; ++i) {
    const float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * i + 2], by = xy[2 * i + 3];
    const float len = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    const float nx = -(by - ay) / len * h, ny = (bx - ax) / len * h;
    p.grayShape({ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny});
  }
}

// Memos' lines, by `mix` (docs/launcher.md#the-picks): 0 the page white,
// the first line solid as a heading and the two under it gray; 1 the page
// gray, the first line solid and the others gray, each with a white edge;
// 2 the page white, the lines solid, gray, solid.
void drawMemosMix(const Pen& p, int mix) {
  constexpr float kL = 43.59f, kR = 70.4f, kShort = 61.12f, kY[] = {34.63f, 47, 59.38f};
  const float right[] = {kR, kR, kShort};
  bool gray[3] = {false, true, true};
  if (mix == 2) gray[2] = false;
  p.rr(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
  if (mix == 1) p.grayInside(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
  for (int i = 0; i < 3; ++i) {
    if (gray[i]) {
      if (mix == 1) p.frr(kL - 2 - Pen::kHalo, kY[i] - 2 - Pen::kHalo, right[i] - kL + 4 + 2 * Pen::kHalo,
                          4 + 2 * Pen::kHalo, 0, kWhite);
      p.grayBar(kL, kY[i], right[i], kY[i]);
    } else if (mix == 1) {
      p.haloPath({kL, kY[i], right[i], kY[i]});
    } else {
      p.path({kL, kY[i], right[i], kY[i]});
    }
  }
}

// The icons as chosen (owner, 2026-12-08, design round 3's row): A for
// Calc, Clock, Datebook and Timer; Memos' lines mixed; Prefs B with flat
// ends; Reader B with its lines bent toward the spine; Tasks a gray tick
// in a white box. Fonts and Sync stay solid.
void drawPickedIcon(const Pen& p, AppId id) {
  switch (id) {
    case AppId::Memos:
      drawMemosMix(p, 0);
      return;
    case AppId::Prefs: {
      // B: each track gray above its knob and solid below, a level; the
      // tracks end square, "stubby instead of pointy" (owner).
      constexpr float kX[] = {40.5f, 57.0f, 73.5f}, kY[] = {55.25f, 32.56f, 61.44f}, kR = 7.22f;
      for (int i = 0; i < 3; ++i) {
        p.grayBar(kX[i], 22.25f, kX[i], kY[i]);
        p.frr(kX[i] - kT / 2, kY[i], kT, 71.75f + kT / 2 - kY[i], 0);
        p.haloDot(kX[i] - kR, kY[i] - kR, 2 * kR, 2 * kR);
      }
      return;
    }
    case AppId::Reader: {
      // B: the pages white, the lines gray, their ends by the spine bent
      // down along the pages' top edge as it curves toward the spine
      // (owner: "bend the very edges of the lines to match the 'curve'").
      constexpr float kSlope = 5.0f / 9.5f;  // the top edge's, from 47.5 to the spine
      for (float y : {37.0f, 48.0f})
        for (const int side : {-1, 1}) {
          // Drawn for the left page; the right is its mirror about x 57.
          const float bend = 52.5f - 47.5f;
          const float pts[] = {35.5f, y - 2, 47.5f, y - 2, 52.5f, y - 2 + bend * kSlope,
                               52.5f, y + 2 + bend * kSlope, 47.5f, y + 2, 35.5f, y + 2};
          float xy[12];
          for (int k = 0; k < 6; ++k) {
            const float x = side < 0 ? pts[2 * k] : 114 - pts[2 * k];
            xy[2 * k] = p.ox + x;
            xy[2 * k + 1] = p.oy + pts[2 * k + 1];
          }
          p.grayShape(xy, 6);
        }
      p.path({57, 29, 47.5f, 24, 31, 24, 31, 67, 47.5f, 67, 57, 72, 57, 29});
      p.path({57, 29, 66.5f, 24, 83, 24, 83, 67, 66.5f, 67, 57, 72});
      return;
    }
    case AppId::Tasks:
      // The box white and the tick gray, drawn 7 px wide so the stipple
      // reads as a mark (owner: "white bg, dark gray check").
      p.rr(32.25f, 22.25f, 49.5f, 49.5f, 8.25f);
      grayStroke(p, {42.56f, 47, 52.87f, 58.35f, 72.47f, 35.66f}, 7);
      return;
    default:
      drawStippledIcon(p, id, false);
      return;
  }
}


}  // namespace

void drawCardIcon(Surface& s, const uint8_t* bits, int cellX, int cellY) {
  const auto black = [bits](int x, int y) {
    const int i = y * kIconSize + x;
    return (bits[i / 8] >> (7 - i % 8) & 1) != 0;
  };
  for (int y = 0; y < kIconSize; ++y)
    for (int x = 0, end; x < kIconSize; x = end + 1) {
      for (end = x; end < kIconSize && black(end, y);) ++end;
      if (end > x) s.fill({cellX + kIconX + x, cellY + kIconY + y, end - x, 1}, kBlack);
    }
}

void drawInitialIcon(Surface& s, const char* name, int cellX, int cellY) {
  const Pen p{s, static_cast<float>(cellX), static_cast<float>(cellY)};
  p.rr(34.31f, 18.13f, 45.38f, 57.75f, 6.19f);
  // The letter in Compact's Bold, a pixel of it two across, so that its
  // strokes weigh what the icons' do.
  const auto c = static_cast<unsigned char>(name[0]);
  const int n = c < 0xC0 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
  uint32_t code = n == 1 ? c : c & (0x7F >> n);
  for (int k = 1; k < n && name[k]; ++k) code = code << 6 | (static_cast<unsigned char>(name[k]) & 0x3F);
  if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
  if (code <= ' ') return;
  const Font& f = fonts::compact::kBold;
  const Glyph* g = drawnGlyph(f, code);
  const int x = cellX + 57 - g->w, y = cellY + 47 - g->h;
  for (int i = 0; i < g->w * g->h; ++i)
    if (f.bits[g->offset + static_cast<uint32_t>(i / 8)] >> (7 - i % 8) & 1)
      s.fill({x + i % g->w * 2, y + i / g->w * 2, 2, 2}, kBlack);
}

void drawAppIcon(Surface& s, AppId id, int cellX, int cellY) {
  const Pen p{s, static_cast<float>(cellX), static_cast<float>(cellY)};
  if (gIconStyle == IconStyle::Picks && hasStipple(id)) {
    drawPickedIcon(p, id);
    return;
  }
  if (gIconStyle != IconStyle::Solid && hasStipple(id)) {
    drawStippledIcon(p, id, gIconStyle == IconStyle::StippleB);
    return;
  }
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
      drawSyncMark(s, cellX + 57, cellY + 47);
      break;
    case AppId::Drive:
      drawDriveCard(p, false);
      break;
    case AppId::Files:
      drawFilesFolder(p, false);
      break;
    case AppId::Browser:
      // A globe: its outline, a meridian and the equator.
      drawBrowserGlobe(p, false);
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

void drawMemosMix(Surface& s, int mix, int cellX, int cellY) {
  drawMemosMix(Pen{s, static_cast<float>(cellX), static_cast<float>(cellY)}, mix);
}

void drawClockVariant(Surface& s, const StippleVariant& v, int cellX, int cellY) {
  const Pen p{s, static_cast<float>(cellX), static_cast<float>(cellY)};
  constexpr float kX = 30.19f, kY = 20.19f, kD = 53.63f;
  // Flush: the gray reaches into the ring's inner edge, which the ring then
  // draws over, so no pixel of white is left between them.
  const float in = v.gap ? kT + Pen::kHalo : Pen::kFlush;
  stippleOval(s, p.ox + kX + in, p.oy + kY + in, kD - 2 * in, kD - 2 * in, v.density, v.flipPhase);
  p.ring(kX, kY, kD, kD);
  if (v.halo) {
    p.haloPath({57, 30.5f, 57, 47, 68.34f, 54.22f});
  } else {
    p.path({57, 30.5f, 57, 47, 68.34f, 54.22f});
  }
}

void drawSyncMark(Surface& s, int cx, int cy) {
  // Two arrows round a rounded square (owner's choice, design round 5,
  // option 3, "Square"): the square's stroke 4 px, its middle 36 px across
  // and corners of radius 6; the top arrow runs from the left side over
  // to a head pointing down on the right side, the bottom one back under
  // to a head pointing up on the left. Each head is a stair of whole
  // pixels, a row 14 px wide and then each row a pixel in on both sides,
  // 7 rows, so its sides are 45 degrees and the same both sides, crisp in
  // Mono (the round's earlier heads were stroked mitres, which Mono cut
  // into uneven steps).
  auto line = [&](std::initializer_list<float> pts) {
    float xy[16];
    int n = 0;
    for (auto it = pts.begin(); it != pts.end() && n < 16; ++it, ++n) xy[n] = *it + ((n & 1) ? cy : cx);
    s.polyline(xy, n / 2, kT, kBlack);
  };
  // A head 14 px across its base row at y, centered on the line x = hx (a
  // pixel edge), pointing down (`down`) or up.
  auto head = [&](int hx, int y, bool down) {
    constexpr int kBase = 14;
    for (int k = 0; k < kBase / 2; ++k)
      s.fill({cx + hx - kBase / 2 + k, cy + (down ? y + k : y - k), kBase - 2 * k, 1}, kBlack);
  };
  line({-18, -10, -18, -12, -16.24f, -16.24f, -12, -18, 12, -18, 16.24f, -16.24f, 18, -12, 18, -2});
  head(18, -2, true);
  line({18, 10, 18, 12, 16.24f, 16.24f, 12, 18, -12, 18, -16.24f, 16.24f, -18, 12, -18, 2});
  head(-18, 1, false);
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

void drawDarkModeIcon(Surface& s, float cx, float cy) {
  // A disc half filled: a 3 px ring of radius 14, its right half solid.
  s.strokeEllipse(cx - 14.5f, cy - 14.5f, 29, 29, 3, kWhite);
  const Rect clip = s.clip();
  const int mid = static_cast<int>(cx) + s.shiftX();
  s.setClip({std::max(clip.x, mid), clip.y, std::max(0, clip.right() - std::max(clip.x, mid)), clip.h});
  s.fillEllipse(cx - 14.5f, cy - 14.5f, 29, 29, kWhite);
  s.setClip(clip);
}

void drawMoreIcon(Surface& s, float cx, float cy) {
  // Three dots, 7 px across and 13 apart.
  for (int i = -1; i <= 1; ++i) s.fillEllipse(cx + 13 * i - 3.5f, cy - 3.5f, 7, 7, kWhite);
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

void drawHideKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  // The keyboard, 26 x 16 with a 2 px wall, its top 13 px above the middle;
  // two rows of four 2 px keys and a space bar inside; the chevron, 3 px
  // strokes as the other keys' marks, its point 12 px below the middle.
  const int l = static_cast<int>(cx) - 13, t = static_cast<int>(cy) - 13;
  s.fill({l, t, 26, 2}, tone);
  s.fill({l, t + 14, 26, 2}, tone);
  s.fill({l, t, 2, 16}, tone);
  s.fill({l + 24, t, 2, 16}, tone);
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 4; ++c) s.fill({l + 5 + c * 5, t + 4 + r * 4, 2, 2}, tone);
  s.fill({l + 8, t + 11, 10, 1}, tone);
  const float v[6] = {cx - 7, cy + 6, cx, cy + 12, cx + 7, cy + 6};
  s.polyline(v, 3, kKeyStroke, tone);
}

void drawTabKeyIcon(Surface& s, float cx, float cy, uint8_t tone) {
  s.line(cx - 15, cy, cx + 8, cy, kKeyStroke, tone);
  const float head[] = {cx + 1, cy - 7, cx + 8, cy, cx + 1, cy + 7};
  s.polyline(head, 3, kKeyStroke, tone);
  s.line(cx + 14, cy - 9, cx + 14, cy + 9, kKeyStroke, tone);
}

void formatBattery(int percent, bool charging, char* out, size_t len) {
  if (percent < 0) {
    std::snprintf(out, len, "%s", charging ? "Charging" : "Unknown");
  } else {
    std::snprintf(out, len, charging ? "%d%%, charging" : "%d%%", percent);
  }
}

}  // namespace ui

namespace ui {

namespace {

// A drawing of 1 px cells, '#' ink, any other character paper, its top-left
// at (x, y).
void pixels(Surface& s, int x, int y, const char* const* rows, int n) {
  for (int r = 0; r < n; ++r)
    for (int c = 0; rows[r][c]; ++c)
      if (rows[r][c] == '#') s.fill({x + c, y + r, 1, 1}, kBlack);
}

}  // namespace

int drawBatteryTank(Surface& s, int x, int percent, bool charging, int mid) {
  // 22 px from the tip's top to the body's foot, centered on mid.
  const int top = mid - 11;
  s.fill({x + 3, top, 6, 2}, kBlack);  // the tip
  const Rect body = {x, top + 2, 12, 20};
  // A 1 px wall, each corner pixel left out so the tank reads round.
  s.fill({body.x + 1, body.y, body.w - 2, 1}, kBlack);
  s.fill({body.x + 1, body.bottom() - 1, body.w - 2, 1}, kBlack);
  s.fill({body.x, body.y + 1, 1, body.h - 2}, kBlack);
  s.fill({body.right() - 1, body.y + 1, 1, body.h - 2}, kBlack);
  const int bars = batteryBars(percent);
  if (bars < 0) {
    // Not known: a question mark in the empty tank, never a level.
    static const char* const kQuestion[] = {".###.", "#...#", "....#", "...#.", "..#..", "..#..", ".....", "..#.."};
    pixels(s, body.x + 4 - 1, body.y + 6, kQuestion, 8);
  } else if (bars > 0) {
    // From the bottom, inside the wall's 1 px gap: 8 x 16 when full.
    s.fill({body.x + 2, body.bottom() - 2 - 4 * bars, 8, 4 * bars}, kBlack);
  }
  if (!charging) return body.right();
  // Charging: a lightning bolt 4 px after the tank, apart from the fill so
  // it reads at any level.
  static const char* const kBolt[] = {"....##", "...##.", "..##..", ".##...", "######",
                                      "...##.", "..##..", ".##...", "##...."};
  pixels(s, body.right() + 4, mid - 5, kBolt, 9);
  return body.right() + 4 + 6;
}

void drawWifiFan(Surface& s, int cx, int bottom, int bands, bool off) {
  // In 1 px cells, from the dot's middle: each cell's centre at (dx, dy),
  // dy upward. The fan opens 45 degrees either side of upright; its bands
  // are rings of outer radii 6, 11 and 16, as the
  // design's arcs, the outer two 4 px deep and the inner one 3 so an
  // outlined band keeps paper inside it, 1 px of paper between them; the
  // dot a disc of radius 2, the design's 4 px.
  const int cy = bottom - 2;
  constexpr float kInner[3] = {3, 7, 12}, kOuter[3] = {6, 11, 16};
  // Which ring (0 to 2) the cell is in, 3 for the dot, -1 for none; with
  // `off` 0 for anywhere in the wedge.
  auto at = [&](int px, int py) {
    const float dx = px + 0.5f - cx, dy = cy - (py + 0.5f);
    const float rr = dx * dx + dy * dy;
    const bool inFan = dy > 0 && (dx < 0 ? -dx : dx) <= dy;
    if (off) return inFan && rr <= kOuter[2] * kOuter[2] ? 0 : -1;
    if (rr <= 2.0f * 2.0f) return 3;
    if (!inFan) return -1;
    for (int k = 0; k < 3; ++k)
      if (rr > kInner[k] * kInner[k] && rr <= kOuter[k] * kOuter[k]) return k;
    return -1;
  };
  for (int py = cy - 17; py < bottom; ++py) {
    for (int px = cx - kWifiFanW / 2; px < cx + kWifiFanW / 2; ++px) {
      const int k = at(px, py);
      if (k < 0) continue;
      // A filled band and the dot are all ink; an outlined one (and the
      // wedge) only where a cell beside it is outside it.
      const bool filled = !off && (k == 3 || k < bands);
      const bool edge = at(px - 1, py) != k || at(px + 1, py) != k || at(px, py - 1) != k || at(px, py + 1) != k;
      if (filled || edge) s.fill({px, py, 1, 1}, kBlack);
    }
  }
}

}  // namespace ui
