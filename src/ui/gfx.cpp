#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "base_letters_data.h"

namespace ui {

const char* renderModeName(RenderMode m) { return m == RenderMode::Gray4 ? "gray4" : "mono"; }

const Glyph* findGlyph(const Font& f, uint32_t cp) {
  int lo = 0, hi = f.count - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const uint32_t c = f.glyphs[mid].codepoint;
    if (c == cp) return &f.glyphs[mid];
    if (c < cp) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return nullptr;
}

uint32_t baseLetter(uint32_t cp) {
  using namespace base_letters;
  if (cp >= kFirst0 && cp < kFirst0 + sizeof(kRun0) / sizeof(kRun0[0])) return kRun0[cp - kFirst0];
  if (cp >= kFirst1 && cp < kFirst1 + sizeof(kRun1) / sizeof(kRun1[0])) return kRun1[cp - kFirst1];
  return 0;
}

Shown shownGlyph(const Font& f, uint32_t cp) {
  if (const Glyph* g = findGlyph(f, cp)) return {g, cp, false};
  // At most three steps: "ṻ" to "ū" to "u".
  int steps = 0;
  for (uint32_t b = baseLetter(cp); b && steps < 4; b = baseLetter(b), ++steps)
    if (const Glyph* g = findGlyph(f, b)) return {g, b, true};
  return {f.fallback, cp, false};
}

namespace {

// The character a kerning pair is looked up by: a substitute's base letter.
// Only a letter in the table costs a search.
uint32_t kernedAs(const Font& f, uint32_t cp) { return baseLetter(cp) ? shownGlyph(f, cp).codepoint : cp; }

}  // namespace

int kerning(const Font& f, uint32_t left, uint32_t right) {
  if (!f.kernCount) return 0;
  left = kernedAs(f, left);
  right = kernedAs(f, right);
  // A binary search on the pair, as one 32-bit key.
  const uint32_t key = left << 16 | right;
  int lo = 0, hi = f.kernCount - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const KernPair& k = f.kerns[mid];
    const uint32_t c = static_cast<uint32_t>(k.left) << 16 | k.right;
    if (c == key) return k.px;
    if (c < key) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return 0;
}

namespace {

float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// Signed distance from p to a rounded box (negative inside).
float roundRectDist(float px, float py, float x, float y, float w, float h, Corners c) {
  const float cx = x + w / 2, cy = y + h / 2;
  const float dx = px - cx, dy = py - cy;
  float r = dx < 0 ? (dy < 0 ? c.tl : c.bl) : (dy < 0 ? c.tr : c.br);
  r = std::min(r, std::min(w, h) / 2);
  const float qx = std::fabs(dx) - w / 2 + r, qy = std::fabs(dy) - h / 2 + r;
  const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
  return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Approximate signed distance to an axis-aligned ellipse.
float ellipseDist(float px, float py, float x, float y, float w, float h) {
  const float a = w / 2, b = h / 2;
  if (a <= 0 || b <= 0) return 1e9f;
  const float dx = px - (x + a), dy = py - (y + b);
  if (std::fabs(a - b) < 1e-3f) return std::sqrt(dx * dx + dy * dy) - a;
  const float k0 = std::sqrt((dx / a) * (dx / a) + (dy / b) * (dy / b));
  const float k1 = std::sqrt((dx / (a * a)) * (dx / (a * a)) + (dy / (b * b)) * (dy / (b * b)));
  if (k1 < 1e-6f) return -std::min(a, b);
  return k0 * (k0 - 1) / k1;
}

float segmentDist(float px, float py, float x0, float y0, float x1, float y1) {
  const float vx = x1 - x0, vy = y1 - y0, wx = px - x0, wy = py - y0;
  const float len2 = vx * vx + vy * vy;
  const float t = len2 > 0 ? clamp01((wx * vx + wy * vy) / len2) : 0;
  const float ex = wx - vx * t, ey = wy - vy * t;
  return std::sqrt(ex * ex + ey * ey);
}

// Decodes one UTF-8 sequence; advances s. Malformed bytes decode as '?'.
uint32_t nextCodepoint(const char*& s) {
  const auto b = static_cast<unsigned char>(*s++);
  if (b < 0x80) return b;
  int extra = (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
  if (extra < 0) return '?';
  uint32_t cp = b & (0x3F >> extra);
  for (; extra > 0; --extra) {
    const auto c = static_cast<unsigned char>(*s);
    if ((c & 0xC0) != 0x80) return '?';
    cp = (cp << 6) | (c & 0x3F);
    ++s;
  }
  return cp;
}

}  // namespace

void Surface::setOrientation(Orientation o) {
  orientation_ = o;
  w_ = screenWidth(o);
  h_ = screenHeight(o);
  shiftX_ = shiftY_ = 0;
  clip_ = {0, 0, w_, h_};
}

uint8_t Surface::at(int x, int y) const {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return kWhite;
  return px_[y * w_ + x];
}

void Surface::setClip(const Rect& r) {
  const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
  const int x1 = std::min(r.right(), w_), y1 = std::min(r.bottom(), h_);
  clip_ = {x0 - shiftX_, y0 - shiftY_, std::max(x1 - x0, 0), std::max(y1 - y0, 0)};
}

void Surface::setShiftY(int dy) {
  clip_.y += shiftY_ - dy;  // the clip stays where it is on the screen
  shiftY_ = dy;
}

void Surface::setShiftX(int dx) {
  clip_.x += shiftX_ - dx;
  shiftX_ = dx;
}

void Surface::clear(uint8_t tone) {
  if (shiftX_ == 0 && shiftY_ == 0 && clip_.x == 0 && clip_.y == 0 && clip_.w == w_ && clip_.h == h_) {
    std::memset(px_, tone, static_cast<size_t>(w_) * h_);
    return;
  }
  fill(clip_, tone);
}

void Surface::fill(const Rect& r, uint8_t tone) {
  const int x0 = std::max(r.x, clip_.x), y0 = std::max(r.y, clip_.y);
  const int x1 = std::min(r.right(), clip_.right()), y1 = std::min(r.bottom(), clip_.bottom());
  if (x0 >= x1) return;
  for (int y = y0; y < y1; ++y) std::memset(row(y) + x0, tone, static_cast<size_t>(x1 - x0));
}

void Surface::tones(int x, int y, const uint8_t* t, int n) {
  if (y < clip_.y || y >= clip_.bottom()) return;
  const int x0 = std::max(x, clip_.x), x1 = std::min(x + n, clip_.right());
  if (x0 >= x1) return;
  std::memcpy(row(y) + x0, t + (x0 - x), static_cast<size_t>(x1 - x0));
}

void Surface::invert(const Rect& r) {
  const int x0 = std::max(r.x, clip_.x), y0 = std::max(r.y, clip_.y);
  const int x1 = std::min(r.right(), clip_.right()), y1 = std::min(r.bottom(), clip_.bottom());
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) row(y)[x] = static_cast<uint8_t>(255 - row(y)[x]);
}

void Surface::checker(const Rect& r, uint8_t a, uint8_t b) {
  const int x0 = std::max(r.x, clip_.x), y0 = std::max(r.y, clip_.y);
  const int x1 = std::min(r.right(), clip_.right()), y1 = std::min(r.bottom(), clip_.bottom());
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) row(y)[x] = ((x + y + shiftX_ + shiftY_) & 1) ? b : a;
}

void Surface::checkerOdd(const Rect& r, uint8_t tone) {
  const int x0 = std::max(r.x, clip_.x), y0 = std::max(r.y, clip_.y);
  const int x1 = std::min(r.right(), clip_.right()), y1 = std::min(r.bottom(), clip_.bottom());
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      if ((x + y + shiftX_ + shiftY_) & 1) row(y)[x] = tone;
}

void Surface::checkerRoundRect(float x, float y, float w, float h, float r, uint8_t a, uint8_t b) {
  const Corners c = Corners::all(r);
  const int x0 = std::max(static_cast<int>(std::floor(x)), clip_.x);
  const int y0 = std::max(static_cast<int>(std::floor(y)), clip_.y);
  const int x1 = std::min(static_cast<int>(std::ceil(x + w)), clip_.right());
  const int y1 = std::min(static_cast<int>(std::ceil(y + h)), clip_.bottom());
  for (int py = y0; py < y1; ++py)
    for (int px = x0; px < x1; ++px)
      if (roundRectDist(px + 0.5f, py + 0.5f, x, y, w, h, c) <= 0)
        row(py)[px] = ((px + py + shiftX_ + shiftY_) & 1) ? b : a;
}

void Surface::checkerEllipse(float x, float y, float w, float h, uint8_t a, uint8_t b) {
  if (w <= 0 || h <= 0) return;
  const float cx = x + w / 2, cy = y + h / 2, rx = w / 2, ry = h / 2;
  const int x0 = std::max(static_cast<int>(std::floor(x)), clip_.x);
  const int y0 = std::max(static_cast<int>(std::floor(y)), clip_.y);
  const int x1 = std::min(static_cast<int>(std::ceil(x + w)), clip_.right());
  const int y1 = std::min(static_cast<int>(std::ceil(y + h)), clip_.bottom());
  for (int py = y0; py < y1; ++py)
    for (int px = x0; px < x1; ++px) {
      const float u = (px + 0.5f - cx) / rx, v = (py + 0.5f - cy) / ry;
      if (u * u + v * v <= 1) row(py)[px] = ((px + py + shiftX_ + shiftY_) & 1) ? b : a;
    }
}

void Surface::checkerPolygon(const float* xy, int n, uint8_t a, uint8_t b) {
  constexpr int kMax = 16;
  if (n < 3) return;
  n = std::min(n, kMax);
  float minY = xy[1], maxY = xy[1];
  for (int i = 1; i < n; ++i) {
    minY = std::min(minY, xy[2 * i + 1]);
    maxY = std::max(maxY, xy[2 * i + 1]);
  }
  const int y0 = std::max(static_cast<int>(std::floor(minY)), clip_.y);
  const int y1 = std::min(static_cast<int>(std::ceil(maxY)), clip_.bottom());
  for (int py = y0; py < y1; ++py) {
    // Where the row's center line crosses the edges, then the spans
    // between each pair of crossings, by the pixels' centers.
    const float cy = py + 0.5f;
    float xs[kMax];
    int k = 0;
    for (int i = 0; i < n; ++i) {
      const float ax = xy[2 * i], ay = xy[2 * i + 1];
      const float bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
      if ((ay <= cy) == (by <= cy)) continue;
      xs[k++] = ax + (cy - ay) * (bx - ax) / (by - ay);
    }
    std::sort(xs, xs + k);
    for (int j = 0; j + 1 < k; j += 2) {
      const int sx = std::max(static_cast<int>(std::ceil(xs[j] - 0.5f)), clip_.x);
      const int ex = std::min(static_cast<int>(std::ceil(xs[j + 1] - 0.5f)), clip_.right());
      for (int px = sx; px < ex; ++px) row(py)[px] = ((px + py + shiftX_ + shiftY_) & 1) ? b : a;
    }
  }
}

namespace {

// A pixel of tone p, covered `cov` (0 < cov < 1) by `tone`. Never inlined,
// so every shape's pixels come out of the same instructions.
__attribute__((noinline)) uint8_t mix(int p, int tone, float cov) {
  return static_cast<uint8_t>(std::lround(p + (tone - p) * cov));
}

}  // namespace

void Surface::blend(int x, int y, uint8_t tone, float cov) {
  if (cov <= 0 || !clip_.contains(x, y)) return;
  uint8_t& p = row(y)[x];
  if (cov >= 1) {
    p = tone;
    return;
  }
  p = mix(p, tone, cov);
}

template <typename Coverage>
void Surface::paint(float fx0, float fy0, float fx1, float fy1, uint8_t tone, Coverage cov, Core core) {
  const int x0 = std::max(static_cast<int>(std::floor(fx0)) - 1, clip_.x);
  const int y0 = std::max(static_cast<int>(std::floor(fy0)) - 1, clip_.y);
  const int x1 = std::min(static_cast<int>(std::ceil(fx1)) + 1, clip_.right());
  const int y1 = std::min(static_cast<int>(std::ceil(fy1)) + 1, clip_.bottom());
  if (x0 >= x1 || y0 >= y1) return;
  // The core's pixels are not evaluated: a solid core is set to the tone, a
  // hollow one left alone. Callers pass a core only where the coverage
  // there is 1 (solid) or 0 (hollow), so the result is the same, faster.
  for (int y = y0; y < y1; ++y) {
    // This row's span of the core: the wide box's where it has one, which
    // is the wider, else the tall box's.
    const Box* b = nullptr;
    if (core.kind != CoreKind::None) {
      if (y >= core.wide.y0 && y < core.wide.y1) {
        b = &core.wide;
      } else if (y >= core.tall.y0 && y < core.tall.y1) {
        b = &core.tall;
      }
    }
    const int cx0 = b ? std::max(b->x0, x0) : x1, cx1 = b ? std::min(b->x1, x1) : x1;
    if (cx0 >= cx1) {
      for (int x = x0; x < x1; ++x) blend(x, y, tone, cov(x + 0.5f, y + 0.5f));
      continue;
    }
    for (int x = x0; x < cx0; ++x) blend(x, y, tone, cov(x + 0.5f, y + 0.5f));
    if (core.kind == CoreKind::Solid) std::memset(row(y) + cx0, tone, static_cast<size_t>(cx1 - cx0));
    for (int x = cx1; x < x1; ++x) blend(x, y, tone, cov(x + 0.5f, y + 0.5f));
  }
}

namespace {

// The whole pixels whose centers lie at least `ix` inside the box's left
// and right edges and `iy` inside its top and bottom.
Surface::Box boxOf(float x, float y, float w, float h, float ix, float iy) {
  // A pixel px is inside when px + 0.5 >= x + ix and px + 0.5 <= x + w - ix.
  const int cx0 = static_cast<int>(std::ceil(x + ix - 0.5f));
  const int cx1 = static_cast<int>(std::floor(x + w - ix - 0.5f)) + 1;
  const int cy0 = static_cast<int>(std::ceil(y + iy - 0.5f));
  const int cy1 = static_cast<int>(std::floor(y + h - iy - 0.5f)) + 1;
  return {cx0, cy0, cx1, cy1};
}

// A rounded rectangle's core, radius at most `r`. A pixel center at least
// 1 px inside the straight edges and at least r + 1 from the corners along
// the other axis is at least 1 px inside the shape (roundRectDist <= -1),
// so its coverage is 1 with room to spare for rounding: the tall box is
// r + 1 in from the sides and 1 from top and bottom, the wide box the other
// way round.
Surface::Core roundRectCore(float x, float y, float w, float h, float r, Surface::CoreKind kind) {
  return {boxOf(x, y, w, h, r + 1, 1), boxOf(x, y, w, h, 1, r + 1), kind};
}

float maxRadius(Corners c, float w, float h) {
  return std::min(std::max(std::max(c.tl, c.tr), std::max(c.br, c.bl)), std::min(w, h) / 2);
}

}  // namespace

void Surface::fillRoundRect(float x, float y, float w, float h, Corners r, uint8_t tone) {
  paint(x, y, x + w, y + h, tone,
        [&](float px, float py) { return clamp01(0.5f - roundRectDist(px, py, x, y, w, h, r)); },
        roundRectCore(x, y, w, h, maxRadius(r, w, h), CoreKind::Solid));
}

void Surface::strokeRoundRect(float x, float y, float w, float h, Corners r, float t, uint8_t tone) {
  const Corners in = {std::max(r.tl - t, 0.0f), std::max(r.tr - t, 0.0f), std::max(r.br - t, 0.0f),
                      std::max(r.bl - t, 0.0f)};
  // Pixels well inside the inner edge have inner coverage 1, so nothing.
  paint(
      x, y, x + w, y + h, tone,
      [&](float px, float py) {
        const float outer = clamp01(0.5f - roundRectDist(px, py, x, y, w, h, r));
        const float inner = clamp01(0.5f - roundRectDist(px, py, x + t, y + t, w - 2 * t, h - 2 * t, in));
        return outer * (1 - inner);
      },
      roundRectCore(x + t, y + t, w - 2 * t, h - 2 * t, maxRadius(in, w - 2 * t, h - 2 * t), CoreKind::Hollow));
}

void Surface::fillEllipse(float x, float y, float w, float h, uint8_t tone) {
  paint(x, y, x + w, y + h, tone, [&](float px, float py) { return clamp01(0.5f - ellipseDist(px, py, x, y, w, h)); });
}

void Surface::strokeEllipse(float x, float y, float w, float h, float t, uint8_t tone) {
  paint(x, y, x + w, y + h, tone, [&](float px, float py) {
    const float outer = clamp01(0.5f - ellipseDist(px, py, x, y, w, h));
    const float inner = clamp01(0.5f - ellipseDist(px, py, x + t, y + t, w - 2 * t, h - 2 * t));
    return outer * (1 - inner);
  });
}

void Surface::line(float x0, float y0, float x1, float y1, float t, uint8_t tone) {
  const float xy[4] = {x0, y0, x1, y1};
  polyline(xy, 2, t, tone);
}

void Surface::polyline(const float* xy, int n, float t, uint8_t tone) {
  if (n < 1) return;
  float bx0 = xy[0], by0 = xy[1], bx1 = xy[0], by1 = xy[1];
  for (int i = 1; i < n; ++i) {
    bx0 = std::min(bx0, xy[2 * i]);
    bx1 = std::max(bx1, xy[2 * i]);
    by0 = std::min(by0, xy[2 * i + 1]);
    by1 = std::max(by1, xy[2 * i + 1]);
  }
  const float half = t / 2;
  paint(bx0 - half, by0 - half, bx1 + half, by1 + half, tone, [&](float px, float py) {
    float d = segmentDist(px, py, xy[0], xy[1], xy[0], xy[1]);
    for (int i = 0; i + 1 < n; ++i)
      d = std::min(d, segmentDist(px, py, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3]));
    return clamp01(0.5f - (d - half));
  });
}

