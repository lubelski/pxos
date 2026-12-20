#include "dialog.h"

#include <algorithm>

#include "../ui/text.h"
#include "menu.h"
#include "parts.h"
#include "type.h"

namespace wx {

using ui::kBlack;
using ui::kWhite;
using ui::Rect;
using ui::Surface;

void DialogBox::open(Dialog d, int w, int h) {
  dialog_ = std::move(d);
  open_ = true;
  const int bw = std::min(kMaxW, w - 2 * kSide);
  // The message wrapped to the box less its insets, under the title band.
  std::vector<ui::TextLine> wrapped;
  ui::wrapText(type::main(), dialog_.message, bw - 2 * kInset, wrapped);
  lines_.clear();
  for (const ui::TextLine& l : wrapped)
    lines_.push_back(dialog_.message.substr(static_cast<size_t>(l.start), static_cast<size_t>(l.end - l.start)));
  const int textH = static_cast<int>(lines_.size()) * kTextPitch;
  // 10 px under the title's rule to the first line; 14 px from the last
  // line to the buttons; 16 px under them.
  int bh = Menu::kTitleH + 10 + textH;
  if (!dialog_.buttons.empty()) bh += 14 + kButtonH;
  bh += 16;
  box_ = {(w - bw) / 2, (h - bh) / 2, bw, bh};
  textTop_ = box_.y + Menu::kTitleH + 10;
  // The buttons from the right, the last (the one that acts) rightmost.
  buttons_.assign(dialog_.buttons.size(), Rect{});
  int right = box_.right() - kInset;
  const int top = textTop_ + textH + 14;
  for (int i = static_cast<int>(dialog_.buttons.size()) - 1; i >= 0; --i) {
    const int bwid = std::max(kButtonMinW, Surface::textWidth(type::main(), dialog_.buttons[static_cast<size_t>(i)].c_str()) + 48);
    buttons_[static_cast<size_t>(i)] = {right - bwid, top, bwid, kButtonH};
    right -= bwid + kButtonGap;
  }
}

int DialogBox::buttonAt(int x, int y) const {
  for (size_t i = 0; i < buttons_.size(); ++i)
    if (buttons_[i].contains(x, y)) return static_cast<int>(i);
  return -1;
}

void DialogBox::draw(Surface& s) const {
  if (!open_) return;
  menuBox(s, box_);
  boxTitle(s, box_, dialog_.title.c_str());
  for (size_t i = 0; i < lines_.size(); ++i) {
    const int top = textTop_ + static_cast<int>(i) * kTextPitch;
    s.text(type::main(), box_.x + kInset, type::capsTop(type::main(), top, kTextPitch), lines_[i].c_str(), kBlack);
  }
  for (size_t i = 0; i < buttons_.size(); ++i) {
    const Rect& b = buttons_[i];
    const char* label = dialog_.buttons[i].c_str();
    if (i + 1 == buttons_.size()) {
      // The one that acts: black, its label white.
      s.fill(b, kBlack);
      s.textCentered(type::main(), b.x, b.w, type::capsTop(type::main(), b.y, b.h), label, kWhite);
    } else {
      button(s, b, label);
    }
  }
}

}  // namespace wx
