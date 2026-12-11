// What is over and beside a book's page (docs/reader.md): the side keys,
// in its margins, which turn it, and the strip that shows with the bars,
// with the book's line, dragged to move through the book.
#include <cstdio>

#include "app.h"
#include "fonts.h"

namespace ui {

namespace {

// The side keys: on each side one that goes back over one that goes on, of
// a size. Upright, kKeyTall hundredths of the screen inside its border, or
// less to leave kKeyClear above, between and below them in the room between
// the title row and the strip. Turned, half of the page, but for the gap.
constexpr int kKeyW = 12, kKeyTall = 35, kKeyClear = 8, kTurnedGap = 24;
// A touch is on one this far in from the screen's edge, and past its ends.
constexpr int kKeyReach = 60, kKeyPast = 8;
constexpr int kKeyRadius = 5;

// The strip, in pixels but for its buttons: its rule; the buttons' x, the
// room above and below them and between them; the book's line's distance
// from them and from the area's right. Where the line would be shorter
// than kLineLeast the buttons are no wider than their names need.
constexpr int kStripRule = 2, kStripAbove = 12, kStripBelow = 10, kStripX = 12, kStripGap = 10;
constexpr int kLineLeft = 24, kLineRight = 18, kLineLeast = 160;
constexpr int kStripButton = 150;  // at Classic's line, as the command buttons'
constexpr const char* kStripNames[2] = {"Library", "Contents"};
// The line: how thick it is as far as the reader, its ticks, the least room
// between two, and its handle, in a white ring.
constexpr int kLineThick = 5, kTickH = 9, kTickRoom = 4;
constexpr int kHandleW = 13, kHandleH = 25, kHandleRing = 2;
// The ring where reading was, and its hole.
constexpr int kRingD = 15, kRingHole = 9;
// The handle goes to a tick, or to the ring, this close to it; and a tap
// this close to the handle does nothing.
constexpr int kTickSnap = 4, kHandleNear = 10;

}  // namespace

// The page's part of the screen, in the area's coordinates.
Rect App::readerPageRect() const {
  if (fullScreen()) return fullScreenRect();
  const int top = layout().titleH();
  return {0, top, area().w, contentBottom() - top};
}

Rect App::readerKeyRect(bool left, bool next) const {
  const Rect p = readerPageRect();
  const int x = left ? p.x : p.right() - kKeyW;
  if (turned(orientation())) {
    const int h = (p.h - kTurnedGap) / 2;
    return {x, next ? p.bottom() - h : p.y, kKeyW, h};
  }
  // Where the bars leave them, whether they show or not.
  const int top = layout().titleH(), bottom = readerStrip().all.y, room = bottom - top;
  const int h = std::min((fullScreenRect().h * kKeyTall + 50) / 100, (room - 3 * kKeyClear) / 2);
  const int clear = (room - 2 * h) / 3;
  return {x, next ? bottom - clear - h : top + clear, kKeyW, h};
}

int App::readerKeyAt(int x, int y) const {
  if (readerSideKeys() == SideKeys::Off) return 0;
  // Not through the title row.
  if (!barsHidden() && y < layout().titleH()) return 0;
  const Rect p = readerPageRect();
  if (x >= p.x + kKeyReach && x < p.right() - kKeyReach) return 0;
  const Rect back = readerKeyRect(true, false), next = readerKeyRect(true, true);
  if (y < back.y - kKeyPast || y >= next.bottom() + kKeyPast) return 0;
  return y < (back.bottom() + next.y) / 2 ? -1 : +1;
}

void App::drawReaderKeys(Surface& s) const {
  if (!readerKeysShown()) return;
  const SideKeys look = readerSideKeys();
  for (const bool left : {true, false})
    for (const bool next : {false, true}) {
      const Rect k = readerKeyRect(left, next);
      if (look == SideKeys::Outline) {
        // Open at the page's edge, past which nothing is drawn.
        s.strokeRoundRect(left ? k.x - kKeyW : k.x, k.y, 2 * kKeyW, k.h, Corners::all(kKeyRadius), 1, kBlack);
      } else {
        // Its inner side alone, every other pixel.
        const Rect edge = {left ? k.right() - 1 : k.x, k.y + kKeyRadius, 1, k.h - 2 * kKeyRadius};
        if (s.gray()) {
          s.fill(edge, kLight);
        } else {
          s.checker(edge, kBlack, kWhite);
        }
      }
      // A chevron in its middle.
      const int cx = left ? k.x + kKeyW / 2 - 1 : k.right() - kKeyW / 2, cy = k.y + k.h / 2;
      for (int d = -4; d <= 4; ++d) {
        const int out = 4 - (d < 0 ? -d : d);
        s.fill({next ? cx - 2 + out : cx + 1 - out, cy + d, 2, 1}, kBlack);
      }
    }
}

// --- The strip ---------------------------------------------------------------------

bool App::readerStripShown() const {
  return screen_ == Screen::Reader && readerView_ == ReaderView::Page && rd_ && rd_->open && fullScreenBars_;
}

App::ReaderStrip App::readerStrip() const {
  const LineLayout l = layout();
  const int w = area().w, h = kStripAbove + l.buttonH() + kStripBelow, top = contentBottom() - h;
  ReaderStrip st;
  st.all = {0, top, w, h};
  for (const bool narrow : {false, true}) {
    const auto button = [&](int x, const char* name) {
      const int text = Surface::textWidth(fonts::kStandard, name);
      return Rect{x, top + kStripAbove, narrow ? text + 2 * l.px(8) : l.buttonW(kStripButton, text), l.buttonH()};
    };
    st.library = button(kStripX, kStripNames[0]);
    st.contents = button(st.library.right() + kStripGap, kStripNames[1]);
    st.x = st.contents.right() + kLineLeft;
    st.w = std::max(2, w - kLineRight - st.x);
    if (st.w >= kLineLeast) break;
  }
  st.y = top + h / 2 + 1;
  const int from = st.contents.right() + kStripGap;
  st.touch = {from, top, w - from, h};
  return st;
}

Rect App::readerStripAt(int i) const {
  const UseFont use(*this, screenFont());
  if (!readerStripShown()) return {0, 0, 0, 0};
  const ReaderStrip st = readerStrip();
  return i == 0 ? st.library : i == 1 ? st.contents : Rect{st.x, st.y, st.w, 1};
}

int App::readerLinePx(uint64_t at, int w) const {
  const uint64_t end = std::max<uint64_t>(readerMap().total(), 2) - 1;
  return static_cast<int>((std::min(at, end) * static_cast<uint64_t>(w - 1) + end / 2) / end);
}

uint64_t App::readerLineAt(int px, int w) const {
  const uint64_t end = std::max<uint64_t>(readerMap().total(), 2) - 1, last = static_cast<uint64_t>(std::max(1, w - 1));
  return (static_cast<uint64_t>(px) * end + last / 2) / last;
}

std::vector<App::ReaderTick> App::readerTicks(int w) const {
  std::vector<ReaderTick> out;
  for (const ReaderContentsRow& row : readerContents()) {
    if (row.depth > 0 || row.from == row.to) continue;
    const int px = readerLinePx(row.from, w);
    // The line's end has one of its own.
    if (px > w - 1 - kTickRoom || (!out.empty() && px < out.back().px + kTickRoom)) continue;
    out.push_back({px, row.spine});
  }
  return out;
}

std::string App::readerLineChapter(int px) const {
  const int w = readerStrip().w;
  int spine = readerMap().chapterAt(readerLineAt(px, w));
  if (px == scroll_.from()) spine = lineSpine_;
  for (const ReaderTick& t : readerTicks(w))
    if (t.px == px) spine = t.spine;
  const std::vector<ReaderContentsRow>& rows = readerContents();
  int at = -1;
  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i].depth == 0 && rows[i].spine <= spine && (at < 0 || rows[i].spine > rows[static_cast<size_t>(at)].spine))
      at = static_cast<int>(i);
  return at < 0 ? std::string() : readerContentsTitle(static_cast<size_t>(at));
}