void Surface::fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t tone) {
  // Orient counter-clockwise in screen space so each edge's inside is known.
  const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
  if (area == 0) return;
  if (area < 0) {
    std::swap(x1, x2);
    std::swap(y1, y2);
  }
  const float xs[3] = {x0, x1, x2}, ys[3] = {y0, y1, y2};
  paint(std::min({x0, x1, x2}), std::min({y0, y1, y2}), std::max({x0, x1, x2}), std::max({y0, y1, y2}), tone,
        [&](float px, float py) {
          float d = -1e9f;
          for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            const float ex = xs[j] - xs[i], ey = ys[j] - ys[i];
            const float len = std::sqrt(ex * ex + ey * ey);
            // Positive outside the edge.
            const float s = -((px - xs[i]) * ey - (py - ys[i]) * ex) / len;
            d = std::max(d, -s);
          }
          return clamp01(0.5f - d);
        });
}

void Surface::invertRoundRect(float x, float y, float w, float h, float r) {
  const Corners c = Corners::all(r);
  const int x0 = std::max(static_cast<int>(std::floor(x)), clip_.x);
  const int y0 = std::max(static_cast<int>(std::floor(y)), clip_.y);
  const int x1 = std::min(static_cast<int>(std::ceil(x + w)), clip_.right());
  const int y1 = std::min(static_cast<int>(std::ceil(y + h)), clip_.bottom());
  for (int py = y0; py < y1; ++py)
    for (int px = x0; px < x1; ++px) {
      const float cov = clamp01(0.5f - roundRectDist(px + 0.5f, py + 0.5f, x, y, w, h, c));
      uint8_t& p = row(py)[px];
      p = static_cast<uint8_t>(std::lround(p + (255 - 2 * p) * cov));
    }
}

