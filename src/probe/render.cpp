#include "render.h"

#include <cstdio>
#include <cstring>

namespace probe {

namespace {

// 5x7 glyphs, one byte per row, bit 4 is the leftmost column.
struct Glyph {
  char c;
  uint8_t rows[7];
};

constexpr Glyph kFont[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}}, {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, {'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
    {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}}, {'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}},
    // Punctuation for the refresh probe's instructions (src/refresh_probe/).
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}}, {',', {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08}},
    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}}, {'=', {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}},
    {'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}}, {')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}},
};

const Glyph* findGlyph(char c) {
  for (const Glyph& g : kFont) {
    if (g.c == c) return &g;
  }
  return nullptr;
}

constexpr int kNumberScale = 10;
constexpr int kPendingBorder = 4;
constexpr int kNextBorder = 14;

// Bands between the targets: above the center target and below it.
constexpr int kUpperBandTop = kTargetMargin + kTargetSize + 16;
constexpr int kLowerBandTop = kTargets[4].y + kTargetSize + 16;

void drawTarget(Canvas& c, int i, const Session& s) {
  const Rect& r = kTargets[i];
  char label[2] = {static_cast<char>('1' + i), '\0'};
  const int labelTop = r.y + (r.h - Canvas::textHeight(kNumberScale)) / 2;
  const Result res = s.results[i];
  if (res == Result::Hit) {
    c.fillRect(r, true);
    c.textCentered(label, r.x + r.w / 2, labelTop, kNumberScale, false);
    return;
  }
  if (res == Result::Miss) {
    c.hatch(r, 16, 3);
    c.strokeRect(r, kPendingBorder, true);
    const int pad = 12;
    const int w = Canvas::textWidth(label, kNumberScale);
    c.fillRect({r.x + (r.w - w) / 2 - pad, labelTop - pad, w + 2 * pad, Canvas::textHeight(kNumberScale) + 2 * pad},
               false);
    c.textCentered(label, r.x + r.w / 2, labelTop, kNumberScale, true);
    return;
  }
  c.strokeRect(r, i == s.next ? kNextBorder : kPendingBorder, true);
  c.textCentered(label, r.x + r.w / 2, labelTop, kNumberScale, true);
}

// Crosshair where the mapping under test put the finger: black arms with a
// white halo, so it shows on white, black, and hatched targets alike.
void drawMarker(Canvas& c, Point p) {
  constexpr int arm = 34;   // from center to tip
  constexpr int gap = 6;    // open center, so the exact point stays visible
  constexpr int half = 2;   // 5 px thick
  constexpr int halo = 2;
  const Rect arms[4] = {
      {p.x - arm, p.y - half, arm - gap, 2 * half + 1},
      {p.x + gap + 1, p.y - half, arm - gap, 2 * half + 1},
      {p.x - half, p.y - arm, 2 * half + 1, arm - gap},
      {p.x - half, p.y + gap + 1, 2 * half + 1, arm - gap},
  };
  for (const Rect& r : arms) c.fillRect(r.grown(halo), false);
  c.fillRect({p.x - 1 - halo, p.y - 1 - halo, 3 + 2 * halo, 3 + 2 * halo}, false);
  for (const Rect& r : arms) c.fillRect(r, true);
  c.fillRect({p.x - 1, p.y - 1, 3, 3}, true);
}

}  // namespace

void Canvas::clear() { std::memset(fb_, 0xFF, static_cast<size_t>(widthBytes_) * kPanelH); }

void Canvas::set(int px, int py, bool black) {
  if (px < 0 || py < 0 || px >= kPortraitW || py >= kPortraitH) return;
  const Point n = portraitToPanel({px, py});
  if (n.x < 0 || n.y < 0 || n.x >= kPanelW || n.y >= kPanelH) return;
  uint8_t& b = fb_[n.y * widthBytes_ + n.x / 8];
  const uint8_t bit = static_cast<uint8_t>(0x80u >> (n.x & 7));
  if (black) {
    b &= static_cast<uint8_t>(~bit);
  } else {
    b |= bit;
  }
}

bool Canvas::isBlack(int px, int py) const {
  if (px < 0 || py < 0 || px >= kPortraitW || py >= kPortraitH) return false;
  const Point n = portraitToPanel({px, py});
  return (fb_[n.y * widthBytes_ + n.x / 8] & (0x80u >> (n.x & 7))) == 0;
}

