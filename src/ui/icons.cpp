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

// Bottom bar icons, at their places in the bar (y 720..800), from the design.
// The device bar's icons were drawn for v0.1's bar; each is moved by the
// distance from its v0.1 center to `cx`.
void drawHomeIcon(Surface& s, float cx) {
  const float d = cx - 40;
  const float roof[] = {23.75f + d, 758.75f, 40 + d, 745, 56.25f + d, 758.75f};
  s.polyline(roof, 3, 3, kWhite);
  s.strokeRoundRect(28.75f + d, 757.5f, 22.5f, 17.5f, Corners::all(1.25f), 3, kWhite);
  s.fillRoundRect(37.5f + d, 765, 5, 10, Corners::all(0), kWhite);
}

void drawMenuIcon(Surface& s, float cx) {
  const float d = cx - 120;
  s.strokeRoundRect(103.75f + d, 746.25f, 32.5f, 27.5f, Corners::all(3.13f), 3, kWhite);
  s.fillRoundRect(103.75f + d, 746.25f, 32.5f, 7.5f, {3.13f, 3.13f, 0, 0}, kWhite);
  s.line(111.25f + d, 761.25f, 128.75f + d, 761.25f, 3, kWhite);
  s.line(111.25f + d, 767.5f, 123.75f + d, 767.5f, 3, kWhite);
}

void drawKeyboardIcon(Surface& s, float cx) {
  const float d = cx - 300;
  s.strokeRoundRect(281.25f + d, 750, 37.5f, 21.25f, Corners::all(3.13f), 3, kWhite);
  for (float y : {753.75f, 759.38f})
    for (float x : {285.63f, 291.88f, 298.13f, 304.38f, 310.63f})
      s.fillRoundRect(x + d, y, 3.75f, 3.75f, Corners::all(0.63f), kWhite);
  s.fillRoundRect(291.25f + d, 765.63f, 17.5f, 2.5f, Corners::all(0), kWhite);
}

void drawUpIcon(Surface& s, float cx) { s.fillTriangle(cx, 750, cx + 18, 772, cx - 18, 772, kWhite); }
void drawDownIcon(Surface& s, float cx) { s.fillTriangle(cx - 18, 750, cx + 18, 750, cx, 772, kWhite); }
void drawScrollIcon(Surface& s, float cx) {
  s.fillTriangle(cx, 740, cx + 13, 756, cx - 13, 756, kWhite);
  s.fillTriangle(cx - 13, 764, cx + 13, 764, cx, 780, kWhite);
}
void drawFullRefreshIcon(Surface& s, float cx) {
  // A 3 px arc of radius 13 around (cx, 760), from the right clockwise (y
  // grows downward) round to one o'clock, leaving a gap at the upper right;
  // an arrowhead on its upper end points on round the circle. Original
  // drawing, sized like the other bar icons (about 32 px).
  constexpr float kCy = 760, kR = 13, kPi = 3.14159265f;
  constexpr float kFrom = 20 * kPi / 180, kTo = 295 * kPi / 180;
  constexpr int kSteps = 28;
  float arc[2 * (kSteps + 1)];
  for (int i = 0; i <= kSteps; ++i) {
    const float a = kFrom + (kTo - kFrom) * i / kSteps;
    arc[2 * i] = cx + kR * std::cos(a);
    arc[2 * i + 1] = kCy + kR * std::sin(a);
  }
  s.polyline(arc, kSteps + 1, 3, kWhite);
  // The head: its base 16 px across the arc's end, its tip 9 px on along
  // the circle's direction there.
  const float ex = cx + kR * std::cos(kTo), ey = kCy + kR * std::sin(kTo);
  const float tx = -std::sin(kTo), ty = std::cos(kTo);  // along the circle
  const float nx = std::cos(kTo), ny = std::sin(kTo);   // out from the center
  s.fillTriangle(ex + 9 * tx, ey + 9 * ty, ex + 8 * nx, ey + 8 * ny, ex - 8 * nx, ey - 8 * ny, kWhite);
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

void drawBattery(Surface& s, int x) {
  s.strokeRoundRect(x, 16, 44, 24, Corners::all(4), 3, kBlack);
  s.fill({x + 44, 22, 5, 12}, kBlack);
  // The level is not read yet (the X4 Pro's battery pin is not identified in
  // the FreeInk profile), so the icon shows the design's fixed level.
  s.fill({x + 6, 22, 24, 12}, kBlack);
}

}  // namespace ui
