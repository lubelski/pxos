// The drawing layer every screen draws through. Pure C++ with no Arduino or
// SDK headers, so the host tests and the simulator draw with the same code.
//
// A Surface is the screen as the reader sees it (orientation.h): 480 x 800
// upright, 800 x 480 turned, one byte of tone per pixel (0 black .. 255
// white), in the same 384,000 bytes either way. Shapes are anti-aliased into it from their exact
// (fractional) Figma geometry. Presenting turns the tones into what the panel
// takes, in one of two render modes chosen in one place (config.h):
//
//   Mono   1 bit per pixel: tone >= 128 is white. Screens draw no gray fills
//          and give lists and menus a hard stippled shadow (owner, 2026-12-09).
//   Gray4  the panel's 4 levels: black, dark, light, white, each pixel taking
//          the nearest. Gray fills and soft shadows as drawn in the design.
#pragma once

#include <cstdint>

#include "font.h"
#include "orientation.h"

namespace ui {

// The upright screen. Turned, the screen is kScreenH x kScreenW
// (Surface::width(), height()).
constexpr int kScreenW = 480;
constexpr int kScreenH = 800;

enum class RenderMode : uint8_t { Mono, Gray4 };
const char* renderModeName(RenderMode m);

// The four tones the panel can show in Gray4. The design's grays map onto
// them: #bfbfbf (primary button, scroll track) -> kLight, #666 (field frame)
// -> kDark, and #e6e6e6 ("slight gray") has no level of its own, so it is a
// checkerboard of kLight and kWhite.
constexpr uint8_t kBlack = 0x00;
constexpr uint8_t kDark = 0x55;
constexpr uint8_t kLight = 0xAA;
constexpr uint8_t kWhite = 0xFF;

struct Size {
  int w, h;
  bool operator==(const Size& o) const { return w == o.w && h == o.h; }
};

struct Rect {
  int x, y, w, h;
  constexpr bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  constexpr int right() const { return x + w; }
  constexpr int bottom() const { return y + h; }
};

// Corner radii, clockwise from top-left.
struct Corners {
  float tl, tr, br, bl;
  static constexpr Corners all(float r) { return {r, r, r, r}; }
};

// The mark under a letter drawn in place of one the font lacks (a
// substitute, shownGlyph()): 1 px lines, x from the glyph's bitmap's left
// and y from the top of the font's line. A run with w 0 is none.
struct MarkRun {
  int16_t x, y, w;
};
struct MarkRuns {
  MarkRun runs[3];
  const MarkRun* begin() const { return runs; }
  const MarkRun* end() const { return runs + 3; }
};
MarkRuns markRuns(const Font& f, const Glyph& g);

class Surface {
 public:
  // `pixels` holds kScreenW * kScreenH bytes, row by row, as the screen is
  // held: 480 a row upright, 800 turned.
  Surface(uint8_t* pixels, RenderMode mode, Orientation o = Orientation::Upright) : px_(pixels), mode_(mode) {
    setOrientation(o);
  }

  RenderMode mode() const { return mode_; }
  // Holds the screen another way: the size changes, the clip becomes the
  // whole screen and the shifts 0. The pixels are not moved; draw again.
  void setOrientation(Orientation o);
  Orientation orientation() const { return orientation_; }
  int width() const { return w_; }
  int height() const { return h_; }
  bool gray() const { return mode_ == RenderMode::Gray4; }
  const uint8_t* pixels() const { return px_; }
  uint8_t at(int x, int y) const;

  // Drawing is limited to the clip rectangle, the whole screen unless set.
  // Pixels outside it keep their tones, and every pixel inside it ends as a
  // draw without a clip would leave it, so redrawing a screen clipped to a
  // rectangle updates just that rectangle of a surface holding the screen's
  // last draw.
  void setClip(const Rect& r);
  void clearClip() { setClip({0, 0, w_, h_}); }
  // The clip rectangle, in the coordinates shapes are drawn in.
  const Rect& clip() const { return clip_; }