void Surface::dashedRect(const Rect& r, int t, int dash, int gap, uint8_t tone) {
  const int period = dash + gap;
  for (int x = r.x; x < r.right(); x += period) {
    const int w = std::min(dash, r.right() - x);
    fill({x, r.y, w, t}, tone);
    fill({x, r.bottom() - t, w, t}, tone);
  }
  for (int y = r.y; y < r.bottom(); y += period) {
    const int h = std::min(dash, r.bottom() - y);
    fill({r.x, y, t, h}, tone);
    fill({r.right() - t, y, t, h}, tone);
  }
}

void Surface::softShadow(float x, float y, float w, float h, float r, float dx, float dy, float blur, float alpha) {
  const float sx = x + dx, sy = y + dy;
  const Corners c = Corners::all(r);
  paint(sx - blur, sy - blur, sx + w + blur, sy + h + blur, kBlack, [&](float px, float py) {
    // Smoothstep across [-blur/2, +blur/2] around the edge: close to a
    // Gaussian blur of a box for the sizes the design uses.
    const float d = roundRectDist(px, py, sx, sy, w, h, c);
    const float t = clamp01((d + blur / 2) / std::max(blur, 1.0f));
    return alpha * (1 - t * t * (3 - 2 * t));
  });
}

namespace {

// The advance of the widest figure, in 1/64 px, or 0 to set figures as
// they are.
int figureCell(const Font& f) {
  int cell = 0;
  for (uint32_t c = '0'; c <= '9'; ++c)
    if (const Glyph* g = findGlyph(f, c)) cell = std::max(cell, static_cast<int>(g->advance));
  return cell;
}

bool isFigure(uint32_t cp) { return cp >= '0' && cp <= '9'; }

}  // namespace

