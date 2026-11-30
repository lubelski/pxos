#include "icons.h"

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
  static const char* const kNames[kAppCount] = {
      "Calc",   "Calendar", "Card Game", "Clock",  "Contacts", "Converter", "Expense", "Files",
      "Journal", "Mail",    "Memos",     "Notes",  "Prefs",    "Puzzle",    "Reader",  "Security",
      "Sketch", "Sync",     "Tasks",     "Timer",  "Units",    "Weather",   "World Clock",
  };
  return kNames[static_cast<int>(id)];
}

void drawAppIcon(Surface& s, AppId id, int cellX, int cellY, const DateTime& now) {
  const Pen p{s, static_cast<float>(cellX), static_cast<float>(cellY)};
  switch (id) {
    case AppId::Calc:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 6.19f);
      p.frr(41.53f, 25.34f, 30.94f, 12.38f, 2.06f);
      for (float y : {44.94f, 57.31f})
        for (float x : {41.53f, 52.88f, 64.22f}) p.frr(x, y, 8.25f, 8.25f, 1.03f);
      break;
    case AppId::Calendar: {
      p.rr(30.19f, 24.31f, 53.63f, 49.5f, 6.19f);
      s.fillRoundRect(cellX + 30.19f, cellY + 24.31f, 53.63f, 14.44f, {6.19f, 6.19f, 0, 0}, kBlack);
      p.frr(42.56f, 18.13f, 5.16f, 12.38f, 0);
      p.frr(66.28f, 18.13f, 5.16f, 12.38f, 0);
      char day[4];
      std::snprintf(day, sizeof(day), "%d", now.day);
      s.textCentered(fonts::kBold23Digits, cellX + 30, 54, cellY + 43, day, kBlack);
      break;
    }
    case AppId::CardGame:
      p.rr(30.19f, 26.38f, 30.94f, 45.38f, 5.16f);
      p.frr(50.81f, 20.19f, 30.94f, 45.38f, 5.16f, kWhite);
      p.rr(50.81f, 20.19f, 30.94f, 45.38f, 5.16f);
      break;
    case AppId::Clock:
      p.ring(30.19f, 20.19f, 53.63f, 53.63f);
      p.path({57, 30.5f, 57, 47, 68.34f, 54.22f});
      break;
    case AppId::Contacts:
      p.ring(44.63f, 20.19f, 24.75f, 24.75f);
      p.rr(32.25f, 51.13f, 49.5f, 22.69f, 11.34f);
      break;
    case AppId::Converter:
      p.path({34.31f, 36.69f, 75.56f, 36.69f});
      p.path({67.31f, 28.44f, 75.56f, 36.69f, 67.31f, 44.94f});
      p.path({38.44f, 59.38f, 79.69f, 59.38f});
      p.path({46.69f, 51.13f, 38.44f, 59.38f, 46.69f, 67.63f});
      break;
    case AppId::Expense:
      p.rr(30.19f, 24.31f, 53.63f, 45.38f, 6.19f);
      s.textCentered(fonts::kBold29Dollar, cellX + 30, 54, cellY + 31, "$", kBlack);
      break;
    case AppId::Files:
      p.rr(28.13f, 28.44f, 57.75f, 41.25f, 5.16f);
      p.frr(28.13f, 22.25f, 22.69f, 10.31f, 3.09f);
      break;
    case AppId::Journal:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
      p.frr(40.5f, 18.13f, 6.19f, 57.75f, 0);
      break;
    case AppId::Mail:
      p.rr(28.13f, 28.44f, 57.75f, 39.19f, 4.13f);
      p.path({30.19f, 32.56f, 57, 51.12f, 83.81f, 32.56f});
      break;
    case AppId::Memos:
      p.rr(34.31f, 18.13f, 45.38f, 57.75f, 4.13f);
      p.path({43.59f, 34.63f, 70.4f, 34.63f});
      p.path({43.59f, 47, 70.4f, 47});
      p.path({43.59f, 59.38f, 61.12f, 59.38f});
      break;
    case AppId::Notes:
      p.rr(30.19f, 20.19f, 45.38f, 53.63f, 4.13f);
      p.path({54.94f, 65.57f, 83.81f, 34.63f});
      break;
    case AppId::Prefs:
      for (float x : {40.5f, 57.0f, 73.5f}) p.path({x, 22.25f, x, 71.75f});
      p.dot(33.28f, 48.03f, 14.44f, 14.44f);
      p.dot(49.78f, 25.34f, 14.44f, 14.44f);
      p.dot(66.28f, 54.22f, 14.44f, 14.44f);
      break;
    case AppId::Puzzle:
      p.rr(32.25f, 22.25f, 22.69f, 22.69f, 3.09f);
      p.rr(59.06f, 22.25f, 22.69f, 22.69f, 3.09f);
      p.rr(32.25f, 49.06f, 22.69f, 22.69f, 3.09f);
      p.frr(59.06f, 49.06f, 22.69f, 22.69f, 3.09f);
      break;
    case AppId::Reader:
      p.rr(28.13f, 26.38f, 28.88f, 43.31f, 3.09f);
      p.rr(57, 26.38f, 28.88f, 43.31f, 3.09f);
      break;
    case AppId::Security:
      p.rr(44.63f, 20.19f, 24.75f, 35.06f, 12.38f);
      p.frr(36.38f, 42.88f, 41.25f, 30.94f, 6.19f, kWhite);
      p.rr(36.38f, 42.88f, 41.25f, 30.94f, 6.19f);
      break;
    case AppId::Sketch:
      p.path({32.25f, 63.5f, 44.63f, 44.94f, 54.94f, 59.38f, 67.31f, 36.69f, 81.75f, 51.13f});
      break;
    case AppId::Sync:
      p.ring(32.25f, 22.25f, 49.5f, 49.5f);
      p.path({63.19f, 16.06f, 71.44f, 22.25f, 63.19f, 28.44f});
      p.path({50.81f, 65.56f, 42.56f, 71.75f, 50.81f, 77.94f});
      break;
    case AppId::Tasks:
      p.rr(32.25f, 22.25f, 49.5f, 49.5f, 8.25f);
      p.path({42.56f, 47, 52.87f, 58.35f, 72.47f, 35.66f});
      break;
    case AppId::Timer:
      p.path({38.44f, 20.19f, 75.57f, 20.19f, 38.44f, 73.82f, 75.57f, 73.82f, 38.44f, 20.19f});
      break;
    case AppId::Units:
      p.rr(28.13f, 36.69f, 57.75f, 20.63f, 2, 3);
      p.frr(38.44f, 36.69f, 3.09f, 6.19f, 0);
      p.frr(48.75f, 36.69f, 3.09f, 10.31f, 0);
      p.frr(59.06f, 36.69f, 3.09f, 6.19f, 0);
      p.frr(69.38f, 36.69f, 3.09f, 10.31f, 0);
      break;
    case AppId::Weather:
      p.dot(30.19f, 20.19f, 26.81f, 26.81f);
      p.dot(44.63f, 38.75f, 41.25f, 28.88f, kWhite);
      p.ring(44.63f, 38.75f, 41.25f, 28.88f, 3);
      break;
    case AppId::WorldClock:
      p.ring(30.19f, 20.19f, 53.63f, 53.63f);
      p.ring(44.63f, 20.19f, 24.75f, 53.63f);
      p.path({30.19f, 47, 83.81f, 47});
      break;
  }
}

