#include "parts.h"

#include <algorithm>
#include <string>

#include "../ui/text_fit.h"
#include "type.h"

namespace wx {

using ui::kBlack;
using ui::kWhite;
using ui::Rect;
using ui::Surface;

void frame(Surface& s, const Rect& r, int t) {
  s.fill({r.x, r.y, r.w, t}, kBlack);
  s.fill({r.x, r.bottom() - t, r.w, t}, kBlack);
  s.fill({r.x, r.y, t, r.h}, kBlack);
  s.fill({r.right() - t, r.y, t, r.h}, kBlack);
}

void statusLine(Surface& s, const Area& a, const char* time, int percent) {
  s.fill({0, 0, a.w, geo::kStatusH}, kBlack);
  s.textFiguresCentered(type::small(), 0, a.w, type::capsTop(type::small(), 0, geo::kStatusH), time, kWhite);
  // The battery: a 22 x 12 outline with a 2 x 4 tip, filled from the left
  // by the level; empty with a dot in the middle when it is not known.
  const Rect b = {a.w - 36, (geo::kStatusH - 12) / 2, 22, 12};
  s.fill({b.x, b.y, b.w, 1}, kWhite);
  s.fill({b.x, b.bottom() - 1, b.w, 1}, kWhite);
  s.fill({b.x, b.y, 1, b.h}, kWhite);
  s.fill({b.right() - 1, b.y, 1, b.h}, kWhite);
  s.fill({b.right(), b.y + 4, 2, 4}, kWhite);
  if (percent >= 0) {
    const int w = (std::clamp(percent, 0, 100) * 16 + 50) / 100;
    if (w > 0) s.fill({b.x + 3, b.y + 3, w, 6}, kWhite);
  } else {
    s.fill({b.x + 10, b.y + 5, 2, 2}, kWhite);
  }
}

void ellipsis(Surface& s, float cx, float cy, float d, float gap) {
  for (int i = -1; i <= 1; ++i) s.fillEllipse(cx + i * gap - d / 2, cy - d / 2, d, d, kBlack);
}

void appLine(Surface& s, const Area& a, const char* title, const char* filter) {
  const int band = geo::kAppRuleY - geo::kAppLineTop;
  const int top = type::capsTop(type::title(), geo::kAppLineTop, band);
  const int x = s.text(type::title(), geo::kTitleX, top, title, kBlack);
  if (filter && *filter) {
    // On the title's baseline.
    const int base = top + type::title().ascent;
    s.text(type::small(), x + 12, base - type::small().ascent, filter, kBlack);
  }
  ellipsis(s, a.ellipsisCx(), Area::kEllipsisCy);
  s.fill({0, geo::kAppRuleY, a.w, 2}, kBlack);
}

Rect rowRect(const Area& a, int i) { return {0, geo::kContentTop + i * geo::kRowH, a.textRight(), geo::kRowH}; }

void rowRule(Surface& s, const Area& a, int i) {
  const Rect r = rowRect(a, i);
  s.fill({geo::kTitleX, r.bottom() - 1, a.textRight() - geo::kTitleX, 1}, kBlack);
}

void scrollBar(Surface& s, const Area& a, int page, int pages) {
  scrollBar(s, a, page, pages, geo::kContentTop, a.footRuleY());
}

void scrollBar(Surface& s, const Area& a, int page, int pages, int top, int bottom) {
  if (pages <= 1) return;
  ui::marks::scrollBar(s, static_cast<float>(page) / pages, 1.0f / pages, top, bottom, a.scrollRail(),
                       kScrollBarShape);
}

void chevronLeft(Surface& s, int x, int cy) {
  const float xy[6] = {x + 10.0f, cy - 9.0f, x + 2.0f, static_cast<float>(cy), x + 10.0f, cy + 9.0f};
  s.polyline(xy, 3, 2.5f, kBlack);
}

void recordLine(Surface& s, const Area& a, const char* app, const char* title) {
  // The app's name in Small's line from y 38, the title in Title's from y
  // 62: 8 px over and under the two, 2 px between.
  constexpr int kSmallTop = geo::kAppLineTop + 8, kTitleTop = kSmallTop + type::kSmallLine + 2;
  chevronLeft(s, 16, Area::kRecordMidY);
  s.text(type::small(), geo::kRecordTextX, type::capsTop(type::small(), kSmallTop, type::kSmallLine), app, kBlack);
  // Cut 16 px short of the first dot.
  const int right = a.ellipsisCx() - 10 - 3 - 16;
  const std::string t = ui::fitted(type::title(), title, right - geo::kRecordTextX);
  s.text(type::title(), geo::kRecordTextX, type::capsTop(type::title(), kTitleTop, type::kTitleLine), t.c_str(), kBlack);
  ellipsis(s, a.ellipsisCx(), Area::kRecordMidY);
  s.fill({0, geo::kRecordRuleY, a.w, 2}, kBlack);
}

void button(Surface& s, const Rect& r, const char* label) {
  frame(s, r, 2);
  s.textCentered(type::main(), r.x, r.w, type::capsTop(type::main(), r.y, r.h), label, kBlack);
}

void foot(Surface& s, const Area& a, const char* label) {
  s.fill({0, a.footRuleY(), a.w, 1}, kBlack);
  if (label && *label) button(s, a.footButton(), label);
}

void checkBox(Surface& s, int x, int y, int size, bool ticked) {
  frame(s, {x, y, size, size}, 2);
  if (!ticked) return;
  const float k = size / 22.0f;
  const float xy[6] = {x + 5 * k, y + 11 * k, x + 9 * k, y + 16 * k, x + 17 * k, y + 6 * k};
  s.polyline(xy, 3, 2.5f, kBlack);
}

void closeBox(Surface& s, int cx, int cy) {
  constexpr float r = kCloseBoxD / 2.0f;
  s.fillEllipse(cx - r, cy - r, kCloseBoxD, kCloseBoxD, kBlack);
  // The X: 10 px across, 2.5 px strokes.
  s.line(cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f, 2.5f, kWhite);
  s.line(cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f, 2.5f, kWhite);
}

void searchMark(Surface& s, int x, int y) {
  s.strokeEllipse(x + 1, y + 1, 15, 15, 2, kBlack);
  s.line(x + 14, y + 14, x + 20, y + 20, 2.5f, kBlack);
}

void closeMark(Surface& s, int x, int y) {
  s.line(x + 2, y + 2, x + 18, y + 18, 2.5f, kBlack);
  s.line(x + 18, y + 2, x + 2, y + 18, 2.5f, kBlack);
}

void allAppsMark(Surface& s, int x, int y, uint8_t tone) {
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 2; ++c) {
      const Rect q = {x + 4 + c * 18, y + 2 + r * 18, 14, 14};
      s.fill({q.x, q.y, q.w, 2}, tone);
      s.fill({q.x, q.bottom() - 2, q.w, 2}, tone);
      s.fill({q.x, q.y, 2, q.h}, tone);
      s.fill({q.right() - 2, q.y, 2, q.h}, tone);
    }
}

}  // namespace wx
