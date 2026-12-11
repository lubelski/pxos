// Scrolling by dragging near the right edge (scroll_drag.h,
// docs/scrolling.md): where it can be done, the page it turns to, and the
// wide bar, once for every screen with a scroll bar.
#include "app.h"

namespace ui {

// Screens that keep the strip for themselves: none. One that is to opt out
// is named here.
bool App::dragsToScroll(Screen s) {
  switch (s) {
    default:
      return true;
  }
}

bool App::scrollBarShown() const {
  // A book's page shows its number at its foot, not a scroll bar. The
  // editors draw their own.
  return pageCount() > 1 && !inEditor() && !(screen_ == Screen::Reader && readerView_ == ReaderView::Page);
}

bool App::scrollDragHere() const {
  return overlay_ == Overlay::None && !asleep_ && pressedCell_ < 0 && dragsToScroll(screen_) && scrollBarShown();
}

Rect App::scrollStrip() const {
  const UseFont use(*this, screenFont());
  return scrollStripNow();
}

Rect App::scrollStripNow() const {
  if (!scrollDragHere()) return {0, 0, 0, 0};
  return {area().w - kScrollStripW, scrollTop(), kScrollStripW, scrollBottom() - scrollTop()};
}

// What it began on is still what is shown.
bool App::scrollGoesOn() const {
  if (scroll_.on() && scrollOnLine_) return readerLineGoesOn();
  return scroll_.on() && screen_ == scrollScreen_ && orientation() == scrollHeld_ && scrollDragHere() &&
         pageCount() == scroll_.pages() && currentPage() == scroll_.from() && area().w == scroll_.areaW() &&
         scrollTop() == scroll_.top() && scrollBottom() == scroll_.bottom();
}

bool App::beginScroll(int x, int y) {
  if (!scrollStripNow().contains(x, y)) return false;
  scrollOnLine_ = false;
  scroll_.down(x, y, nowMs_, area().w, scrollTop(), scrollBottom(), currentPage(), pageCount());
  scrollScreen_ = screen_;
  scrollHeld_ = orientation();
  return true;
}

Refresh App::dropScroll(const char* why) {
  if (!scroll_.on()) return Refresh::None;
  const bool shown = scroll_.shown();
  if (scroll_.dragging()) logScrollEnd(why, scroll_.from());
  scroll_.off();
  if (!shown) return Refresh::None;
  redrawAll_ = true;
  return Refresh::Fast;
}

void App::logScrollEnd(const char* why, int to) {
  scroll_.endHold(nowMs_);
  log("ui: scroll end why=%s from=%d to=%d pages=%d moved=%d passed=%d drawn=%d held=%d held_ms=%lu ms=%lu", why,
      scroll_.from() + 1, to + 1, scroll_.pages(), scroll_.movedY(), scroll_.passed(), scroll_.steps(), scroll_.holds(),
      static_cast<unsigned long>(scroll_.heldMs()),
      static_cast<unsigned long>(nowMs_ - scroll_.dragMs()));
}

void App::move(int x, int y, uint32_t nowMs, bool rests) {
  if (!scroll_.on()) return;
  nowMs_ = nowMs;
  const Point p = portraitToScreen(orientation(), x, y);
  const bool waiting = !scroll_.dragging();
  const int ax = p.x - areaRect().x, ay = p.y - areaRect().y;
  if (scrollOnLine_) {
    scroll_.move(ay, ax, nowMs);  // along it, across the screen
  } else {
    scroll_.move(ax, ay, nowMs);
  }
  if (waiting && scroll_.dragging()) logScrollStart("move");
  if (rests && scroll_.rest(nowMs)) logScrollStart("hold");
}

void App::logScrollStart(const char* why) const {
  log("ui: scroll start why=%s page=%d pages=%d waited_ms=%lu", why, scroll_.from() + 1, scroll_.pages(),
      static_cast<unsigned long>(nowMs_ - scroll_.downMs()));
}

Refresh App::scrollStep(uint32_t nowMs) {
  if (!scroll_.ready(nowMs) && !scroll_.lost(nowMs)) return Refresh::None;
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  if (!scrollGoesOn()) return dropScroll("changed");
  if (scroll_.lost(nowMs)) return dropScroll("lost");
  const uint32_t held = scroll_.draw(nowMs);
  log("ui: scroll step page=%d pages=%d held_ms=%lu", scroll_.target() + 1, scroll_.pages(),
      static_cast<unsigned long>(held));
  return Refresh::Fast;
}

Refresh App::liftScroll(int x, int y, uint32_t heldMs) {
  // Its last point is the one it lifts at. How long it was down is the touch
  // controller's to say: this may come late.
  move(x, y, nowMs_, heldMs >= kScrollRestMs);
  if (!scrollGoesOn()) return noteRefresh(dropScroll("changed"));
  if (!scroll_.dragging()) {
    log("ui: scroll tap waited_ms=%lu", static_cast<unsigned long>(heldMs));
    scroll_.off();
    if (scrollOnLine_) return noteRefresh(tapReaderLine(scroll_.startY() - scroll_.top()));
    return noteRefresh(tapArea(scroll_.startX(), scroll_.startY()));
  }
  const bool shown = scroll_.shown();
  const int to = scroll_.target();
  logScrollEnd("lift", to);
  scroll_.off();
  Refresh r = shown ? Refresh::Fast : Refresh::None;
  if (to != scroll_.from()) r = scrollOnLine_ ? readerGoToLine(to) : showPage(to);
  scrollLifted_ = r != Refresh::None;
  return noteRefresh(r);
}

}  // namespace ui