// The device bar's icons, from the design. They were drawn for v0.1's bar,
// centered on y 760; each is moved by the distance from its v0.1 center to
// (cx, cy), so the bar can put them anywhere, upright.
constexpr float kBarIconY = 760;

void drawHomeIcon(Surface& s, float cx, float cy) {
  const float d = cx - 40, e = cy - kBarIconY;
  const float roof[] = {23.75f + d, 758.75f + e, 40 + d, 745 + e, 56.25f + d, 758.75f + e};
  s.polyline(roof, 3, 3, kWhite);
  s.strokeRoundRect(28.75f + d, 757.5f + e, 22.5f, 17.5f, Corners::all(1.25f), 3, kWhite);
  s.fillRoundRect(37.5f + d, 765 + e, 5, 10, Corners::all(0), kWhite);
}

void drawMenuIcon(Surface& s, float cx, float cy) {
  const float d = cx - 120, e = cy - kBarIconY;
  s.strokeRoundRect(103.75f + d, 746.25f + e, 32.5f, 27.5f, Corners::all(3.13f), 3, kWhite);
  s.fillRoundRect(103.75f + d, 746.25f + e, 32.5f, 7.5f, {3.13f, 3.13f, 0, 0}, kWhite);
  s.line(111.25f + d, 761.25f + e, 128.75f + d, 761.25f + e, 3, kWhite);
  s.line(111.25f + d, 767.5f + e, 123.75f + d, 767.5f + e, 3, kWhite);
}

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

