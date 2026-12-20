// WxOS's dialog box (docs/wxos.md, "Dialogs"), a part any screen may open:
// a box in the middle of the area, drawn as the menus are (menu.h's
// menuBox(): a 2 px border and a solid 4 px shadow, paper when dark), a
// compact bold centred title with a 2 px rule under it (boxTitle()), the
// message in Main, and the buttons along its foot at the right. The button
// that acts is black with white text; any other is outlined. Nothing
// behind the box is dimmed: 1 bit has no gray to dim with, and the box's
// border and shadow already set it apart. Chosen in the design's round 5
// (row R, R1). Pure C++.
#pragma once

#include <string>
#include <vector>

#include "../ui/gfx.h"

namespace wx {

struct Dialog {
  std::string title;
  std::string message;
  // Left to right. The last is the one that acts. None: the box only
  // tells, as the low battery's sleep screen does.
  std::vector<std::string> buttons;
  std::string key;  // what the shell knows it by, for the log: "low_battery"
};

class DialogBox {
 public:
  static constexpr int kMaxW = 404;     // 38 px in from each side, with no border
  static constexpr int kSide = 24;      // the least room beside it in a narrower area
  static constexpr int kInset = 16;     // the message and the buttons from the box's sides
  static constexpr int kTextPitch = 36;
  static constexpr int kButtonH = 44, kButtonMinW = 112, kButtonGap = 12;

  // Opens `d` laid out in the middle of an area `w` x `h`.
  void open(Dialog d, int w, int h);
  void close() { open_ = false; }
  bool isOpen() const { return open_; }
  const Dialog& dialog() const { return dialog_; }

  const ui::Rect& box() const { return box_; }
  int buttonCount() const { return static_cast<int>(buttons_.size()); }
  const ui::Rect& buttonRect(int i) const { return buttons_[static_cast<size_t>(i)]; }
  // The button under (x, y), -1 for none.
  int buttonAt(int x, int y) const;

  void draw(ui::Surface& s) const;

 private:
  bool open_ = false;
  Dialog dialog_;
  ui::Rect box_;
  std::vector<std::string> lines_;  // the message, wrapped
  int textTop_ = 0;
  std::vector<ui::Rect> buttons_;
};

}  // namespace wx