  // Draws everything `dy` px lower on the screen (higher when negative),
  // as a view of a taller page scrolled by -dy. Clip rectangles are given
  // in screen coordinates and stay where they are on the screen; at() reads
  // the screen. 0 by default. Drawing with a whole-pixel shift gives the
  // same pixels as drawing unshifted and moving them.
  void setShiftY(int dy);
  int shiftY() const { return shiftY_; }
  // The same across: everything `dx` px to the right. Screens draw in their
  // area's coordinates with the area's corner as the shift (App::area()).
  void setShiftX(int dx);
  int shiftX() const { return shiftX_; }

  // Fills the clip rectangle.
  void clear(uint8_t tone = kWhite);
  // Whole pixels, no anti-aliasing.
  void fill(const Rect& r, uint8_t tone);
  void invert(const Rect& r);
  // Row y from x across: n pixels of the tones given, those inside the clip.
  void tones(int x, int y, const uint8_t* tones, int n);
  void checker(const Rect& r, uint8_t a, uint8_t b);
  // Half a checkerboard: `tone` where a pixel's x + y on the screen is odd,
  // checker()'s b, and the other pixels left as they are.
  void checkerOdd(const Rect& r, uint8_t tone);
  // A checkerboard of tones a and b inside a rounded rectangle (whole pixels).
  void checkerRoundRect(float x, float y, float w, float h, float r, uint8_t a, uint8_t b);
  // The same inside an ellipse in the box (x, y, w, h), and inside a
  // polygon of n points (xy pairs, at most 16, even-odd). A pixel is inside
  // when its center is. The checkerboard's phase is the screen's, as
  // checker()'s: a pixel is `a` where its x + y on the screen is even, so
  // checkered shapes side by side, or drawn in two calls, line up.
  void checkerEllipse(float x, float y, float w, float h, uint8_t a, uint8_t b);
  void checkerPolygon(const float* xy, int n, uint8_t a, uint8_t b);

  // Anti-aliased shapes in fractional pixels. Strokes lie inside the shape's
  // box, as Figma draws a frame's border.
  void fillRoundRect(float x, float y, float w, float h, Corners r, uint8_t tone);
  void strokeRoundRect(float x, float y, float w, float h, Corners r, float t, uint8_t tone);
  void fillEllipse(float x, float y, float w, float h, uint8_t tone);
  void strokeEllipse(float x, float y, float w, float h, float t, uint8_t tone);
  // A line `t` wide with round caps.
  void line(float x0, float y0, float x1, float y1, float t, uint8_t tone);
  // Joined round-capped segments through n points (xy pairs).
  void polyline(const float* xy, int n, float t, uint8_t tone);
  void fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t tone);
  // Inverts every pixel inside a rounded rectangle (the pressed look).
  void invertRoundRect(float x, float y, float w, float h, float r);
  void dashedRect(const Rect& r, int t, int dash, int gap, uint8_t tone);
  // A blurred dark shape under a box: offset by (dx, dy), `blur` px soft,
  // at most `alpha` (0..1) dark. Gray4 only; callers draw a hard shadow in Mono.
  void softShadow(float x, float y, float w, float h, float r, float dx, float dy, float blur, float alpha);