void drawKeyboardIcon(Surface& s, float cx, float cy, Arrow toward) {
  // The keyboard, 37.5 x 21.25 as the design drew it, moved away from the
  // chevron so the two are centered together: the chevron 4 px past the
  // keyboard's edge on the side it moves toward.
  constexpr float kGap = 4, kHalfDepth = 3.5f;
  float d = cx - 300, e = cy - kBarIconY, chevX = cx, chevY = cy;
  switch (toward) {
    case Arrow::Up:
      e += 5;
      chevY = 750 + e - kGap - kHalfDepth;
      break;
    case Arrow::Down:
      e -= 6;
      chevY = 771.25f + e + kGap + kHalfDepth;
      break;
    case Arrow::Left:
      d += 5;
      chevX = 281.25f + d - kGap - kHalfDepth;
      break;
    case Arrow::Right:
      d -= 5;
      chevX = 318.75f + d + kGap + kHalfDepth;
      break;
  }
  s.strokeRoundRect(281.25f + d, 750 + e, 37.5f, 21.25f, Corners::all(3.13f), 3, kWhite);
  for (float y : {753.75f, 759.38f})
    for (float x : {285.63f, 291.88f, 298.13f, 304.38f, 310.63f})
      s.fillRoundRect(x + d, y + e, 3.75f, 3.75f, Corners::all(0.63f), kWhite);
  s.fillRoundRect(291.25f + d, 765.63f + e, 17.5f, 2.5f, Corners::all(0), kWhite);
  drawChevron(s, chevX, chevY, toward);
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

// An arc of radius r around (cx, cy), 3 px, from angle `from` to `to`
// (radians, clockwise on screen, y growing downward), with an arrowhead on
// its `to` end pointing on round the circle: its base 16 px across the
// arc's end, its tip 9 px on.
void arcArrow(Surface& s, float cx, float cy, float r, float from, float to) {
  constexpr int kSteps = 28;
  float arc[2 * (kSteps + 1)];
  for (int i = 0; i <= kSteps; ++i) {
    const float a = from + (to - from) * i / kSteps;
    arc[2 * i] = cx + r * std::cos(a);
    arc[2 * i + 1] = cy + r * std::sin(a);
  }
  s.polyline(arc, kSteps + 1, 3, kWhite);
  const float ex = cx + r * std::cos(to), ey = cy + r * std::sin(to);
  const float dir = to > from ? 1.0f : -1.0f;
  const float tx = -std::sin(to) * dir, ty = std::cos(to) * dir;  // along the circle
  const float nx = std::cos(to), ny = std::sin(to);                // out from the center
  s.fillTriangle(ex + 9 * tx, ey + 9 * ty, ex + 8 * nx, ey + 8 * ny, ex - 8 * nx, ey - 8 * ny, kWhite);
}

constexpr float kPi = 3.14159265f;

// The Rotation icon's outline, from (cx, cy): away from its arrow across,
// and down, so the outline and arrow together are centered.
constexpr float kRotationTallDx = 8, kRotationTallDy = 4.5f;
constexpr float kRotationWideDx = 7.5f, kRotationWideDy = 5;

}  // namespace

