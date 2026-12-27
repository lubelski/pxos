// The parts every screen shares: the title row, the launcher's bar, the floating bar, the
// scroll bar, command buttons, pickers, menus, popup lists and dialogs. Each has a
// draw function and, where it takes taps, the rectangles to hit-test. Layout
// numbers are from the Figma design (pages "Remaster v2" and "v0.2"). Pure
// C++.
#pragma once

#include <string>

#include "border.h"
#include "dark.h"
#include "gfx.h"
#include "line_layout.h"
#include "marks.h"
#include "scroll_drag.h"
#include "settings.h"

namespace ui::chrome {

// Dark appearance (Preferences > Screen > Appearance, docs/display.md):
// while it is on, the parts here draw by dark mode's rules, still dark on
// light: paper (black once turned over) where a list's or a dialog's
// shadow or margin falls. The App turns the area's tones over after drawing
// (App::draw()), so what is drawn here as paper shows black. Set only for
// the length of a draw, by DarkDrawing. Both are ui/dark.h's, which WxOS's
// shell shares.
using ui::dark;
using ui::DarkDrawing;

constexpr int kTitleH = 56;  // title tab height; a 3 px rule sits at y 52, paper under it
// The title row's rule: 3 px from the row's foot less 4, the row under it
// paper, so a row keeps its height (owner, 2026-12-12; 4 px until then).
constexpr int kTitleRuleH = 3;
// The app area: the whole screen, where screens draw in their own
// coordinates (0, 0 at the area's top-left). Upright 480 x 800; turned
// 800 x 480 (orientation.h, docs/orientation.md). Until the device bar
// went (docs/without-the-device-bar.md) it was the screen less the bar's
// 80 px. Layouts below take its size where it changes them.
constexpr Size kUprightArea = {kScreenW, kScreenH};
constexpr Size kTurnedArea = {kScreenH, kScreenW};
constexpr Size areaSize(Orientation o) { return turned(o) ? kTurnedArea : kUprightArea; }
constexpr Rect areaRect(Orientation o) { return {0, 0, areaSize(o).w, areaSize(o).h}; }

// Preferences > Screen > Black Border: a black border along each of the panel's edges,
// Off, 4, 8 or 12 px wide (Settings::border). The app area is laid out
// inside it, so nothing is drawn under it, and taps go where the area's
// drawing is.
//
// The border's sides as held (Insets, heldBorder), the whole screen inside
// it (borderedScreenRect) and its drawing (blackBorder) are in border.h,
// shared with WxOS.
using ui::blackBorder;
using ui::borderedScreenRect;
using ui::heldBorder;
using ui::Insets;
// The app area inside the border: each side moved in by that side's
// width. With no border, areaRect().
constexpr Rect borderedAreaRect(Orientation o, const Border& b) {
  const Insets in = heldBorder(b, o);
  const Rect a = areaRect(o);
  return {a.x + in.left, a.y + in.top, a.w - in.left - in.right, a.h - in.top - in.bottom};
}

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

// The title at top-left and the rule under the row, across the area.
// Returns the title's place, which a tap opens the menu bar from. An app's
// title is black on white with no tab round it (docs/without-the-device-
// bar.md, "An app's title row").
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

// --- The launcher's bar -------------------------------------------------------

// The launcher has no title row: a thin bar floats at its top
// (docs/launcher.md, "The launcher's bar"; Figma "PxOS Apps", page "Without
// the device bar: round 1", rows 16 to 18). 8 px in from the area's left,
// right and top, 36 px tall, 6 px corners, a 1 px border, white inside, no
// shadow. Inside, black in Compact (and am or pm in Glance, the one font
// smaller, drawn bold by overstriking), each item
// centered on the bar's middle line: the time and am or pm, the battery
// tank, then at the right the category in its own pill with the Wi-Fi fan
// just left of it. It is the same in every font and either way the device
// is held; turned, it spans the wider area.
constexpr int kLauncherBarInset = 8;
constexpr int kLauncherBarH = 36;
constexpr int kLauncherBarRadius = 6;
// The launcher's grid starts here: the bar, then 12 px of paper (10 under
// the 2 px shadow it had until 2026-12-25). Classic's title row was this
// tall, so the grid is where it was; its rows then share the height left
// (App::launcherGapY()).
constexpr int kLauncherTop = 56;
// The Wi-Fi fan's look: off (Preferences > Wi-Fi's switch), on and not
// joined (or joining), or joined with some of its bands filled.
enum class WifiLook : uint8_t { Off, NotJoined, Joined };
struct LauncherBar {
  const char* time = "";      // "9:41", or "--:--" while the clock is not set
  const char* ampm = "";      // "am" or "pm" on the 12-hour clock, else ""
  int batteryPercent = -1;    // 0 to 100, -1 not known
  bool charging = false;
  WifiLook wifi = WifiLook::Off;
  int wifiBands = 0;          // joined: 1 to 3 filled
  const char* category = "";  // the category shown ("All")
  const char* note = nullptr; // in Glance after the battery, cut to fit, or none
};
Rect launcherBarRect(Size area);
// The category's pill: 28 px tall, 4 px inside the bar's top and foot,
// 6 px in from its right; its text in Compact's Bold with 20 px either
// side, at least 88 px wide and at most 200 (its text cut to fit).
Rect launcherCategoryPill(const char* category, Size area);
// What a tap opens the category list from: the pill, 8 px more to its
// left, to the area's right edge and the bar's whole band (0 to
// kLauncherTop), so the small pill keeps a finger-sized target.
Rect launcherCategoryTap(const char* category, Size area);
void launcherBar(Surface& s, const LauncherBar& bar, Size area);

// --- Floating bar -------------------------------------------------------------

// The floating bar (docs/without-the-device-bar.md, "The home button and
// the floating bar"): a hold of the home button opens it over the foot of
// the app area. White icons and labels on black, 12 px corners, no shadow
// and no time; 12 px clear of the area's sides and foot so it reads as
// floating, and at most 456 px wide, centered, so it is the same bar held
// either way. Its 4, 5 or 6 slots (Preferences > Screen > Floating Bar) share its
// width with More, always last, each its action's icon (as actionIcon()
// draws it) over its label in Compact (Glance with 6 slots). Slots never draw a pressed state.
// More open, the bar grows up by a row, or as many as it takes, of the
// actions its slots do not hold (floatMoreActions()), in the same columns;
// the first row keeps its place.
constexpr int kFloatingBarMargin = 12;
constexpr int kFloatingBarMaxW = kScreenW - 2 * kFloatingBarMargin;
constexpr int kFloatingBarH = 100;  // a row's
constexpr int kFloatingBarRadius = 12;
// In a slot: its icon in the 68 px square every icon keeps inside, 4 px
// down; its label's top kFloatingBarLabelY down.
constexpr int kFloatingBarIconH = 68;
constexpr int kFloatingBarLabelY = 4 + kFloatingBarIconH;
constexpr Rect floatingBarIconIn(const Rect& slot) { return {slot.x, slot.y + 4, slot.w, kFloatingBarIconH}; }
// The bar's place in an area of size `area`, in the area's coordinates, of
// `count` slots and with `more` actions of More's shown (0 while it is
// closed).
Rect floatingBarRect(Size area, int count, int more = 0);
// Item i's place in the bar `bar` of `count` slots: 0 is slot 1, `count` is
// More, and those after are More's actions, from the left of the row over
// it. And the item under point (x, y), which may be past the last one, or
// -1 off the bar. Preferences >
// Floating Bar draws the bar in its form, and taps it, the same way.
Rect floatingBarSlotIn(const Rect& bar, int i, int count);
int floatingBarSlotAtIn(const Rect& bar, int x, int y, int count);
// What the icons show besides their action: how the device is held, where
// the Rotation action turns it, and whether the keyboard is open.
struct BarState {
  Orientation held = Orientation::Upright;
  Orientation rotatesTo = Orientation::RightEdgeUp;
  bool keyboardOpen = false;
};
// The bar in `bar`: `slots` the actions of its slots, 1 first (`count` of
// them), each labelled as controlActionName() names a floating bar slot's,
// then More, and over them More's `moreCount` actions while it is open.
// White on black in either appearance (owner, 2026-12-25): Dark, it is drawn
// turned over, so App::draw()'s turning it again leaves it white on black.
// A 1 px white border sets it off from a black screen: always there Dark,
// and with `onBlack`, over a page that is itself drawn black.
void floatingBarIn(Surface& s, const Rect& bar, const ButtonAction* slots, int count, const BarState& state = {},
                   bool onBlack = false, const ButtonAction* more = nullptr, int moreCount = 0);
// Action `a`'s icon, white, centered in `r`. The icons are drawn at one
// size, about 50 x 44 px at most, whatever `r`. Actions no longer offered
// (Time, Scroll, Esc) and Nothing draw nothing.
void actionIcon(Surface& s, ButtonAction a, const Rect& r, const BarState& state);
// Palm's push buttons: rectangles side by side sharing their 2 px edges,
// the chosen one filled black with its name in white, each name centered
// in the font `f`.
void pushButtons(Surface& s, const Rect* r, const char* const* names, int count, int selected, const Font& f);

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

// A light background over `r`, around what is already drawn there
// (marks.h, shared with WxOS).
using marks::lightStipple;

// A divider: 1 px of gray, as between the keyboard's keys and the
// library's books. Mono has no gray, so there it is every other pixel
// black, which reads as gray at the panel's density.
void divider(Surface& s, const Rect& r);

// A command button: a rectangle with a 2 px border and each corner cut by
// a 4 px chamfer, at 45 degrees, its stroke 2 px across in every row along
// the cut (owner, 2026-12-04: "2px border, a 4px chamfer at the corner").
// A dialog's default button is dialogButton()'s, filled, at the right of
// its row (DialogBox::button()). No shadow: the border is the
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
// A command button on the action bar (docs/layout.md#the-action-bar): the
// same frame, its label in Glance whatever the font, its capitals centered
// in the button (owner, 2026-12-25: "let's try the mini font on the labels
// for the action bar"). Glance has no ellipsis, so "…" draws as three dots.
// Its buttons are the touch floor tall in every font, keyboard open or
// not: with the small label there is nothing more to hold (56 px at
// Classic's line until 2026-12-25, 52 over the keyboard).
constexpr int kActionButtonH = kTouchMin;
const Font& actionLabelFont();
std::string actionLabel(const char* label);
void actionButton(Surface& s, const Rect& r, const char* label);
// Where an action bar label's text box starts in a button at `top`, `h`
// tall: its capitals in the middle.
int actionLabelTop(int top, int h);
// A two-state setting's toggle (docs/layout.md#toggles): buttonBorder()'s
// frame round two words, the selected one white on a black block that a
// white ring keeps off the frame, the other black on white. The two halves
// are the same size and the words keep their places, so only the block
// moves.
// A toggle may name its states otherwise, as Date and Time's clock does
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
// A row that opens a page (Preferences' first screen, a panel's row that
// opens one of its pages, a search result): `name` in `nameFont` from
// `left`, and at the right, ending at `right`, a chevron pointing right
// (opensMark()) with `value` in Standard before it. The row's text top is
// `top`. The name is shown whole where it can be; the value is shown
// whole where it fits the room left, 24 px clear of the name, or not at
// all. Neither moves with the other's length.
void opensRow(Surface& s, int left, int right, int top, const Font& nameFont, const char* name, const char* value);
// The chevron alone, 8 x 16 px in 3 px strokes, its right edge at `right`
// and its middle at `cy`; and the room it and its gap to a value take.
void opensMark(Surface& s, int right, int cy);
constexpr int kOpensMarkRoom = 8 + 16;
// A list's check box, `r` (28 x 28 px at Classic's line).
void checkBox(Surface& s, const Rect& r, bool ticked);

// --- Dialogs ------------------------------------------------------------------
//
// Every dialog, alert and question has one look and one place
// (docs/layout.md#dialogs; the owner's round of 2026-12-27, Figma "PxOS
// Apps", page "Dialogs and Preferences: round 1"):
//   - Width: the area's, less the layout's side margin (dialogMargin(),
//     16 px at Classic's line, as a list's rows have) at each side, less its
//     shadow, so the box and its shadow keep the margin. Turned, no wider
//     than it is upright (the 480 px side less the same), centered.
//   - Place: its top kDialogTopUnderTitle px under the title row's foot
//     (220 px down at Classic's line), so a taller dialog grows down and its
//     title never moves. One too tall to end a margin above the area's foot,
//     or above the keyboard's rule while it is open below the screen, moves
//     up as far as it must, and no higher than kDialogMinTop. One too tall
//     for that too (a long Preferences dialog turned) ends nearer the
//     foot, as near as kDialogMinTop.
//   - Frame: square corners, a kDialogBorder px border, and a solid black
//     shadow dialogShadow() px to the right and below. Dark (dark()), the
//     shadow would be black on black, so a margin of paper (black once
//     turned over) that wide runs all round instead, covering what is
//     under it, and the white border alone sets the box off.
//   - Title: Bold on paper at the left, a rule under it, as an app's title
//     row is (kDialogTitleBand switches back to a black band, chrome.cpp).
//   - Buttons: along the foot under a rule, right-aligned, the default
//     action rightmost and filled (dialogButton()).
constexpr int kDialogBorder = 2;
// The rules under the title and over the buttons: the border's weight, as
// a rule across a list matches its border (owner, 2026-12-09: "an interior
// dividing line should match line weight to the border").
constexpr int kDialogRuleH = kDialogBorder;
constexpr int kDialogTopUnderTitle = 164;
constexpr int kDialogMinTop = 4;
// The most buttons a dialog's row holds (DialogBox::button()).
constexpr int kDialogMaxButtons = 4;
constexpr int dialogMargin(const LineLayout& type) { return type.px(16); }
constexpr int dialogShadow(const LineLayout& type) { return type.px(4); }
constexpr int dialogTop(const LineLayout& type) { return type.titleH() + kDialogTopUnderTitle; }
constexpr int dialogWidth(Size area, const LineLayout& type) {
  const int across = area.w < kScreenW ? area.w : kScreenW;
  return across - 2 * dialogMargin(type) - dialogShadow(type);
}
// The place of a dialog `h` tall, laid out for `type`, in an area of size
// `area`: as above, its foot no lower than a margin above the keyboard's
// rule `kbTop` (-1 while none is open below the screen), or, if it would
// not fit above the keyboard even at kDialogMinTop, over the keys as with
// the keyboard closed. `w` 0 is dialogWidth(); a dialog drawn at fixed
// sizes (Set Time) gives its own.
Rect dialogPlace(Size area, int h, const LineLayout& type, int kbTop = -1, int w = 0);
// The tallest dialog that stands at dialogTop() without moving up, for a
// dialog that chooses its height from the room it has (Edit Categories'
// rows, a long Preferences dialog's pitch).
int dialogRoom(Size area, const LineLayout& type, int kbTop = -1);
// The tallest dialog that fits at all: from kDialogMinTop to a margin above
// the keyboard's rule while it is open below, else to kDialogMinTop above
// the area's foot.
int dialogMostH(Size area, const LineLayout& type, int kbTop = -1);
// A dialog's frame and title at `r`, laid out for `type`, the line of the
// font it draws in; with `buttons`, the rule over its row of buttons
// (DialogBox::buttonTop()). Busy has none.
void dialogFrame(Surface& s, const Rect& r, const char* title, const LineLayout& type = kClassicLayout,
                 bool buttons = true);
// A dialog's button: a command button's shape; the default action filled,
// its label white on black, the others as every command button is.
void dialogButton(Surface& s, const Rect& r, const char* label, bool isDefault, const LineLayout& type = kClassicLayout);
// A dialog laid out for `type` (line_layout.h): where its parts go, each
// given as Classic's place in it (from its left and top edges).
struct DialogBox {
  Rect r;
  LineLayout type;
  constexpr int x(int c) const { return r.x + type.px(c); }
  constexpr int y(int c) const { return r.y + type.px(c); }
  // The top of its buttons: LineLayout::dialogButtonGap() above its foot.
  constexpr int buttonTop() const { return r.bottom() - type.dialogButtonGap() - type.buttonH(); }
  // The top of the rule over them.
  constexpr int buttonRuleTop() const { return buttonTop() - type.dialogButtonGap() - kDialogRuleH; }
  // Button `i` of its row of buttons, right-aligned: 0, the default, at
  // the right, each further one to the left of the one before, `gap`
  // (Classic's) apart, each of Classic's width `widths[i]` widened for its
  // label (LineLayout::buttonW()). A button a dialog does not show in some
  // state is still counted, so the others keep their places. A row too
  // wide for the dialog less its margins closes its gaps to 8 px, then
  // narrows its widest buttons, never below their labels.
  Rect buttonOf(const int* widths, const char* const* labels, int n, int i, int gap = 16) const;
  template <int N>
  Rect button(const int (&widths)[N], const char* const (&labels)[N], int i, int gap = 16) const {
    static_assert(N <= kDialogMaxButtons, "a dialog's row of buttons holds at most kDialogMaxButtons");
    return buttonOf(widths, labels, N, i, gap);
  }
};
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
// the screen (the Side Buttons page's ten actions, turned); one too tall for
// two columns of those has rows of kCompactItemH (a category picker of 18,
// turned).
// With `ruleBefore`, a rule across the list above that item, as Palm drew
// one above a category picker's Edit Categories…; its row keeps its place.
// With `itemFonts`, each item is drawn in its own font, as a font menu
// shows each font in itself (the default font picker); else in Standard.
constexpr int kPopupItemH = 60, kCompactItemH = 48;
// With `icons`, each item has its action's icon on a black tile of
// kIconTileW x kIconTileH before its name (the action lists of
// Preferences > Keyboard and Buttons > Side Buttons and Floating Bar), drawn as `state` says.
constexpr int kIconTileW = 54, kIconTileH = 48;
struct PopupIcons {
  const ButtonAction* actions = nullptr;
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