MarkRuns markRuns(const Font& f, const Glyph& g) {
  MarkRuns out{};
  // One blank row under the baseline, then the mark: under the letter's
  // body, where an underline would sit, but across the letter's ink only,
  // so marks under two letters side by side stay apart.
  const int y = f.ascent + 1;
  if (y >= f.lineHeight || g.w < 2) return out;
  auto ink = [&](int cx, int cy) {
    const int by = cy - (f.ascent + g.top);
    if (cx < 0 || cx >= g.w || by < 0 || by >= g.h) return false;
    const int bit = by * g.w + cx;
    return (f.bits[g.offset + static_cast<uint32_t>(bit >> 3)] & (0x80 >> (bit & 7))) != 0;
  };
  // A descender in the way (g, j, p, y) parts the mark around it with a
  // blank pixel on every side: a column is blocked by ink in it or beside
  // it, in the mark's row or the rows above and below.
  auto blocked = [&](int cx) {
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx)
        if (ink(cx + dx, y + dy)) return true;
    return false;
  };
  int n = 0;
  for (int x = 0; x < g.w && n < 3;) {
    if (blocked(x)) {
      ++x;
      continue;
    }
    int end = x;
    while (end < g.w && !blocked(end)) ++end;
    // A piece shorter than 2 px reads as a speck, not a mark.
    if (end - x >= 2) out.runs[n++] = {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(end - x)};
    x = end;
  }
  // Where the descender leaves no room (Compact's g, j and y), the mark
  // crosses it, across the whole ink.
  if (n == 0) out.runs[0] = {0, static_cast<int16_t>(y), static_cast<int16_t>(g.w)};
  return out;
}