void App::drawReaderStrip(Surface& s) const {
  const ReaderStrip st = readerStrip();
  const LineLayout l = layout();
  s.fill(st.all, kWhite);
  s.fill({st.all.x, st.all.y, st.all.w, kStripRule}, kBlack);
  chrome::commandButton(s, st.library, kStripNames[0], false, l);
  chrome::commandButton(s, st.contents, kStripNames[1], false, l);
  const bool dragged = readerLineShown();
  const uint64_t reading = readerPosition();
  const int at = dragged ? scroll_.target() : readerLinePx(reading, st.w);
  const std::vector<ReaderTick> ticks = readerTicks(st.w);
  s.fill({st.x, st.y, st.w, 1}, kBlack);
  for (const ReaderTick& t : ticks) s.fill({st.x + t.px, st.y - kTickH / 2, 1, kTickH}, kBlack);
  s.fill({st.x + st.w - 1, st.y - kTickH / 2, 1, kTickH}, kBlack);
  s.fill({st.x, st.y - kLineThick / 2, at, kLineThick}, kBlack);
  for (const ReaderTick& t : ticks)
    if (t.px < at && t.px > 0) s.fill({st.x + t.px, st.y - kLineThick / 2, 1, kLineThick}, kWhite);
  if (dragged || readerRing_.on) {
    const int x = st.x + readerLinePx(readerRing_.on ? readerRing_.at : reading, st.w);
    s.fillEllipse(x - kRingD / 2, st.y - kRingD / 2, kRingD, kRingD, kBlack);
    s.fillEllipse(x - kRingHole / 2, st.y - kRingHole / 2, kRingHole, kRingHole, kWhite);
  }
  const Rect h = {st.x + at - kHandleW / 2, st.y - kHandleH / 2, kHandleW, kHandleH};
  s.fill({h.x - kHandleRing, h.y - kHandleRing, h.w + 2 * kHandleRing, h.h + 2 * kHandleRing}, kWhite);
  s.fill(h, kBlack);
}

