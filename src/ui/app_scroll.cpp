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
  // A book's page shows its number in the title row, not a scroll bar,
  // and so does the Browser's. The editors draw their own.
  return pageCount() > 1 && !inEditor() && !readerOnPage();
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
  if (content_.on()) {
    nowMs_ = nowMs;
    const Point p = portraitToScreen(orientation(), x, y);
    content_.move(p.x - areaRect().x, p.y - areaRect().y);
    if (rests && content_.takeRest(nowMs)) restTapDue_ = true;
    return;
  }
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

// --- Flicks on a paged screen's content (flick.h, docs/scrolling.md) -------------

// Below the title and above whatever is under the list (the keyboard,
// Datebook's buttons), from the scroll bar's top to its bottom, left of the
// strip, which beginScroll() has taken first. Wherever the strip is there.
// The Browser's page has no scroll bar, as a book's has none, but its
// taps follow links: a flick turns its page as well as the side buttons.
bool App::contentFlicksHere() const {
  if (screen_ == Screen::Browser && readerOnPage())
    return overlay_ == Overlay::None && !asleep_ && pressedCell_ < 0;
  return scrollDragHere();
}

bool App::beginContentFlick(int x, int y) {
  if (!contentFlicksHere() || x < 0 || x >= area().w || y < scrollTop() || y >= scrollBottom()) return false;
  content_.down(x, y, nowMs_, currentPage());
  contentScreen_ = screen_;
  contentHeld_ = orientation();
  restTapDue_ = false;
  return true;
}

// What it came down on is still what is shown.
bool App::contentGoesOn() const {
  return screen_ == contentScreen_ && orientation() == contentHeld_ && contentFlicksHere() &&
         currentPage() == content_.page();
}

Refresh App::restTap(uint32_t nowMs) {
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  if (!content_.waiting()) return Refresh::None;
  content_.tap();
  log("ui: contact tap why=hold at=%d,%d held_ms=%lu", content_.startX(), content_.startY(),
      static_cast<unsigned long>(nowMs - content_.downMs()));
  if (!contentGoesOn()) return Refresh::None;
  return noteRefresh(tapArea(content_.startX(), content_.startY()));
}

Refresh App::liftContent(int x, int y, uint32_t heldMs) {
  const Point p = portraitToScreen(orientation(), x, y);
  // Taken where the area meets the border, as its press was (tapAny()).
  const int ax = std::clamp(p.x - areaRect().x, 0, std::max(0, area().w - 1));
  const int ay = std::clamp(p.y - areaRect().y, 0, std::max(0, area().h - 1));
  content_.move(ax, ay);
  const NavResult r = classifyContent(content_.startX(), content_.startY(), ax, ay, heldMs, content_.wandered());
  const bool tapped = content_.tapped(), goesOn = contentGoesOn();
  content_.off();
  // A tap taken already by keeping still, or a screen changed under it,
  // is nothing more.
  const NavMove move = tapped || !goesOn ? NavMove::None : r.move;
  log("ui: contact from=%d,%d to=%d,%d held_ms=%lu move=%s reason=%s", content_.startX(), content_.startY(), ax, ay,
      static_cast<unsigned long>(heldMs), navMoveName(move), tapped ? "tapped" : !goesOn ? "changed" : r.reason);
  switch (move) {
    case NavMove::Go:
      return noteRefresh(tapArea(content_.startX(), content_.startY()));
    case NavMove::Up:
      return noteRefresh(page(+1));  // the content follows the finger up: the next page
    case NavMove::Down:
      return noteRefresh(page(-1));
    // Across, on the Browser's page, as a book's leaves turn: right to left
    // the next.
    case NavMove::Left:
      return screen_ == Screen::Browser ? noteRefresh(page(+1)) : Refresh::None;
    case NavMove::Right:
      return screen_ == Screen::Browser ? noteRefresh(page(-1)) : Refresh::None;
    default:
      return Refresh::None;
  }
}

void App::dropContent(const char* why) {
  if (!content_.on()) return;
  if (content_.waiting()) log("ui: contact dropped why=%s", why);
  content_.off();
  restTapDue_ = false;
}

}  // namespace ui
