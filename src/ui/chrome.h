// The parts every screen shares: the title tab, the device bar, the scroll
// bar, command buttons, pickers, menus, popup lists and dialogs. Each has a
// draw function and, where it takes taps, the rectangles to hit-test. Layout
// numbers are from the Figma design (pages "Remaster v2" and "v0.2"). Pure
// C++.
#pragma once

#include "gfx.h"
#include "line_layout.h"
#include "scroll_drag.h"
#include "settings.h"

namespace ui::chrome {

// A probe for a dark system (2026-12-14): true, lists, menus and covers
// draw no shadow. Only the host tests' dark renders set it.
inline bool gPrototypeNoShadows = false;
// Round 2 of the same probe: true, the title tab, a dialog's title band and
// Datebook's own events are outlined, not filled black; and with
// gPrototypeOutlineSelection, a list's chosen row too.
inline bool gPrototypeOutlines = false;
inline bool gPrototypeOutlineSelection = false;
// With outlines, fills the tab and the dialog band with a stipple that turns
// to a dark gray when the screen is turned over: this many pixels in 16 show
// white after the turn (0 for none).
inline int gPrototypeBandGray = 0;
// Round 4: the title tab drawn as bare text with no box, and where a list,
// menu or dialog would cast its shadow, paper (black once turned over):
// 1 the shadow's own region, right and down; 2 a margin all around.
inline bool gPrototypeBareTab = false;
inline int gPrototypeShadowPaper = 0;

constexpr int kTitleH = 56;  // title tab height; a 3 px rule sits at y 52, paper under it
// The title row's rule: 3 px from the row's foot less 4, the row under it
// paper, so a row keeps its height (owner, 2026-12-12; 4 px until then).
constexpr int kTitleRuleH = 3;
constexpr int kBarY = 720;   // upright, the device bar's top: 80 px tall
constexpr int kBarW = 80;    // the bar's thickness, held either way
// The Navigator layout's bar ("5-way Nav", Preferences > Buttons > Bar,
// docs/navigator.md): 96 px thick, its 5-way control a square as wide as
// the bar is thick in its middle, and four equal slots (96 px) sharing the
// rest, two each side.
constexpr int kNavBarW = 96;
constexpr int kNavControlW = kNavBarW;
constexpr int kNavSlotW = (kScreenW - kNavControlW) / 4;
// The bar's thickness in layout `l`.
constexpr int barThickness(BarLayout l) { return l == BarLayout::Navigator ? kNavBarW : kBarW; }
// The app area: everything but the device bar, where screens draw in their
// own coordinates (0, 0 at the area's top-left). Upright 480 x 720; turned
// 720 x 480, beside the bar (orientation.h, docs/orientation.md); with the
// Navigator's bar (`bar` 96 px thick), 480 x 704 and 704 x 480. Layouts
// below take its size where it changes them.
constexpr Size kUprightArea = {kScreenW, kBarY};
constexpr Size kTurnedArea = {kScreenH - kBarW, kScreenW};
constexpr Size areaSize(Orientation o, int bar = kBarW) {
  return turned(o) ? Size{kScreenH - bar, kScreenW} : Size{kScreenW, kScreenH - bar};
}
// The area's place on the screen: right edge down puts the bar at the
// reader's left, so the area starts after it.
constexpr Rect areaRect(Orientation o, int bar = kBarW) {
  return o == Orientation::RightEdgeDown ? Rect{bar, 0, areaSize(o, bar).w, areaSize(o, bar).h}
                                         : Rect{0, 0, areaSize(o, bar).w, areaSize(o, bar).h};
}

// Preferences > Display: a black border along each of the panel's edges,
// Off, 4, 8 or 12 px wide (Settings::border). The app area is laid out
// inside it, so nothing is drawn under it, and taps go where the area's
// drawing is. The device bar keeps its place over the device's touch
// zones, and the border is drawn over its outer pixels, which are black
// already.
//
// The border's widths on the sides of the screen as held. The edges are
// the panel's, so each keeps its width when the screen turns: right edge
// up, the device's right edge is the reader's top and its bottom edge,
// with the bar, the reader's right (orientation.h).
struct Insets {
  int top = 0, bottom = 0, left = 0, right = 0;
  constexpr bool operator==(const Insets& o) const {
    return top == o.top && bottom == o.bottom && left == o.left && right == o.right;
  }
};
constexpr Insets heldBorder(const Border& b, Orientation o) {
  const int t = b.width(Edge::Top), bo = b.width(Edge::Bottom), l = b.width(Edge::Left), r = b.width(Edge::Right);
  return o == Orientation::Upright       ? Insets{t, bo, l, r}
         : o == Orientation::RightEdgeUp ? Insets{r, l, t, bo}
                                         : Insets{l, r, bo, t};
}
// The app area inside the border: each of its sides that meets the
// screen's edge (not the side against the bar) moved in by that side's
// width. With no border, areaRect().
constexpr Rect borderedAreaRect(Orientation o, const Border& b, int bar = kBarW) {
  const Insets in = heldBorder(b, o);
  const Rect a = areaRect(o, bar);
  const int top = in.top, bottom = o == Orientation::Upright ? 0 : in.bottom;
  const int left = o == Orientation::RightEdgeDown ? 0 : in.left;
  const int right = o == Orientation::RightEdgeUp ? 0 : in.right;
  return {a.x + left, a.y + top, a.w - left - right, a.h - top - bottom};
}
// The whole screen as held, device bar's place included, inside the
// border: what an app that goes full screen (the Reader's page) lays out
// in. Upright 480 x 800 with no border, turned 800 x 480.
constexpr Rect borderedScreenRect(Orientation o, const Border& b) {
  const Insets in = heldBorder(b, o);
  const int w = turned(o) ? kScreenH : kScreenW, h = turned(o) ? kScreenW : kScreenH;
  return {in.left, in.top, w - in.left - in.right, h - in.top - in.bottom};
}
// Draws the border: each side of the screen as held its width of black.
void blackBorder(Surface& s, const Insets& in);

// --- Title row ------------------------------------------------------------

// The title row's size and type: its height with its 3 px rule, its text's
// top, its band's middle, and the bold its text draws in (nullptr: the
// default font's). A screen that follows its font's line (line_layout.h)
// takes them from it; the others keep Classic's 56 px row.
struct TitleRow {
  int h = kTitleH;
  int textTop = 11;
  int mid = 28;
  const Font* bold = nullptr;
  LineLayout type = kClassicLayout;  // the line, for the menus' items
};
constexpr TitleRow titleRow(const LineLayout& l, const Font* bold) {
  return {l.titleH(), l.titleTextTop(), l.titleMid(), bold, l};
}

// The black tab at top-left and the rule under the row, across the area.
// Returns the tab.
// `figures`: the title is the time, its figures set in cells
// (Surface::textFigures), so the tab keeps its width from minute to minute.
Rect titleTab(Surface& s, const char* title, Size area = kUprightArea, bool figures = false, const TitleRow& row = {});
int titleTabWidth(const char* title, bool figures = false, const TitleRow& row = {});
// The picker at the right of the title row ("▾ All"). Returns its hit area.
Rect titlePicker(Surface& s, const char* value, Size area = kUprightArea, const TitleRow& row = {});
Rect titlePickerRect(const char* value, Size area = kUprightArea, const TitleRow& row = {});
// A title row value's (or picker's) text ends this far in from the area's
// right edge.
constexpr int kTitleValueInset = 15;
// A value alone at the right of the title row, where a picker's value sits,
// with no chevron and no tap: Preferences' panel name.
void titleValue(Surface& s, const char* value, Size area = kUprightArea, const TitleRow& row = {});

// --- Device bar -------------------------------------------------------------

// `count` equal slots (4 to 6, Preferences > Buttons) along the panel's
// bottom edge, each drawing its action: an icon, the time, or nothing.
// Each slot keeps its place on the device however it is held, slot 1 at
// the bar's left end upright, and only its icon turns, to read upright.
// Upright the bar runs along the bottom of the screen, slot 1 at the left.
// Turned it is a strip at the reader's right, slot 1 at the bottom (right
// edge up), or at the reader's left, slot 1 at the top (right edge down).
// Slots never draw a pressed state.
constexpr int deviceBarSlotW(int count) { return kScreenW / count; }  // 120, 96, 80: the slot's length
// The bar's shape: its layout, and the Slots layout's count. The Navigator
// has four slots, whatever the count.
struct BarShape {
  BarLayout layout = BarLayout::Slots;
  int slots = kDefaultBarSlots;
  constexpr bool navigator() const { return layout == BarLayout::Navigator; }
  constexpr int count() const { return navigator() ? kNavSlots : slots; }
  constexpr int thickness() const { return barThickness(layout); }
};
constexpr BarShape slotsBar(int count) { return {BarLayout::Slots, count}; }
// The bar's place on the screen, held as `o`, `bar` px thick.
constexpr Rect deviceBarRect(Orientation o, int bar = kBarW) {
  return o == Orientation::Upright         ? Rect{0, kScreenH - bar, kScreenW, bar}
         : o == Orientation::RightEdgeUp   ? Rect{kScreenH - bar, 0, bar, kScreenW}
                                           : Rect{0, 0, bar, kScreenW};
}
// Slot i's place on the screen (0 is slot 1): its place on the upright
// bar, through the transform (orientation.h).
Rect deviceBarSlot(int i, const BarShape& bar, Orientation o);
inline Rect deviceBarSlot(int i, int count, Orientation o) { return deviceBarSlot(i, slotsBar(count), o); }
// The Navigator's 5-way control on the screen: the square in the bar's
// middle, the bar's whole thickness. Its whole square takes contacts.
Rect navigatorRect(Orientation o);
// What the bar's icons show besides their action: how the device is held,
// where the Rotation action turns it, and whether the keyboard is open.
// The bar is redrawn whole whenever one of these changes.
struct BarState {
  Orientation held = Orientation::Upright;
  Orientation rotatesTo = Orientation::RightEdgeUp;
  bool keyboardOpen = false;
};
// `slots`: the actions of the bar's slots, 1 first (bar.count() of them).
void deviceBar(Surface& s, const ButtonAction* slots, const BarShape& bar, const char* time, const BarState& state = {});
inline void deviceBar(Surface& s, const ButtonAction* slots, int count, const char* time, const BarState& state = {}) {
  deviceBar(s, slots, slotsBar(count), time, state);
}
// The slot under screen point (x, y), 0 to count - 1, or -1 off the bar
// or on the Navigator's control (navigatorRect()).
int deviceBarSlotAt(int x, int y, const BarShape& bar, Orientation o);
inline int deviceBarSlotAt(int x, int y, int count, Orientation o = Orientation::Upright) {
  return deviceBarSlotAt(x, y, slotsBar(count), o);
}
// Action `a`'s icon, white, centered in `r`, as the bar draws it (Time: the
// time `time`; Nothing: nothing). The icons are drawn at the bar's size,
// about 50 x 44 px at most, whatever `r`.
void actionIcon(Surface& s, ButtonAction a, const Rect& r, const char* time, const BarState& state);
// Palm's push buttons: rectangles side by side sharing their 2 px edges,
// the chosen one filled black with its name in white, each name centered
// in the font `f`.
void pushButtons(Surface& s, const Rect* r, const char* const* names, int count, int selected, const Font& f);
// The 5-way control at rest, in `r` (navigatorRect()): four triangles at
// equal reach and a ring in the middle, white on the bar's black. It never
// shows a move (owner, round 2: not for the first round).
void navigatorControl(Surface& s, const Rect& r);

// --- Content ----------------------------------------------------------------

// The scroll bar at the area's right edge, `areaW` wide: arrows, track, and
// a thumb for `page` of `pages`, from the title row's foot (`top`) to above
// `bottom` (the area's bottom, or the keyboard's top when it is open).
void scrollBar(Surface& s, int page, int pages, int bottom, int areaW = kScreenW, int top = kTitleH);
constexpr Rect scrollUpArrow(int areaW = kScreenW, int top = kTitleH) { return {areaW - 28, top, 28, 28}; }
constexpr Rect kScrollUpArrow = scrollUpArrow();
// A scroll bar ending above `bottom`, whose thumb covers `size` of the
// track from `start` (fractions of 1).
void scrollBarSpan(Surface& s, float start, float size, int bottom, int areaW = kScreenW, int top = kTitleH);
// The same bar between `top` and `bottom` with its middle at x `cx`, for a
// list inside a dialog (App > Category…); the screen's bar is this from the
// title row's bottom, 12 px in from the area's edge. Its arrows' tap
// targets are scrollArrowIn().
void scrollBarIn(Surface& s, int page, int pages, int top, int bottom, int cx);
// A drag's wide bar (docs/scrolling.md).
void wideScrollBar(Surface& s, const WideBar& b);
constexpr Rect scrollArrowIn(bool up, int top, int bottom, int cx) {
  return up ? Rect{cx - 20, top, 40, 44} : Rect{cx - 20, bottom - 44, 40, 44};
}
constexpr Rect scrollDownArrow(int bottom, int areaW = kScreenW) { return {areaW - 28, bottom - 28, 28, 28}; }

// A dotted rule under a line of text, as Palm's memo editor drew them.
void dottedRule(Surface& s, int x, int y, int w);

// What an app shows where it has nothing to, in the middle of `room`: what
// is missing, in Bold ("No card"), then what to do about it, if there is
// something, in a line or two ("Put a microSD card in."; null or empty for
// none). In the font in use, whose line `type` is.
void emptyState(Surface& s, const Rect& room, const char* what, const char* then = nullptr,
                const LineLayout& type = kClassicLayout);

// Datebook's hour lines, lighter than a divider: in Mono one pixel in
// `every` black (4, or 8 for a lighter line), in Gray4 one in half as many
// light gray. The pixels are placed by the screen's column, so the lines'
// dots stand in columns, a lighter line's on some of a light one's.
void lightRule(Surface& s, int x, int y, int w, int every = 4);

// A light background over `r`, around what is already drawn there: in
// Mono a dot where the screen's y is even and x + y a multiple of 4 (one
// pixel in eight), in Gray4 light gray. It is kept 1 px clear of anything
// not white in `r` (text, marks), so it never touches them. Draw it after
// what it lies under.
void lightStipple(Surface& s, const Rect& r);

// A divider: 1 px of gray, as between the keyboard's keys and the
// library's books. Mono has no gray, so there it is every other pixel
// black, which reads as gray at the panel's density.
void divider(Surface& s, const Rect& r);

// A command button: a rectangle with a 2 px border and each corner cut by
// a 4 px chamfer, at 45 degrees, its stroke 2 px across in every row along
// the cut (owner, 2026-12-04: "2px border, a 4px chamfer at the corner").
// The default (primary) button comes first. No shadow: the border is the
// same weight all round (owner, 2026-12-05). Gray4: a checkered light fill,
// the primary's solid light gray (design option F). Mono: no fill. Its
// label sits at
// LineLayout::buttonTextTop() of `type`, the line of the font it draws in.
// The border is 1 px since round 3 of the Preferences pass (owner,
// 2026-12-08: "pickers and buttons should all use the same 1px border"),
// the chamfer still cut at 45 degrees, one pixel a row along the cut.
constexpr int kButtonBorder = 1, kButtonChamfer = 4;
// A command button's border alone, in black: the one frame buttons, a
// form's pickers and fieldRow()'s fields share.
void buttonBorder(Surface& s, const Rect& r);
void commandButton(Surface& s, const Rect& r, const char* label, bool primary, const LineLayout& type = kClassicLayout);
// A two-state setting's toggle (docs/layout.md#toggles): buttonBorder()'s
// frame round two words, the selected one white on a black block that a
// white ring keeps off the frame, the other black on white. The two halves
// are the same size and the words keep their places, so only the block
// moves.
// A toggle may name its states otherwise, as General's clock does
// ("12-hour", "24-hour"); its halves are as wide as its own wider word.
inline constexpr const char* kToggleWords[2] = {"No", "Yes"};  // off, on
Size toggleSize(const LineLayout& type = kClassicLayout, const char* const* words = kToggleWords);  // in the font in use
Rect toggleBlock(const Rect& frame, int word);  // the block while `word` (0, 1) is selected
void toggle(Surface& s, const Rect& frame, int selected, const char* const* words = kToggleWords);
// Button `i` of a row from `x`, at `top`, `h` tall: each its Classic
// width `widths[i]` scaled and widened to fit its label in the font in
// use (LineLayout::buttonW()), the row's buttons `gap` (Classic's) apart.
Rect rowButton(const LineLayout& type, int x, int top, int h, const int* widths, const char* const* labels, int i,
               int gap = 16);

// A form row: label right-aligned at labelRight, then a picker ("▾ value").
// Returns the picker's hit area: 56 px tall at Classic's line, from 12 px
// above the row's top, and never under the touch floor (`type`).
Rect pickerRow(Surface& s, int labelRight, int top, const char* label, const char* value,
               const LineLayout& type = kClassicLayout);
Rect pickerRowRect(int labelRight, int top, const char* value, const LineLayout& type = kClassicLayout);
// A framed field's box for a row at `top`, from `x`, `w` wide: as a
// picker's hit area (Set Time:, Set Date:).
constexpr Rect fieldRect(int x, int top, int w, const LineLayout& type = kClassicLayout) {
  return {x, top - type.px(12) - type.tapPad(56), w, type.tapH(56)};
}
// A form's picker: the box framed with buttonBorder(), its value 16 px in
// from the box's left as a field's is, a down chevron at its right end.
// `top` is the row's text top, as fieldRect()'s.
void formPickerRow(Surface& s, int top, const Rect& box, const char* value, const LineLayout& type = kClassicLayout);
// A form row that only shows a value: label right-aligned at labelRight,
// then the value (Storage's rows).
void valueRow(Surface& s, int labelRight, int top, const char* label, const char* value);
// A form row whose value is a framed field (Set Time:, Set Date:, a
// dialog's Time: and Note:), framed with buttonBorder().
void fieldRow(Surface& s, int labelRight, int top, const char* label, const Rect& field, const char* value);

void chevronDown(Surface& s, float x, float y);  // 16 x 9
// A list's check box, `r` (28 x 28 px at Classic's line).
void checkBox(Surface& s, const Rect& r, bool ticked);

// A dialog: rounded frame with a black title band, LineLayout::
// dialogTitleH() tall for `type`, the line of the font it draws in.
void dialogFrame(Surface& s, const Rect& r, const char* title, const LineLayout& type = kClassicLayout);
// A dialog laid out for `type` (line_layout.h): where its parts go, each
// given as Classic's place in it (from its left and top edges).
struct DialogBox {
  Rect r;
  LineLayout type;
  constexpr int x(int c) const { return r.x + type.px(c); }
  constexpr int y(int c) const { return r.y + type.px(c); }
  // The top of its buttons, `below` (Classic's) above its foot.
  constexpr int buttonTop(int below = 24) const { return r.bottom() - type.px(below) - type.buttonH(); }
  // Button `i` of its row of buttons from Classic's x `left`, each of
  // Classic's width `widths[i]` (rowButton()).
  Rect button(const int* widths, const char* const* labels, int i, int left = 16, int below = 24, int gap = 16) const;
};
// The place of a dialog drawn at `c` at Classic's line, laid out for
// `type`: Classic's width and height scaled (LineLayout::dialogH(), its
// buttons `below` above its foot), centered across where `c` was, its foot
// where `c`'s was.
constexpr Rect dialogRect(const Rect& c, const LineLayout& type, int below = 24) {
  return {c.x + (c.w - type.px(c.w)) / 2, c.bottom() - type.dialogH(c.h, below), type.px(c.w), type.dialogH(c.h, below)};
}
// An alert's mark in a circle `d` px across at (x, y): a question mark, or an
// exclamation mark, drawn in 6 px strokes, the same in every font.
void alertMark(Surface& s, int x, int y, int d, bool question);

// --- Menus and popups -------------------------------------------------------

struct Menu {
  const char* title;
  const char* const* items;
  int count;
};

// A list's or a menu's border, and the rule across a list: `solid` px of
// black, the border's inside its box; `stipple` px of the icons'
// checkerboard, the border's outside its box and the rule's under it; and
// `gap` px of white outside the box on the left and top, where no shadow
// parts it from what is under it. A list keeps at least 4 px from the
// area's edges on those sides.
struct ListBorder {
  int solid, stipple, gap;
};
inline constexpr ListBorder kListBorder = {2, 0, 0};
// How far a list's or a menu's stippled shadow falls to the right and down
// of its border, in Mono. A list keeps 8 px from the area's edges, so
// its shadow stays on the area.
constexpr int listShadow(const LineLayout& type = kClassicLayout) { return type.px(6); }

// The menu bar across the area with menu `open` shown and its dropdown
// under it. The dropdown hangs from the bar's 3 px rule with no top border
// of its own, so the two meet in one line. The bar is the title row of the
// screen under it (`row`), so its rule stays where the title row's is.
void menuBar(Surface& s, const Menu* menus, int count, int open, Size area = kUprightArea, const TitleRow& row = {});
Rect menuTitleRect(const Menu* menus, int count, int i, const TitleRow& row = {});
// The dropdown's box, from the rule's lower edge (y 55 in Classic's row) down.
Rect dropdownRect(const Menu* menus, int count, int open, Size area = kUprightArea, const TitleRow& row = {});
// Index of the dropdown item under (x, y), or -1.
int dropdownItemAt(const Menu* menus, int count, int open, int x, int y, Size area = kUprightArea,
                   const TitleRow& row = {});

// A popup list (a picker's choices) whose box is `box`, with item
// `selected` highlighted. Item rows are `itemH` apart (60 px at Classic's
// line: LineLayout::popupItemH() of `type`, the line it draws for). A list too tall for the area
// is laid out in two columns, filled down the first, so it never runs off
// the screen (the Buttons panel's ten actions, turned); one too tall for
// two columns of those has rows of kCompactItemH (a category picker of 18,
// turned).
// With `ruleBefore`, a rule across the list above that item, as Palm drew
// one above a category picker's Edit Categories…; its row keeps its place.
// With `itemFonts`, each item is drawn in its own font, as a font menu
// shows each font in itself (the default font picker); else in Standard.
constexpr int kPopupItemH = 60, kCompactItemH = 48;
// With `icons`, each item has its action's icon on a black tile of
// kIconTileW x kIconTileH before its name (Preferences > Buttons' action
// list), drawn as `iconState` says (the bar's).
constexpr int kIconTileW = 54, kIconTileH = 48;
struct PopupIcons {
  const ButtonAction* actions = nullptr;
  const char* time = "";
  BarState state = {};
};
void popupList(Surface& s, const Rect& box, const char* const* items, int count, int selected, int ruleBefore = -1,
               int itemH = kPopupItemH, const Font* const* itemFonts = nullptr,
               const LineLayout& type = kClassicLayout, const PopupIcons& icons = {});
// The box for a list whose first row would be at `top`, kept 4 px from the
// area's top, 8 px above its bottom and 8 px from its sides; as wide as its
// widest item in its font (`itemFonts`, as popupList's).
Rect popupRect(int left, int top, const char* const* items, int count, Size area = kUprightArea,
               int itemH = kPopupItemH, const Font* const* itemFonts = nullptr,
               const LineLayout& type = kClassicLayout, bool icons = false);
// The rows in each column of a list of `count` items: count, or half of
// it rounded up when one column would not fit the area.
int popupColumnRows(int count, Size area = kUprightArea, int itemH = kPopupItemH);
// The rows' height for a list of `count` items in `area`: 60 px, or
// kCompactItemH when two columns of 60 px rows would not fit.
int popupItemHeight(int count, Size area = kUprightArea, const LineLayout& type = kClassicLayout);
int popupItemAt(const Rect& box, int count, int x, int y, int itemH = kPopupItemH);

}  // namespace ui::chrome
