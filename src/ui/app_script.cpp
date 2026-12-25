// A card app's screen: its script says what the screen holds (script_vm.h),
// and this lays it out, draws it and takes its taps. The script is asked on
// an event, never in a draw.
#include <algorithm>

#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

// Classic's sizes, scaled by the font's line (line_layout.h).
constexpr int kMargin = 16;
constexpr int kButtonW = 130;   // as New and Done
constexpr int kButtonRows = 12;  // between rows of buttons
constexpr int kUnitGap = 12;    // between a value and its unit
constexpr int kCaptionGap = 8;  // under a value's line, above its caption
constexpr int kPartGap = 24;    // between parts

constexpr const char* kPreferences = "Preferences…";
constexpr const char* kAbout = "About";

int64_t minuteOf(const DateTime& t) { return toSeconds(t) / 60; }

bool hasGlyphs(const Font& f, const std::string& text) {
  for (size_t i = 0; i < text.size();) {
    const auto c = static_cast<unsigned char>(text[i]);
    const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    uint32_t code = n == 1 ? c : c & (0x7F >> n);
    for (size_t k = 1; k < n && i + k < text.size(); ++k) code = code << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3F);
    if (!findGlyph(f, code)) return false;
    i += n;
  }
  return true;
}

// `text` cut to 24 characters, for a menu or a button.
std::string label(const std::string& text) {
  size_t n = 0;
  for (size_t i = 0; i < text.size(); ++i)
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80 && ++n > 24) return text.substr(0, i) + "…";
  return text;
}

}  // namespace

Refresh App::scriptFailed() { return cardAppFailed(card_->vm.errorWhere(), card_->vm.errorWhat()); }

bool App::updateScript() {
  CardAppOpen& c = *card_;
  c.vm.setClock(clockKnown_, now(nowMs_), timeFormat());
  c.minute = minuteOf(now(nowMs_));
  c.fresh = true;
  ScriptView v;
  if (!c.vm.view(v, c.state)) {
    scriptFailed();
    return true;
  }
  for (ScriptView::Menu& m : v.menus)
    for (std::string& i : m.items) i = label(i);
  for (std::string& b : v.buttons) b = label(b);
  const bool first = !c.shown;
  c.shown = true;
  if (v == c.view && !first) return false;
  c.view = std::move(v);
  // Its menus, Options with Preferences… and About at its end, as every
  // app has it.
  c.items.clear();
  c.menus.clear();
  const auto atOptionsEnd = [&c](std::vector<const char*>& items) {
    if (!c.prefs.empty()) items.push_back(kPreferences);
    items.push_back(kAbout);
  };
  bool options = false;
  for (const ScriptView::Menu& m : c.view.menus) {
    std::vector<const char*>& items = c.items.emplace_back();
    for (const std::string& i : m.items) items.push_back(i.c_str());
    // One with nothing in it gets them too, since a menu has to hold
    // something.
    if ((m.title != "Options" || options) && !items.empty()) continue;
    options = true;
    atOptionsEnd(items);
  }
  if (!options) atOptionsEnd(c.items.emplace_back());
  for (size_t i = 0; i < c.items.size(); ++i)
    c.menus.push_back({i < c.view.menus.size() ? c.view.menus[i].title.c_str() : "Options", c.items[i].data(),
                       static_cast<int>(c.items[i].size())});
  return true;
}

Refresh App::afterScript(bool ok) {
  if (!ok) return scriptFailed();
  const bool changed = updateScript();
  return screen_ != Screen::Script ? fullRefresh() : changed ? Refresh::Fast : Refresh::None;
}

// The view is asked for again each minute, for an app that shows the time.
// One that shows nothing new draws nothing; on the hour a full refresh
// clears what an hour of fast ones left.
Refresh App::scriptTick() {
  if (!card_ || screen_ != Screen::Script || overlay_ != Overlay::None || !clockKnown_) return Refresh::None;
  const DateTime t = now(nowMs_);
  if (minuteOf(t) == card_->minute) return Refresh::None;
  const Refresh r = afterScript(true);
  if (r != Refresh::Fast) return r;
  log("ui: card minute app=%s refresh=%s", card_->app.key.c_str(), t.minute == 0 ? "full" : "fast");
  return t.minute == 0 ? fullRefresh() : r;
}

bool App::isScriptItem(int menu, int item) const {
  return screen_ == Screen::Script && static_cast<size_t>(menu) < card_->view.menus.size() &&
         static_cast<size_t>(item) < card_->view.menus[static_cast<size_t>(menu)].items.size();
}

Refresh App::scriptItem(int menu, int item) {
  card_->vm.setClock(clockKnown_, now(nowMs_), timeFormat());
  const Refresh r = afterScript(card_->vm.menuItem(menu, item));
  // The menu closed, whatever else.
  return screen_ == Screen::Script ? moreRefresh(r, closeRefresh()) : r;
}