void App::drawReaderTitleValue(Surface& s, int tabRight) const {
  const std::string n = readerTitleValue(tabRight);
  if (!n.empty()) chrome::titleValue(s, n.c_str(), area(), titleRow());
}

// --- The book's line -----------------------------------------------------------------

bool App::beginReaderLine(int x, int y) {
  if (!readerStripShown()) return false;
  const ReaderStrip st = readerStrip();
  if (!st.touch.contains(x, y)) return false;
  const ReaderData& r = reader();
  const int from = readerLinePx(readerPosition(), st.w);
  // Each pixel is taken to itself, or to the nearest tick, the line's ends,
  // or where reading was.
  std::vector<int> near = {0, st.w - 1};
  for (const ReaderTick& t : readerTicks(st.w)) near.push_back(t.px);
  if (readerRing_.on) near.push_back(readerLinePx(readerRing_.at, st.w));
  lineStops_.resize(static_cast<size_t>(st.w));
  for (int px = 0; px < st.w; ++px) {
    int to = px, best = kTickSnap + 1;
    for (const int n : near)
      if (const int d = n > px ? n - px : px - n; d < best) best = d, to = n;
    lineStops_[static_cast<size_t>(px)] = static_cast<int16_t>(to);
  }
  scroll_.downOnLine(y, x, nowMs_, st.all.y - kScrollSlideOffPx, st.x, from, st.w, lineStops_.data());
  scrollOnLine_ = true;
  scrollScreen_ = screen_;
  scrollHeld_ = orientation();
  lineSpine_ = r.spine;
  lineOffset_ = r.offset;
  return true;
}

bool App::readerLineGoesOn() const {
  if (overlay_ != Overlay::None || asleep_ || !readerStripShown() || orientation() != scrollHeld_) return false;
  const ReaderData& r = reader();
  const ReaderStrip st = readerStrip();
  return r.spine == lineSpine_ && r.offset == lineOffset_ && st.x == scroll_.top() && st.w == scroll_.pages();
}

Rect App::drawReaderLineStep(Surface& s) const {
  const chrome::TitleRow row = titleRow();
  const int w = area().w, tab = chrome::titleTabWidth(readerTitle(), false, row);
  s.fill({tab, 0, w - tab, row.type.titleBandH()}, kWhite);
  drawReaderTitleValue(s, tab);
  drawReaderStrip(s);
  return {0, 0, w, readerStrip().all.bottom()};
}

// A tap on the line goes there, as a drag to there does, but on the handle,
// where a touch is more likely the start of a drag.
Refresh App::tapReaderLine(int px) {
  const int w = readerStrip().w, from = readerLinePx(readerPosition(), w);
  px = std::clamp(px, 0, w - 1);
  if (px >= from - kHandleNear && px <= from + kHandleNear) return Refresh::None;
  return readerGoToLine(lineStops_[static_cast<size_t>(px)]);
}

Refresh App::readerGoToLine(int px) {
  ReaderData& r = reader();
  const int w = readerStrip().w;
  const uint64_t was = readerPosition();
  int spine = -1;
  uint32_t offset = 0;
  for (const ReaderTick& t : readerTicks(w))
    if (t.px == px) spine = t.spine;
  if (readerRing_.on && px == readerLinePx(readerRing_.at, w)) {
    spine = readerRing_.spine;
    offset = readerRing_.offset;
  }
  if (!readerRing_.on) readerRing_ = {true, r.spine, r.offset, was};
  if (spine >= 0) {
    r.spine = spine;
    r.offset = offset;
  } else {
    // The page that holds it.
    const uint64_t at = readerLineAt(px, w);
    r.spine = readerMap().chapterAt(at);
    r.offset = 0;
    const ReaderPages& p = readerPages();
    r.offset = p.pageStart(p.pageOf(readerMap().offsetAt(at, r.chapter.text.size())));
  }
  log("ui: reader goto spine=%d/%d place=%lu why=line", r.spine + 1, r.book.spineCount(),
      static_cast<unsigned long>(r.offset));
  return Refresh::Fast;
}

}  // namespace ui