void Surface::substituteMark(const Font& f, const Glyph& g, int gx, int baseline, uint8_t tone) {
  const int top = baseline - f.ascent;
  for (const MarkRun& m : markRuns(f, g))
    if (m.w) fill({gx + m.x, top + m.y, m.w, 1}, tone);
}

int Surface::textWidth(const Font& f, const char* s, int tracking) { return measure(f, s, tracking, 0); }

int Surface::textFiguresWidth(const Font& f, const char* s) { return measure(f, s, 0, figureCell(f)); }

int Surface::measure(const Font& f, const char* s, int tracking, int cell) {
  int pen = 0;  // 1/64 px
  bool first = true;
  uint32_t prev = 0;
  while (*s) {
    const Shown shown = shownGlyph(f, nextCodepoint(s));
    const Glyph* g = shown.glyph;
    if (!g) continue;
    const uint32_t cp = shown.codepoint;
    if (!first) {
      pen += tracking * 64;
      if (f.kernCount) pen += kerning(f, prev, cp) * 64;
    }
    pen += cell && isFigure(cp) ? cell : g->advance;
    prev = cp;
    first = false;
  }
  return (pen + 32) / 64;
}

int Surface::text(const Font& f, int x, int top, const char* s, uint8_t tone, int tracking) {
  return draw(f, x, top, s, tone, tracking, 0);
}