// The buttons are in the lower left, as New and Done are, in as many rows
// as they need.
Rect App::scriptButton(int i) const {
  const std::vector<std::string>& b = card_->view.buttons;
  if (i < 0 || static_cast<size_t>(i) >= b.size()) return {};
  const LineLayout l = layout();
  const int left = l.px(kMargin), right = area().w - left;
  const int h = chrome::kActionButtonH;
  Rect out = {};
  int x = left, row = 0, mine = 0;
  for (size_t k = 0; k < b.size(); ++k) {
    const int w = std::min(l.buttonW(kButtonW, Surface::textWidth(fonts::kStandard, b[k].c_str())), right - left);
    if (x > left && x + w > right) x = left, ++row;
    if (static_cast<int>(k) == i) out = {x, 0, w, h}, mine = row;
    x += w + l.buttonGap();
  }
  out.y = buttonsTop() - (row - mine) * (h + l.px(kButtonRows));
  return out;
}

int App::scriptButtonsTop() const { return card_->view.buttons.empty() ? contentBottom() : scriptButton(0).y; }

Refresh App::tapScript(int x, int y) {
  for (int i = 0; i < static_cast<int>(card_->view.buttons.size()); ++i)
    if (scriptButton(i).contains(x, y)) {
      log("ui: card button=%d", i + 1);
      card_->vm.setClock(clockKnown_, now(nowMs_), timeFormat());
      return afterScript(card_->vm.button(i));
    }
  return Refresh::None;
}

// --- Drawing ------------------------------------------------------------------

// The parts down the middle of the screen, in their order, as one block.
// What does not fit is left off.
void App::drawScript(Surface& s) const {
  const ScriptView& v = card_->view;
  const LineLayout l = layout();
  const Font& body = fonts::kStandard;
  const Font& bold = fonts::kBold;
  const int left = l.px(kMargin), width = area().w - 2 * left;
  const int top = titleRow().h, bottom = actionBarShown() ? actionBarTop() : contentBottom();

  // Each part wrapped and measured first, for where the block starts.
  struct Laid {
    const Font* figures = nullptr;  // a Big's value
    std::string value;
    std::vector<std::string> lines;  // a Big's caption, or a Text's words
    int unitW = 0, h = 0;
  };
  const auto wrapped = [&](const std::string& text) {
    std::vector<TextLine> at;
    std::vector<std::string> out;
    wrapText(body, text, width, at);
    for (const TextLine& t : at) {
      std::string line = text.substr(static_cast<size_t>(t.start), static_cast<size_t>(t.end - t.start));
      while (!line.empty() && line.back() == ' ') line.pop_back();
      out.push_back(std::move(line));
    }
    return out;
  };
  std::vector<Laid> laid;
  int total = 0;
  for (const ScriptView::Part& p : v.parts) {
    Laid a;
    if (p.kind == ScriptView::Part::Kind::Big) {
      // The largest figures it fits in, else Bold.
      a.unitW = p.unit.empty() ? 0 : l.px(kUnitGap) + Surface::textWidth(bold, p.unit.c_str());
      const auto fits = [&](const Font& f) {
        return hasGlyphs(f, p.value) && Surface::textWidth(f, p.value.c_str()) + a.unitW <= width;
      };
      a.figures = fits(fonts::kDigitsLarge) ? &fonts::kDigitsLarge : fits(fonts::kDigitsMedium) ? &fonts::kDigitsMedium : &bold;
      a.value = fitted(*a.figures, p.value, std::max(0, width - a.unitW));
      a.h = a.figures->lineHeight;
      if (!p.caption.empty()) {
        a.lines = wrapped(p.caption);
        a.h += l.px(kCaptionGap);
      }
    } else {
      a.lines = wrapped(p.value);
    }
    a.h += static_cast<int>(a.lines.size()) * body.lineHeight;
    total += (laid.empty() ? 0 : l.px(kPartGap)) + a.h;
    laid.push_back(std::move(a));
  }
  int y = std::max(top + l.px(8), top + (bottom - top - total) / 2);
  for (size_t i = 0; i < laid.size(); ++i) {
    const Laid& a = laid[i];
    const ScriptView::Part& p = v.parts[i];
    if (a.figures) {
      if (y + a.figures->lineHeight > bottom) break;
      const int w = Surface::textWidth(*a.figures, a.value.c_str());
      const int x = left + (width - w - a.unitW) / 2;
      s.text(*a.figures, x, y, a.value.c_str(), kBlack);
      if (a.unitW)
        s.text(bold, x + w + l.px(kUnitGap), y + a.figures->ascent - bold.ascent, p.unit.c_str(), kBlack);
      y += a.figures->lineHeight + (a.lines.empty() ? 0 : l.px(kCaptionGap));
    }
    for (const std::string& line : a.lines) {
      if (y + body.lineHeight > bottom) break;
      s.textCentered(body, left, width, y, line.c_str(), kBlack);
      y += body.lineHeight;
    }
    y += l.px(kPartGap);
  }
  for (int i = 0; i < static_cast<int>(v.buttons.size()); ++i) {
    const Rect r = scriptButton(i);
    chrome::actionButton(s, r, fitted(chrome::actionLabelFont(), chrome::actionLabel(v.buttons[static_cast<size_t>(i)].c_str()), r.w - 8).c_str());
  }
}

}  // namespace ui