  // Text in whole pixels of `tone` (the fonts are 1 bit). `top` is the top
  // of the font's line; the baseline is font.ascent below it. A character
  // the font lacks draws as its base letter with a mark under it when it
  // is a Latin letter built on one the font has (ő as o, shownGlyph()), and
  // as its fallback box otherwise. `tracking` adds whole pixels
  // between letters. Returns the x after the last glyph.
  int text(const Font& f, int x, int top, const char* utf8, uint8_t tone, int tracking = 0);
  void textCentered(const Font& f, int boxX, int boxW, int top, const char* utf8, uint8_t tone, int tracking = 0);
  // The same at twice the font's pixels, each a 2 x 2 block, so twice as
  // wide and twice as tall. No figure cells, no tracking. `smooth` scales
  // each glyph with EPX (Scale2x) instead: where a stroke steps on a
  // diagonal, the step's inner corner is filled and its outer one cut, so
  // a diagonal or a curve steps by one pixel, not two.
  void textTwice(const Font& f, int x, int top, const char* utf8, uint8_t tone, bool smooth = false);
  void textRight(const Font& f, int right, int top, const char* utf8, uint8_t tone, int tracking = 0);
  static int textWidth(const Font& f, const char* utf8, int tracking = 0);
  // The same with the figures 0-9 set in cells as wide as the font's
  // widest figure, each centered in its cell: a number that changes in
  // place (the bar's clock) keeps its width in a font whose figures differ
  // in width (Block). A font whose figures are all one width draws exactly
  // as text() does.
  int textFigures(const Font& f, int x, int top, const char* utf8, uint8_t tone);
  void textFiguresCentered(const Font& f, int boxX, int boxW, int top, const char* utf8, uint8_t tone);
  static int textFiguresWidth(const Font& f, const char* utf8);

 private:
  static int measure(const Font& f, const char* utf8, int tracking, int figureCell);
  int draw(const Font& f, int x, int top, const char* utf8, uint8_t tone, int tracking, int figureCell);
  // A substitute's mark, for its glyph at bitmap left gx on `baseline`.
  void substituteMark(const Font& f, const Glyph& g, int gx, int baseline, uint8_t tone);

 public:
  // Whole pixels inside a shape that paint() need not evaluate: Solid is
  // fully covered, Hollow not covered at all. A rounded rectangle's is a
  // cross: a tall box clear of the corners left and right, and a wide one
  // clear of them above and below.
  enum class CoreKind : uint8_t { None, Solid, Hollow };
  struct Box {
    int x0, y0, x1, y1;  // x1, y1 exclusive
  };
  struct Core {
    Box tall, wide;
    CoreKind kind;
  };

 private:
  void blend(int x, int y, uint8_t tone, float coverage);
  // Where drawing x 0 of row `y` (drawing coordinates) is in the screen.
  uint8_t* row(int y) const { return px_ + (y + shiftY_) * w_ + shiftX_; }
  template <typename Coverage>
  void paint(float x0, float y0, float x1, float y1, uint8_t tone, Coverage cov,
             Core core = {{0, 0, 0, 0}, {0, 0, 0, 0}, CoreKind::None});

  uint8_t* px_;
  RenderMode mode_;
  Orientation orientation_ = Orientation::Upright;
  int w_ = kScreenW, h_ = kScreenH;
  Rect clip_ = {0, 0, kScreenW, kScreenH};  // in drawing coordinates
  int shiftX_ = 0, shiftY_ = 0;
};

// The nearest of the four Gray4 tones.
uint8_t quantize4(uint8_t tone);

// The panel's native frame is 800x480, 1 bit per pixel, MSB first, 1 = white
// (FreeInk's layout). A screen pixel goes where screenToPanel() puts it for
// the surface's orientation: upright, portrait (x, y) is panel (y, 479 - x);
// right edge up, the screen is the panel's own frame.
void presentMono(const Surface& s, uint8_t* frame, int widthBytes);
// The same for the pixels of `area` only, widened to whole bytes of the
// frame (panelRect()). The rest of `frame` is left as it was, so it must
// hold the presentation of the surface's earlier draw.
void presentMono(const Surface& s, uint8_t* frame, int widthBytes, const Rect& area);
// The panel rectangle a screen rectangle covers, held as `o`.
Rect panelRect(Orientation o, const Rect& screen);
// FreeInk's absolute grayscale planes, (LSB, MSB): black (0,0), dark (1,0),
// light (0,1), white (1,1). `base` gets the 1-bit image the driver shows
// before the gray pass; null for the planes alone.
void presentGray(const Surface& s, uint8_t* base, uint8_t* lsb, uint8_t* msb, int widthBytes);

}  // namespace ui
