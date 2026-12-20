// Dark appearance's drawing rule (docs/display.md, "Appearance"), shared by
// both shells: PxOS's chrome (chrome.h, which takes it from here) and
// WxOS's shell (src/wx/), which does not include chrome.h.
//
// A dark screen is drawn as a light one and then turned over, its tones
// 255 - tone (Surface::invert()), in one place: PxOS's App::draw(), WxOS's
// Shell::draw(). While a dark screen draws, dark() is true, and the shared
// parts that cannot simply be turned over draw by dark mode's rules, still
// dark on light: paper (black once turned over) where a shadow falls, so a
// box stands on plain black rather than on a turned-over stipple. Set only
// for the length of a draw, by DarkDrawing. Pure C++.
#pragma once

namespace ui {

namespace detail {
inline bool& darkDrawingFlag() {
  static bool on = false;
  return on;
}
}  // namespace detail

inline bool dark() { return detail::darkDrawingFlag(); }

class DarkDrawing {
 public:
  explicit DarkDrawing(bool on) : was_(detail::darkDrawingFlag()) { detail::darkDrawingFlag() = on; }
  ~DarkDrawing() { detail::darkDrawingFlag() = was_; }
  DarkDrawing(const DarkDrawing&) = delete;
  DarkDrawing& operator=(const DarkDrawing&) = delete;

 private:
  bool was_;
};

}  // namespace ui
