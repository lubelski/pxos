// The 5-way navigator and the focus it moves (docs/navigator.md): what a
// move, Go and Esc do on each screen, and how the focus is drawn. The
// screens' items are App::focusPage() (app.cpp); where a move goes is
// focus.h; how a contact on the control becomes a move is flick.h.

#include <algorithm>
#include <cstdio>

#include "app.h"

namespace ui {

namespace {

// The item with key `key` on page `f`, or -1.
int indexOfKey(const std::vector<int>& keys, int key) {
  for (size_t i = 0; i < keys.size(); ++i)
    if (keys[i] == key) return static_cast<int>(i);
  return -1;
}

}  // namespace

int App::focusedItem() const {
  if (!focused_ || focusScreen_ != screen_) return -1;
  return indexOfKey(focusPage().keys, focusItem_) >= 0 ? focusItem_ : -1;
}

bool App::dropStaleFocus() {
  if (!focused_ || focusedItem() >= 0) return false;
  focused_ = false;
  log("ui: focus clear why=left");
  return true;
}

NavMove App::navShortWay() const {
  // Toward the device's bottom edge, where the bar is, as the reader sees it.
  switch (orientation()) {
    case Orientation::RightEdgeUp:
      return NavMove::Right;
    case Orientation::RightEdgeDown:
      return NavMove::Left;
    default:
      return NavMove::Down;
  }
}

Rect App::focusRectOnScreen() const {
  if (focusedItem() < 0) return {0, 0, 0, 0};
  const FocusPage f = focusPage();
  const Rect r = f.items[static_cast<size_t>(indexOfKey(f.keys, focusItem_))];
  const Rect ar = areaRect();
  const bool t = turned(orientation());
  return focusBlock({r.x + ar.x, r.y + ar.y, r.w, r.h}, {0, 0, t ? kScreenH : kScreenW, t ? kScreenW : kScreenH});
}

void App::drawFocus(Surface& s) const {
  // Inverted, its corners rounded (owner, round 1), in the area's
  // coordinates as the screen is drawn.
  const Rect r = focusRectOnScreen();
  if (r.w <= 0 || r.h <= 0) return;
  const Rect ar = areaRect();
  s.invertRoundRect(r.x - ar.x, r.y - ar.y, r.w, r.h, kFocusRadius);
}

Refresh App::navigate(NavMove m) {
  // What the bar's slots do while something is open: a menu or popup
  // closes, as a tap outside it does; a dialog takes no moves in v1.
  if (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) return closeOverlay("tap_outside");
  if (overlay_ != Overlay::None) {
    log("ui: nav ignored why=dialog");
    return Refresh::None;
  }
  const FocusPage f = focusPage();
  const int n = static_cast<int>(f.items.size());
  if (n == 0) {
    // A screen that takes no focus: up and down turn its page, as Up and
    // Down do; left, right and Go do nothing.
    if (m == NavMove::Up || m == NavMove::Down) return page(m == NavMove::Up ? -1 : +1);
    log("ui: nav ignored why=no_focus move=%s", navMoveName(m));
    return Refresh::None;
  }
  const int at = focused_ && focusScreen_ == screen_ ? indexOfKey(f.keys, focusItem_) : -1;
  if (at < 0) {
    // Nothing focused: Go or any move focuses the first item, and opens
    // nothing.
    focused_ = true;
    focusScreen_ = screen_;
    focusItem_ = f.keys[0];
    log("ui: focus item=%d move=%s from=none", focusItem_ + 1, navMoveName(m));
    return Refresh::Fast;
  }
  if (m == NavMove::Go) return goFocused(focusItem_);
  const FocusStep step = focusStep(at, n, f.cols, m, f.prev, f.next);
  switch (step.kind) {
    case FocusStep::Stop:
      log("ui: focus stop item=%d move=%s", focusItem_ + 1, navMoveName(m));
      return Refresh::None;
    case FocusStep::To:
      focusItem_ = f.keys[static_cast<size_t>(step.index)];
      log("ui: focus item=%d move=%s", focusItem_ + 1, navMoveName(m));
      return Refresh::Fast;
    case FocusStep::PrevPage:
    case FocusStep::NextPage: {
      // On past the page's edge: the page turns, and the focus lands in the
      // same column of the new page's first row (down) or last (up).
      if (page(step.kind == FocusStep::NextPage ? +1 : -1) == Refresh::None) return Refresh::None;
      const FocusPage g = focusPage();
      const int j = focusOnPage(step.kind, step.index, static_cast<int>(g.items.size()), g.cols);
      if (j < 0) {
        focused_ = false;
        return Refresh::Fast;
      }
      focusItem_ = g.keys[static_cast<size_t>(j)];
      log("ui: focus item=%d move=%s page=%d/%d", focusItem_ + 1, navMoveName(m), currentPage() + 1, pageCount());
      return Refresh::Fast;
    }
  }
  return Refresh::None;
}

Refresh App::goFocused(int item) {
  // Go opens the focused item as a tap on it would, and the focus goes
  // with the screen it was on.
  focused_ = false;
  log("ui: focus go item=%d", item + 1);
  switch (screen_) {
    case Screen::Launcher: {
      // The cell already shows inverted, so the app opens at once, without
      // the tapped cell's first refresh.
      const std::vector<int> shown = launcherShown();
      if (item >= static_cast<int>(shown.size())) return Refresh::Fast;
      return openLauncherApp(shown[static_cast<size_t>(item)]);
    }
    case Screen::Memos:
      return item < book_.count() ? openMemo(item) : Refresh::Fast;
    case Screen::Records: {
      const store::List<int>& list = recordList();
      if (item >= static_cast<int>(list.size())) return Refresh::Fast;
      return openRecord(records()->book.all()[static_cast<size_t>(list[static_cast<size_t>(item)])]);
    }
    case Screen::Files:
      return filesOpenRow(item);
    case Screen::Tasks: {
      // A task opens its Details, as Details… does for the task tapped.
      const TaskLayout& l = taskLayout();
      if (item >= static_cast<int>(l.rows.size())) return Refresh::Fast;
      const TaskRow& r = l.rows[static_cast<size_t>(item)];
      if (r.heading || r.task < 0) return Refresh::Fast;
      const uint32_t id = tasks_.all()[static_cast<size_t>(r.task)].id;
      taskSel_ = id;
      return openTaskDetails(id);
    }
    default:
      return Refresh::Fast;
  }
}

Refresh App::escape(const char* why) {
  // Lets go of the focus: nothing focused, the screen as before (owner,
  // round 1: "blur/esc goes to nil focus for v1").
  if (focusedItem() < 0) {
    log("ui: esc nothing_focused from=%s", why);
    return Refresh::None;
  }
  focused_ = false;
  log("ui: focus clear why=esc from=%s", why);
  return Refresh::Fast;
}

}  // namespace ui