int Surface::textFigures(const Font& f, int x, int top, const char* s, uint8_t tone) {
  return draw(f, x, top, s, tone, 0, figureCell(f));
}

void Surface::textFiguresCentered(const Font& f, int boxX, int boxW, int top, const char* s, uint8_t tone) {
  textFigures(f, boxX + (boxW - textFiguresWidth(f, s)) / 2, top, s, tone);
}

int Surface::draw(const Font& f, int x, int top, const char* s, uint8_t tone, int tracking, int cell) {
  const int baseline = top + f.ascent;
  int pen = x * 64;
  bool first = true;
  uint32_t prev = 0;
  while (*s) {
    const Shown shown = shownGlyph(f, nextCodepoint(s));
    const Glyph* g = shown.glyph;
    if (!g) continue;
    const uint32_t cp = shown.codepoint;
    if (!first) {
      pen += tracking * 64;
      // Kerning, for a font that has pairs: one test for any other font.
      if (f.kernCount) pen += kerning(f, prev, cp) * 64;
    }
    prev = cp;
    first = false;
    // A figure set in a cell sits in its middle.
    const bool celled = cell && isFigure(cp);
    const int inset = celled ? (cell - static_cast<int>(g->advance)) / 2 : 0;
    // Rounded down, not toward 0, so text left of the area's edge (a page
    // under the keyboard's strip) keeps the same spacing.
    const int gx = ((pen + inset + 32) >> 6) + g->left, gy = baseline + g->top;
    pen += celled ? cell : g->advance;
    if (shown.marked) substituteMark(f, *g, gx, baseline, tone);
    // A glyph wholly outside the clip draws nothing.
    if (gx >= clip_.right() || gy >= clip_.bottom() || gx + g->w <= clip_.x || gy + g->h <= clip_.y) continue;
    // Whole pixels of ink, no coverage: the fonts are drawn for 1 bit.
    const uint8_t* bits = f.bits + g->offset;
    const int y0 = std::max(gy, clip_.y), y1 = std::min(gy + g->h, clip_.bottom());
    const int x0 = std::max(gx, clip_.x), x1 = std::min(gx + g->w, clip_.right());
    for (int y = y0; y < y1; ++y) {
      uint8_t* out = row(y);
      const int rowBit = (y - gy) * g->w - gx;
      for (int x = x0; x < x1; ++x) {
        const int bit = rowBit + x;
        if (bits[bit >> 3] & (0x80 >> (bit & 7))) out[x] = tone;
      }
    }
  }
  return (pen + 32) / 64;
}

