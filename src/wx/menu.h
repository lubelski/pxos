// WxOS's menu (docs/wxos.md, "Menus"): one widget for an app's menu and
// the device's. The first layer is a popover, a white box with a
// 2 px border, a solid black shadow 4 px right and below, and a caret
// that points at what opened it. A deeper menu is a new layer over it,
// with no caret and a compact centred title, starting halfway down the row
// that opened it and stepped 46 px toward the middle of the screen; that
// row stays in view, marked with a stipple. The layers below stay where
// they were, and a tap on one closes the layers above it.
//
// Between options a stippled 1 px line stops 14 px short of the box's
// sides; between sections a 2 px rule runs edge to edge. An option that
// leads on shows its current value, then a chevron; a toggle shows its
// value alone, and a tap changes it in place. Geometry from the design's
// round 3 (Figma, row K).
//
// Dark (ui/dark.h), the shadow is paper where it falls, so once the
// screen is turned over the box stands on plain black, as PxOS's menus
// do. Pure C++.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../ui/gfx.h"

namespace wx {

struct MenuItem {
  MenuItem(std::string l, std::string v = "", bool lead = false, bool rule = false)
      : label(std::move(l)), value(std::move(v)), leadsOn(lead), ruleBefore(rule) {}
  std::string label;
  std::string value;    // shown before the chevron; empty for none
  bool leadsOn = false; // opens a deeper layer: a chevron
  bool ruleBefore = false;  // a section rule above it, not a stippled line
};

struct MenuLayer {
  std::string title;  // empty for the first layer, which has a caret instead
  std::vector<MenuItem> items;
  int marked = -1;    // the row marked with the stipple: the current choice
  int opened = -1;    // the row that opened the layer above, also marked
  ui::Rect box;       // the box, border included, shadow not
  int caretX = 0;     // the caret's tip, first layer only
  int caretTipY = 0;
};

class Menu {
 public:
  static constexpr int kMaxLayers = 3;
  static constexpr int kRowH = 52;
  static constexpr int kBorder = 2;
  static constexpr int kShadow = 4;
  static constexpr int kTitleH = 38;  // a layer's title band, its rule included
  static constexpr int kStep = 46;    // a layer steps this far toward the screen's middle
  static constexpr int kCaretW = 22, kCaretH = 10;

  bool open() const { return !layers_.empty(); }
  int depth() const { return static_cast<int>(layers_.size()); }
  const MenuLayer& layer(int i) const { return layers_[static_cast<size_t>(i)]; }

  // The area the layers keep inside, in its own coordinates (the screen
  // inside the black border, parts.h's Area): 480 x 800 unless set. Set
  // it before opening.
  void setBounds(int w, int h) {
    boundsW_ = w;
    boundsH_ = h;
  }
  // Opens the first layer as a popover, `width` wide, its right edge at x
  // `right`, the caret's tip at (caretX, caretTipY).
  void popover(std::vector<MenuItem> items, int caretX, int caretTipY, int width = 276, int right = 472);
  // Opens a layer over the top one, from its row `row`.
  void push(const std::string& title, std::vector<MenuItem> items, int marked, int row);
  // Closes the top layer, or all of them.
  void pop();
  void close() { layers_.clear(); }
  // A row's value changed in place, as a toggle's does: the row and every
  // other keep their places.
  void setValue(int layer, int row, std::string value) {
    layers_[static_cast<size_t>(layer)].items[static_cast<size_t>(row)].value = std::move(value);
  }

  struct Hit {
    int layer = -1;  // -1: outside every layer
    int row = -1;    // -1: on the layer but on no row (its title, its border)
  };
  // The topmost layer under (x, y), and its row there.
  Hit at(int x, int y) const;
  // A row's rectangle, inside the border, between its two lines.
  ui::Rect rowRect(int layer, int row) const;

  void draw(ui::Surface& s) const;

 private:
  int firstRowTop(const MenuLayer& l) const;
  void drawLayer(ui::Surface& s, const MenuLayer& l, bool first) const;
  std::vector<MenuLayer> layers_;
  int boundsW_ = ui::kScreenW, boundsH_ = ui::kScreenH;
};

// The menu's box, which the dialog box shares (dialog.h): its solid
// shadow 4 px right and below (paper, dark), the box white, a 2 px border.
void menuBox(ui::Surface& s, const ui::Rect& box);
// A layer's compact title, centred in Small bold in the box's top 38 px,
// and the 2 px rule under it.
void boxTitle(ui::Surface& s, const ui::Rect& box, const char* title);

// A stippled 1 px line, every other pixel, from x for w px.
void stippleLine(ui::Surface& s, int x, int y, int w);
// The chevron of an option that leads on: 10 x 18, its box's left at x.
void chevronRight(ui::Surface& s, int x, int y);

}  // namespace wx