void drawFullRefreshIcon(Surface& s, float cx, float cy) {
  // A circle of radius 13, from the right clockwise round to one o'clock,
  // leaving a gap at the upper right. Original drawing, sized like the
  // other bar icons (about 32 px).
  arcArrow(s, cx, cy, 13, 20 * kPi / 180, 295 * kPi / 180);
}

void drawRotationIcon(Surface& s, float cx, float cy, Orientation held, Turn turn) {
  // The device as it is held now, a small outline 17 x 26 (upright) or
  // 26 x 17 (turned) whose bar edge is an 8 px band, and a quarter-circle
  // arrow of radius 21 around its middle, over its top corner on the side
  // it turns toward. Original drawing, about 40 px across, unlike Full
  // refresh's whole circle.
  const bool tall = !turned(held);
  const bool clockwise = turn != Turn::Anticlockwise;
  const float w = tall ? 17 : 26, h = tall ? 26 : 17;
  // The outline sits away from the arrow, so the two are centered together.
  const float side = clockwise ? 1.0f : -1.0f;
  const float ox = cx - side * (tall ? kRotationTallDx : kRotationWideDx);
  const float oy = cy + (tall ? kRotationTallDy : kRotationWideDy);
  const float x = ox - w / 2, y = oy - h / 2;
  s.strokeRoundRect(x, y, w, h, Corners::all(3), 3, kWhite);
  constexpr float kBand = 8;
  switch (held) {
    case Orientation::Upright:  // the bar along the bottom
      s.fillRoundRect(x, y + h - kBand, w, kBand, {0, 0, 3, 3}, kWhite);
      break;
    case Orientation::RightEdgeUp:  // the bar at the reader's right
      s.fillRoundRect(x + w - kBand, y, kBand, h, {0, 3, 3, 0}, kWhite);
      break;
    case Orientation::RightEdgeDown:  // the bar at the reader's left
      s.fillRoundRect(x, y, kBand, h, {3, 0, 0, 3}, kWhite);
      break;
  }
  // Clockwise over the top-right corner; anticlockwise its mirror image,
  // over the top-left. A wide outline's corner is lower, so its arc is too.
  const float from = tall ? 250 : 274, to = tall ? 345 : 369;
  if (clockwise) {
    arcArrow(s, ox, oy, 21, from * kPi / 180, to * kPi / 180);
  } else {
    arcArrow(s, ox, oy, 21, (180 - from) * kPi / 180, (180 - to) * kPi / 180);
  }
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

int drawBattery(Surface& s, int x, int percent, bool charging) {
  s.strokeRoundRect(x, 16, 44, 24, Corners::all(4), 3, kBlack);
  s.fill({x + 44, 22, 5, 12}, kBlack);
  const int bars = batteryBars(percent);
  if (bars < 0) {
    // Not known: an empty outline with a question mark, never a level.
    s.textCentered(fonts::kSemiBold22, x + 3, 38, 28 - fonts::kSemiBold22.lineHeight / 2, "?", kBlack);
  } else if (bars > 0) {
    // The fill, a quarter at a time across the 32 px inside the outline's
    // 3 px gap: three quarters is the design's drawing.
    s.fill({x + 6, 22, 8 * bars, 12}, kBlack);
  }
  if (!charging) return x + 49;
  // Charging: a lightning bolt after the tip, 14 x 22, apart from the
  // fill so it reads at any level.
  const float cx = x + 61, cy = 28;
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
