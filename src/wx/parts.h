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
constexpr int kStatusH = 24;     // the status line; a 1 px rule under it at y 24
constexpr int kTitleX = 16;
constexpr int kAppLineTop = 25;  // the app's line: its title and the ellipsis
constexpr int kAppRuleY = 82;    // a 2 px rule under the app's line
constexpr int kContentTop = 84;
constexpr int kRowH = 56;
constexpr int kRowsBottom = 700;  // 11 rows a page
constexpr int kRowsPerPage = (kRowsBottom - kContentTop) / kRowH;
constexpr int kFootRuleY = 738;   // a 1 px rule over the foot
constexpr ui::Rect kFootButton = {16, 747, 84, 44};
constexpr int kTextRight = 456;   // a row's text and rule end here, clear of the scroll bar
// The ellipsis: three 6 px circles 10 px apart, the middle one's centre at
// x 444, y 53; its tap target the line's right end.
constexpr int kEllipsisCx = 444, kEllipsisCy = 53;
constexpr ui::Rect kEllipsisTap = {400, kAppLineTop, 80, kAppRuleY - kAppLineTop};
// The scroll bar: its rail the 1 px column x 472, from the content's top to
// the foot's rule.
constexpr int kScrollRail = 472;
}  // namespace geo

// WxOS's thin scroll bar (marks.h): arrowheads 9 px across and 7 tall, 8 px
// in from the ends; the rail 19 px in; a 5 px thumb.
constexpr ui::marks::ScrollBarShape kScrollBarShape = {4.5f, 8, 8, 7, 0.5f, 19, 5, 12};

// The status line: the time in the centre in Mini, the battery at the
// right (`percent` -1 when not known), a 1 px rule under it.
void statusLine(ui::Surface& s, const char* time, int percent);
// The app's line: its title at the left in Title, a filter's name beside
// it in Small (empty for none), the ellipsis at the right, a 2 px rule.
void appLine(ui::Surface& s, const char* title, const char* filter);
void ellipsis(ui::Surface& s, float cx, float cy, float d = 6, float gap = 10);
// A list's row `i` of the page: its rule under it, from x 16 to 456.
ui::Rect rowRect(int i);
void rowRule(ui::Surface& s, int i);
// The scroll bar for `page` of `pages`, shown only when there is more than one.
void scrollBar(ui::Surface& s, int page, int pages);
// The foot: a 1 px rule and a button at its left (empty label: none).
void foot(ui::Surface& s, const char* button);
// A button: a 2 px border with square corners, its label centred in Main.
void button(ui::Surface& s, const ui::Rect& r, const char* label);
// A check box `size` px square with a 2 px border, ticked or not.
void checkBox(ui::Surface& s, int x, int y, int size, bool ticked);
// The launcher's marks: a magnifier 22 px across, an X 20 px across, and
// the mark for all the apps, four squares in 40 x 36.
void searchMark(ui::Surface& s, int x, int y);
void closeMark(ui::Surface& s, int x, int y);
void allAppsMark(ui::Surface& s, int x, int y);
// A 1 px outline.
void frame(ui::Surface& s, const ui::Rect& r, int t = 1);

}  // namespace wx
