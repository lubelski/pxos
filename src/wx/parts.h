// The parts of WxOS's screens that every app shares: the status line, the
// app's line under it, a list's rows, the scroll bar, the foot with its
// button, and the small marks (docs/wxos.md). Geometry from the design's
// round 3 (Figma, rows J and K), in px on the upright 480 x 800 screen.
// Pure C++.
#pragma once

#include "../ui/gfx.h"
#include "../ui/marks.h"

namespace wx {

namespace geo {
constexpr int kStatusH = 30;     // the status line: black, white on it, no rule
constexpr int kTitleX = 16;
constexpr int kAppLineTop = 30;  // the app's line: its title and the ellipsis
constexpr int kAppRuleY = 82;    // a 2 px rule under the app's line
constexpr int kContentTop = 84;
constexpr int kRowH = 56;
}  // namespace geo

// Where WxOS's screens lay out: the screen inside the black border
// (docs/wxos.md, "Screen edges"), 480 x 800 at (0, 0) with no border.
// Screens draw in the area's own coordinates, (0, 0) its top-left. The
// parts along its top and left keep their place; those along its right
// and bottom keep their distance from its right and bottom edges, so with
// no border every number is the design's.
struct Area {
  int x = 0, y = 0;  // its top-left on the screen
  int w = ui::kScreenW, h = ui::kScreenH;

  constexpr ui::Rect onScreen() const { return {x, y, w, h}; }
  // A row's text and rule end here, clear of the scroll bar: 456.
  constexpr int textRight() const { return w - 24; }
  // The ellipsis: three 6 px circles 10 px apart, the middle one's centre
  // at x 444, y 56, the app's line's middle; its tap target the line's
  // right end.
  constexpr int ellipsisCx() const { return w - 36; }
  static constexpr int kEllipsisCy = (geo::kAppLineTop + geo::kAppRuleY) / 2;
  constexpr ui::Rect ellipsisTap() const {
    return {w - 80, geo::kAppLineTop, 80, geo::kAppRuleY - geo::kAppLineTop};
  }
  // The scroll bar: its rail the 1 px column x 472, from the content's top
  // to the foot's rule.
  constexpr int scrollRail() const { return w - 8; }
  // The foot: a 1 px rule at y 738 and its button.
  constexpr int footRuleY() const { return h - 62; }
  constexpr ui::Rect footButton() const { return {16, h - 53, 84, 44}; }
  // A list's rows: 11 a page, from y 84 to 700, fewer on a shorter area.
  constexpr int rowsPerPage() const { return (h - 100 - geo::kContentTop) / geo::kRowH; }
  constexpr int rowsBottom() const { return geo::kContentTop + rowsPerPage() * geo::kRowH; }
};

// WxOS's thin scroll bar (marks.h): arrowheads 9 px across and 7 tall, 8 px
// in from the ends; the rail 19 px in; a 5 px thumb.
constexpr ui::marks::ScrollBarShape kScrollBarShape = {4.5f, 8, 8, 7, 0.5f, 19, 5, 12};

// The status line: black, the time in the centre in Small and the battery
// at the right (`percent` -1 when not known), both white.
void statusLine(ui::Surface& s, const Area& a, const char* time, int percent);
// The app's line: its title at the left in Title, a filter's name beside
// it in Small (empty for none), the ellipsis at the right, a 2 px rule.
void appLine(ui::Surface& s, const Area& a, const char* title, const char* filter);
void ellipsis(ui::Surface& s, float cx, float cy, float d = 6, float gap = 10);
// A list's row `i` of the page: its rule under it, from x 16 to the
// area's textRight().
ui::Rect rowRect(const Area& a, int i);
void rowRule(ui::Surface& s, const Area& a, int i);
// The scroll bar for `page` of `pages`, shown only when there is more than one.
void scrollBar(ui::Surface& s, const Area& a, int page, int pages);
// The foot: a 1 px rule and a button at its left (empty label: none).
void foot(ui::Surface& s, const Area& a, const char* button);
// A button: a 2 px border with square corners, its label centred in Main.
void button(ui::Surface& s, const ui::Rect& r, const char* label);
// A check box `size` px square with a 2 px border, ticked or not.
void checkBox(ui::Surface& s, int x, int y, int size, bool ticked);
// The launcher's marks: a magnifier 22 px across, an X 20 px across, and
// the mark for all the apps, four squares in 40 x 36.
void searchMark(ui::Surface& s, int x, int y);
void closeMark(ui::Surface& s, int x, int y);
// `tone` the squares': white on black for the launcher's mark while the
// launcher is open.
void allAppsMark(ui::Surface& s, int x, int y, uint8_t tone = ui::kBlack);
// A 1 px outline.
void frame(ui::Surface& s, const ui::Rect& r, int t = 1);
// A card's close box on Home, centred on (cx, cy): for now a black circle
// 28 px across with a white X. The shape is not chosen yet (a white square
// or circle with a 2 px border are the others), so it is drawn here alone.
constexpr int kCloseBoxD = 28;
void closeBox(ui::Surface& s, int cx, int cy);

}  // namespace wx
