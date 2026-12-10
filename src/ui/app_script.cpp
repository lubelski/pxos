// Script apps: an app that is a Lua script (script_vm.h) instead of code
// here. The script says what its screen holds; this lays it out, draws it,
// takes its taps and keeps its state and preferences.
// Part of card apps (card_apps.h), a probe.
#include "app.h"

#if X4_UI_CARD_APPS

#include <algorithm>

#include "app_layout.h"
#include "fonts.h"

namespace ui {

namespace {

constexpr int kButtonW = 130;           // a button's width in Classic, as New and Done
constexpr int kBigGap = 7;              // under a value's line, above its caption
constexpr int kBigUnitGap = 12;         // between a value and its unit
constexpr int kEmptyTop = 40, kEmptyPitch = 50;  // the lines in place of a value
constexpr const char* kAbout = "About";

bool hasGlyphs(const Font& f, const std::string& text) {
  for (size_t i = 0; i < text.size();) {
    const auto c = static_cast<unsigned char>(text[i]);
    const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    uint32_t code = n == 1 ? c : c & (0x7F >> n);
    for (int k = 1; k < n && i + static_cast<size_t>(k) < text.size(); ++k)
      code = code << 6 | (static_cast<unsigned char>(text[i + static_cast<size_t>(k)]) & 0x3F);
    if (!findGlyph(f, code)) return false;
    i += static_cast<size_t>(n);
  }
  return true;
}

}  // namespace

Refresh App::scriptFailed() { return cardAppFailed(vm_->errorWhere().c_str(), vm_->errorWhat()); }

bool App::updateScript() {
  vm_->setClock(clockKnown_, now(nowMs_));
  ScriptView v;
  if (!vm_->view(v)) {
    scriptFailed();
    return true;
  }
  scriptMinute_ = toSeconds(now(nowMs_)) / 60;
  scriptFresh_ = true;
  if (v.title.empty()) v.title = card_.label;
  if (v == scriptView_) return false;
  scriptView_ = std::move(v);
  // The menus: the script's, with About at the end of Options, as every
  // app has it.
  scriptItems_.clear();
  scriptMenus_.clear();
  bool options = false;
  for (const ScriptView::Menu& m : scriptView_.menus) {
    std::vector<const char*>& items = scriptItems_.emplace_back();
    for (const std::string& i : m.items) items.push_back(i.c_str());
    if (m.title != "Options" && !items.empty()) continue;
    options = true;
    items.push_back(kAbout);
  }
  if (!options) scriptItems_.push_back({kAbout});
  for (size_t i = 0; i < scriptItems_.size(); ++i)
    scriptMenus_.push_back({i < scriptView_.menus.size() ? scriptView_.menus[i].title.c_str() : "Options",
                            scriptItems_[i].data(), static_cast<int>(scriptItems_[i].size())});
  return true;
}

Refresh App::afterScript(bool ok) {
  if (!ok) return scriptFailed();
  switch (vm_->takeRequest()) {
    case ScriptRequest::SetTime: return openSetTime("menu");
    case ScriptRequest::SetDate: return openSetDate("menu");
    case ScriptRequest::None: break;
  }
  const bool changed = updateScript();
  return screen_ != Screen::Script ? fullRefresh() : changed ? Refresh::Fast : Refresh::None;
}

// Only what the script shows matters: a minute that changes nothing on its
// screen draws nothing. A full refresh on the hour clears what an hour of
// fast ones left.
Refresh App::scriptMinute(const DateTime& t) {
  const Refresh r = afterScript(true);
  if (r != Refresh::Fast) return r;
  log("ui: script minute app=%s refresh=%s", card_.key.c_str(), t.minute == 0 ? "full" : "fast");
  return t.minute == 0 ? fullRefresh() : r;
}

bool App::isScriptItem(int menu, int item) const {
  return screen_ == Screen::Script && static_cast<size_t>(menu) < scriptView_.menus.size() &&
         static_cast<size_t>(item) < scriptView_.menus[static_cast<size_t>(menu)].items.size();
}

Rect App::scriptButton(int i) const {
  const std::vector<std::string>& b = scriptView_.buttons;
  if (static_cast<size_t>(i) >= b.size()) return {};
  std::vector<const char*> labels;
  for (const std::string& l : b) labels.push_back(l.c_str());
  const std::vector<int> widths(b.size(), kButtonW);
  return lowerLeftRow(i, widths.data(), labels.data());
}

Refresh App::tapScript(int x, int y) {
  for (int i = 0; i < static_cast<int>(scriptView_.buttons.size()); ++i)
    if (scriptButton(i).contains(x, y)) {
      log("ui: script button=\"%s\"", scriptView_.buttons[static_cast<size_t>(i)].c_str());
      vm_->setClock(clockKnown_, now(nowMs_));
      return afterScript(vm_->button(i));
    }
  return Refresh::None;
}

void App::saveScriptState(const char* why) {
  std::string s;
  if (!vm_->saveState(s)) {
    log("ui: script state app=%s error=\"%s\"", card_.key.c_str(), vm_->errorWhat().c_str());
    return;
  }
  if (s == cardState_) return;
  const bool ok = cardHost_.files &&
                  cardHost_.files->replace(card_.key + ".state", reinterpret_cast<const uint8_t*>(s.data()), s.size());
  log("ui: script state written app=%s bytes=%u ok=%d why=%s", card_.key.c_str(), static_cast<unsigned>(s.size()),
      ok ? 1 : 0, why);
  cardState_ = std::move(s);
}

// --- Drawing ------------------------------------------------------------------

void App::drawScript(Surface& s) const {
  const int top = titleRow().h;
  const int bottom = scriptView_.buttons.empty() ? contentBottom() : buttonsTop();
  if (scriptView_.hasBig) drawBig(s, {0, top, area().w, bottom - top});
  for (int i = 0; i < static_cast<int>(scriptView_.buttons.size()); ++i)
    chrome::commandButton(s, scriptButton(i), scriptView_.buttons[static_cast<size_t>(i)].c_str(), i == 0, layout());
}

// A value in the largest figures it fits in, its unit on its baseline, and a
// line under it: one block, in the middle of the box.
void App::drawBig(Surface& s, const Rect& box) const {
  const ScriptView& v = scriptView_;
  const Font& line = fonts::kStandard;
  const Font& unit = fonts::kBold;
  const int unitW = v.unit.empty() ? 0 : kBigUnitGap + Surface::textWidth(unit, v.unit.c_str());
  const Font* f = &fonts::kDigitsLarge;
  const auto fits = [&] {
    return hasGlyphs(*f, v.value) && Surface::textWidth(*f, v.value.c_str()) + unitW <= box.w - 32;
  };
  if (!fits()) f = &fonts::kDigitsMedium;
  if (!fits()) f = &fonts::kBold;
  const bool under = !v.caption.empty() || !v.empty.empty();
  const int blockH = f->lineHeight + (under ? kBigGap + line.lineHeight : 0);
  const int top = box.y + (box.h - blockH) / 2;
  if (!v.empty.empty()) {
    for (size_t i = 0; i < v.empty.size(); ++i)
      s.textCentered(line, box.x, box.w, top + kEmptyTop + static_cast<int>(i) * kEmptyPitch, v.empty[i].c_str(), kBlack);
    return;
  }
  const int valueW = Surface::textWidth(*f, v.value.c_str());
  const int x = box.x + (box.w - valueW - unitW) / 2;
  s.text(*f, x, top, v.value.c_str(), kBlack);
  if (unitW) s.text(unit, x + valueW + kBigUnitGap, top + f->ascent - unit.ascent, v.unit.c_str(), kBlack);
  if (!v.caption.empty()) s.textCentered(line, box.x, box.w, top + f->lineHeight + kBigGap, v.caption.c_str(), kBlack);
}

}  // namespace ui

#endif  // X4_UI_CARD_APPS
