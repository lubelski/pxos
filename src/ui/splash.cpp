// The splash screen (splash.h).

#include "splash.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <string>

#include "fonts.h"

namespace ui {

namespace {

// Each font pixel of the wordmark is a block this many pixels square, and
// its shadow is the same shape this far right and down.
constexpr int kScale = 5;
constexpr int kShadow = 10;
// The top of each line of text on the upright screen. Turned, the first two
// keep their place about the middle of the screen, and the build's number
// its distance from the foot.
constexpr int kWordmarkTop = 250;
constexpr int kStartingTop = 470;
constexpr int kBuildTop = 742;

// Calls ink(x, y) for each pixel of a line of text, x from where the text
// starts and y from the line's top. Returns how far the text runs.
template <typename Ink>
int eachPixel(const Font& f, const std::u32string& text, Ink ink) {
  int pen = 0;  // 1/64 px
  char32_t prev = 0;
  for (const char32_t c : text) {
    const Glyph* g = drawnGlyph(f, c);
    if (!g) continue;
    if (prev) pen += kerning(f, prev, c) * 64;
    prev = c;
    const int left = (pen + 32) / 64 + g->left, top = f.ascent + g->top;
    const uint8_t* bits = f.bits + g->offset;
    for (int bit = 0; bit < g->w * g->h; ++bit)
      if (bits[bit >> 3] & (0x80 >> (bit & 7))) ink(left + bit % g->w, top + bit / g->w);
    pen += g->advance;
  }
  return (pen + 32) / 64;
}

// The panel's framebuffer, inked in the screen's coordinates.
struct Panel {
  uint8_t* frame;
  int widthBytes;
  Orientation o;

  int width() const { return screenWidth(o); }
  int height() const { return screenHeight(o); }
  void ink(int x, int y) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    const Point p = screenToPanel(o, x, y);
    frame[p.y * widthBytes + p.x / 8] &= static_cast<uint8_t>(~(0x80 >> (p.x & 7)));
  }
  void fill(const Rect& r) {
    for (int y = r.y; y < r.y + r.h; ++y)
      for (int x = r.x; x < r.x + r.w; ++x) ink(x, y);
  }
};

// Centered in `area`, across.
void centered(Panel& p, const Rect& area, const Font& f, int top, const std::u32string& text) {
  const int w = eachPixel(f, text, [](int, int) {});
  eachPixel(f, text, [&](int x, int y) { p.ink(area.x + (area.w - w) / 2 + x, top + y); });
}

// Centered in `area` by its ink and its shadow's together.
void wordmark(Panel& p, const Rect& area, int top, const std::u32string& text) {
  const Font& f = *fonts::family(FontFamily::Classic).bold;
  int left = INT_MAX, right = 0;
  eachPixel(f, text, [&](int x, int) {
    left = std::min(left, x);
    right = std::max(right, x + 1);
  });
  const int x0 = area.x + (area.w - (right - left) * kScale - kShadow) / 2 - left * kScale;
  eachPixel(f, text, [&](int x, int y) {
    for (int dy = 0; dy < kScale; ++dy)
      for (int dx = 0; dx < kScale; ++dx) {
        const int px = x0 + x * kScale + dx, py = top + y * kScale + dy;
        p.ink(px, py);
        // The shadow is a checkerboard, in phase with Surface::checker()'s.
        if ((px + py) % 2 == 0) p.ink(px + kShadow, py + kShadow);
      }
  });
}

}  // namespace

void drawSplash(uint8_t* frame, int widthBytes, Orientation o, const char* buildId, const char32_t* name,
                const Insets& border, bool dark) {
  std::memset(frame, 0xFF, static_cast<size_t>(widthBytes) * kPanelH);
  Panel p{frame, widthBytes, o};
  // The screen inside the border, as borderedScreenRect() has it, and the
  // border itself, as blackBorder() draws it.
  const Insets& in = border;
  const Rect area = {in.left, in.top, p.width() - in.left - in.right, p.height() - in.top - in.bottom};
  p.fill({0, 0, p.width(), in.top});
  p.fill({0, p.height() - in.bottom, p.width(), in.bottom});
  p.fill({0, 0, in.left, p.height()});
  p.fill({p.width() - in.right, 0, in.right, p.height()});
  const Font& standard = *fonts::family(FontFamily::Classic).standard;
  const int middle = area.y + (area.h - kPortraitH) / 2;
  wordmark(p, area, middle + kWordmarkTop, name);
  centered(p, area, standard, middle + kStartingTop, U"Starting…");
  std::u32string number;
  for (; *buildId && *buildId != ' '; ++buildId) number += static_cast<unsigned char>(*buildId);
  centered(p, area, standard, area.y + area.h - kPortraitH + kBuildTop, number);
  if (!dark) return;
  // Dark (dark.h): all of it turned over, then the border black again.
  for (size_t i = 0; i < static_cast<size_t>(widthBytes) * kPanelH; ++i) frame[i] = static_cast<uint8_t>(~frame[i]);
  p.fill({0, 0, p.width(), in.top});
  p.fill({0, p.height() - in.bottom, p.width(), in.bottom});
  p.fill({0, 0, in.left, p.height()});
  p.fill({p.width() - in.right, 0, in.right, p.height()});
}

}  // namespace ui