void Surface::textTwice(const Font& f, int x, int top, const char* s, uint8_t tone, bool smooth) {
  int pen = 0;  // 1/64 of the font's pixels, from x
  uint32_t prev = 0;
  while (*s) {
    const Shown shown = shownGlyph(f, nextCodepoint(s));
    const Glyph* g = shown.glyph;
    if (!g) continue;
    const uint32_t cp = shown.codepoint;
    if (prev && f.kernCount) pen += kerning(f, prev, cp) * 64;
    prev = cp;
    const int gx = x + 2 * ((pen + 32) / 64 + g->left), gy = top + 2 * (f.ascent + g->top);
    pen += g->advance;
    const uint8_t* bits = f.bits + g->offset;
    if (shown.marked) {
      // The mark at twice the size, as the glyph is.
      for (const MarkRun& m : markRuns(f, *g))
        if (m.w) fill({gx + 2 * m.x, top + 2 * m.y, 2 * m.w, 2}, tone);
    }
    if (!smooth) {
      for (int i = 0; i < g->w * g->h; ++i)
        if (bits[i >> 3] & (0x80 >> (i & 7))) fill({gx + 2 * (i % g->w), gy + 2 * (i / g->w), 2, 2}, tone);
      continue;
    }
    // EPX: each pixel P becomes 4, from its neighbours above (a), right
    // (b), left (c) and below (d); outside the glyph is paper.
    auto ink = [&](int cx, int cy) {
      if (cx < 0 || cy < 0 || cx >= g->w || cy >= g->h) return false;
      const int i = cy * g->w + cx;
      return (bits[i >> 3] & (0x80 >> (i & 7))) != 0;
    };
    for (int cy = 0; cy < g->h; ++cy)
      for (int cx = 0; cx < g->w; ++cx) {
        const bool p = ink(cx, cy), a = ink(cx, cy - 1), b = ink(cx + 1, cy), c = ink(cx - 1, cy),
                   d = ink(cx, cy + 1);
        const bool q[4] = {c == a && c != d && a != b ? a : p, a == b && a != c && b != d ? b : p,
                           d == c && d != b && c != a ? c : p, b == d && b != a && d != c ? d : p};
        for (int k = 0; k < 4; ++k)
          if (q[k]) fill({gx + 2 * cx + (k & 1), gy + 2 * cy + (k >> 1), 1, 1}, tone);
      }
  }
}

void Surface::textCentered(const Font& f, int boxX, int boxW, int top, const char* s, uint8_t tone, int tracking) {
  text(f, boxX + (boxW - textWidth(f, s, tracking)) / 2, top, s, tone, tracking);
}

void Surface::textRight(const Font& f, int right, int top, const char* s, uint8_t tone, int tracking) {
  text(f, right - textWidth(f, s, tracking), top, s, tone, tracking);
}

uint8_t quantize4(uint8_t t) {
  if (t < 0x2B) return kBlack;
  if (t < 0x80) return kDark;
  if (t < 0xD5) return kLight;
  return kWhite;
}