void Canvas::flip(int px, int py) { set(px, py, !isBlack(px, py)); }

namespace {
// Clip a rect to the portrait screen; false if nothing is left.
bool clip(const Rect& r, int& x0, int& y0, int& x1, int& y1) {
  x0 = r.x < 0 ? 0 : r.x;
  y0 = r.y < 0 ? 0 : r.y;
  x1 = r.x + r.w > kPortraitW ? kPortraitW : r.x + r.w;
  y1 = r.y + r.h > kPortraitH ? kPortraitH : r.y + r.h;
  return x0 < x1 && y0 < y1;
}
}  // namespace

void Canvas::fillRect(const Rect& r, bool black) {
  int x0, y0, x1, y1;
  if (!clip(r, x0, y0, x1, y1)) return;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) set(x, y, black);
}

void Canvas::flipRect(const Rect& r) {
  int x0, y0, x1, y1;
  if (!clip(r, x0, y0, x1, y1)) return;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) flip(x, y);
}

void Canvas::strokeRect(const Rect& r, int t, bool black) {
  fillRect({r.x, r.y, r.w, t}, black);
  fillRect({r.x, r.y + r.h - t, r.w, t}, black);
  fillRect({r.x, r.y + t, t, r.h - 2 * t}, black);
  fillRect({r.x + r.w - t, r.y + t, t, r.h - 2 * t}, black);
}

void Canvas::hatch(const Rect& r, int period, int width) {
  int x0, y0, x1, y1;
  if (!clip(r, x0, y0, x1, y1)) return;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) set(x, y, ((x - r.x) + (y - r.y)) % period < width);
}

int Canvas::textWidth(const char* s, int scale) {
  const int n = static_cast<int>(std::strlen(s));
  return n == 0 ? 0 : n * 6 * scale - scale;
}

void Canvas::text(const char* s, int px, int py, int scale, bool black) {
  for (; *s; ++s, px += 6 * scale) {
    const Glyph* g = findGlyph(*s);
    if (!g) continue;
    for (int row = 0; row < 7; ++row)
      for (int col = 0; col < 5; ++col)
        if (g->rows[row] & (0x10 >> col)) fillRect({px + col * scale, py + row * scale, scale, scale}, black);
  }
}

void Canvas::textCentered(const char* s, int centerX, int top, int scale, bool black) {
  text(s, centerX - textWidth(s, scale) / 2, top, scale, black);
}

void renderSession(Canvas& c, const Session& s, int sdkCandidate) {
  c.clear();
  for (int i = 0; i < kTargetCount; ++i) drawTarget(c, i, s);
  for (int i = 0; i < s.next && i < kTargetCount; ++i) drawMarker(c, s.taps[i].portrait);

  const int cx = kPortraitW / 2;
  char line[24];
  if (!s.complete()) {
    std::snprintf(line, sizeof(line), "TAP %d", s.next + 1);
    c.textCentered(line, cx, kUpperBandTop + 24, 6, true);
    return;
  }

  std::snprintf(line, sizeof(line), "HITS %d/%d", s.hits(), kTargetCount);
  c.textCentered(line, cx, kUpperBandTop + 4, 5, true);

  const bool sdkFits = sdkCandidate >= 0 && (s.candidateMask & (1u << sdkCandidate)) != 0;
  const bool ok = sdkFits && s.hits() == kTargetCount;
  c.textCentered(ok ? "MAP OK" : "MAP OFF", cx, kUpperBandTop + 60, 5, true);

  // Candidates that fit every tap, as S/X/Y codes.
  const int fits = popcount8(s.candidateMask);
  if (fits == 0) {
    std::snprintf(line, sizeof(line), "FIT NONE");
  } else if (fits > 2) {
    std::snprintf(line, sizeof(line), "FIT %d", fits);
  } else {
    std::snprintf(line, sizeof(line), "FIT");
    for (int i = 0; i < kCandidateCount; ++i) {
      if (!(s.candidateMask & (1u << i))) continue;
      char code[4];
      candidateCode(i, code);
      std::strncat(line, " ", sizeof(line) - std::strlen(line) - 1);
      std::strncat(line, code, sizeof(line) - std::strlen(line) - 1);
    }
  }
  c.textCentered(line, cx, kLowerBandTop + 16, 4, true);
  c.textCentered("TAP TO REPEAT", cx, kLowerBandTop + 76, 3, true);
}

}  // namespace probe