void presentMono(const Surface& s, uint8_t* frame, int widthBytes) {
  presentMono(s, frame, widthBytes, {0, 0, s.width(), s.height()});
}

Rect panelRect(Orientation o, const Rect& r) {
  const int w = screenWidth(o), h = screenHeight(o);
  const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
  const int x1 = std::min(r.right(), w), y1 = std::min(r.bottom(), h);
  if (x0 >= x1 || y0 >= y1) return {0, 0, 0, 0};
  // Two opposite corners' pixels, then the box between them.
  const Point a = screenToPanel(o, x0, y0), b = screenToPanel(o, x1 - 1, y1 - 1);
  const int px0 = std::min(a.x, b.x), py0 = std::min(a.y, b.y);
  return {px0, py0, std::max(a.x, b.x) - px0 + 1, std::max(a.y, b.y) - py0 + 1};
}

void presentMono(const Surface& s, uint8_t* frame, int widthBytes, const Rect& area) {
  const uint8_t* p = s.pixels();
  const int w = s.width();
  // The frame's bytes the area touches: whole bytes of the panel's rows.
  const Rect n = panelRect(s.orientation(), area);
  if (n.w == 0) return;
  const int b0 = n.x / 8, b1 = (n.right() + 7) / 8;
  switch (s.orientation()) {
    case Orientation::Upright:
      // Panel byte (ny, b) holds portrait column x = 479 - ny, rows 8b to
      // 8b + 7, MSB first. Each byte is built whole from eight rows read
      // side by side, so the tones are read in order and every byte
      // written once.
      for (int b = b0; b < b1; ++b) {
        const uint8_t* rows = p + static_cast<size_t>(b) * 8 * w;
        for (int x = kPortraitW - n.bottom(); x < kPortraitW - n.y; ++x) {
          uint8_t byte = 0;
          for (int k = 0; k < 8; ++k) byte = static_cast<uint8_t>(byte << 1 | (rows[k * w + x] >> 7));
          frame[(kPortraitW - 1 - x) * widthBytes + b] = byte;
        }
      }
      return;
    case Orientation::RightEdgeUp:
      // The screen is the panel's frame: byte (y, b) is row y, x 8b to 8b + 7.
      for (int y = n.y; y < n.bottom(); ++y) {
        const uint8_t* row = p + static_cast<size_t>(y) * w;
        for (int b = b0; b < b1; ++b) {
          uint8_t byte = 0;
          for (int k = 0; k < 8; ++k) byte = static_cast<uint8_t>(byte << 1 | (row[8 * b + k] >> 7));
          frame[y * widthBytes + b] = byte;
        }
      }
      return;
    case Orientation::RightEdgeDown:
      // Turned the other way: panel (nx, ny) is screen (799 - nx, 479 - ny).
      for (int ny = n.y; ny < n.bottom(); ++ny) {
        const uint8_t* row = p + static_cast<size_t>(kPanelH - 1 - ny) * w;
        for (int b = b0; b < b1; ++b) {
          uint8_t byte = 0;
          for (int k = 0; k < 8; ++k) byte = static_cast<uint8_t>(byte << 1 | (row[kPanelW - 1 - (8 * b + k)] >> 7));
          frame[ny * widthBytes + b] = byte;
        }
      }
      return;
  }
}

void presentGray(const Surface& s, uint8_t* base, uint8_t* lsb, uint8_t* msb, int widthBytes) {
  const size_t n = static_cast<size_t>(widthBytes) * kPanelH;
  if (base) std::memset(base, 0xFF, n);
  std::memset(lsb, 0, n);
  std::memset(msb, 0, n);
  const uint8_t* p = s.pixels();
  const int w = s.width(), h = s.height();
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const uint8_t q = quantize4(p[y * w + x]);
      const Point np = screenToPanel(s.orientation(), x, y);
      const size_t i = static_cast<size_t>(np.y) * widthBytes + np.x / 8;
      const uint8_t bit = static_cast<uint8_t>(0x80u >> (np.x & 7));
      if (base && q < 0x80) base[i] &= static_cast<uint8_t>(~bit);
      if (q == kDark || q == kWhite) lsb[i] |= bit;
      if (q == kLight || q == kWhite) msb[i] |= bit;
    }
}

}  // namespace ui
