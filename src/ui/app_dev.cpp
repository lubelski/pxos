// Developer mode's two App commands (docs/developer-mode.md): `dev open`
// and `dev home`. The rest of developer mode drives the App as the
// device's touch and buttons do, through src/main.cpp's input queue.
#include <cctype>
#include <string>

#include "app.h"

namespace ui {

namespace {

bool sameName(const std::string& a, const char* b) {
  size_t i = 0;
  for (; i < a.size() && b[i] != '\0'; ++i)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return i == a.size() && b[i] == '\0';
}

}  // namespace

Refresh App::devOpenApp(const std::string& name, uint32_t nowMs, bool& found) {
  found = false;
  AppId id = kApps[0];
  for (const AppId a : kApps) {
    // Its label, its whole name, or its key: "Books" and "reader" both open
    // the books app, whose label was Reader.
    if (sameName(name, appName(a)) || sameName(name, appTitle(a)) || sameName(name, appKey(a))) {
      id = a;
      found = true;
      break;
    }
  }
  // Else one of the card's, by its name or its folder.
  int card = -1;
  for (int i = static_cast<int>(cardApps_.size()) - 1; !found && i >= 0; --i) {
    const CardApp& a = cardApps_[static_cast<size_t>(i)];
    if (sameName(name, a.key.c_str()) || (card < 0 && sameName(name, a.name.c_str()))) card = i;
  }
  found = found || card >= 0;
  if (!found || asleep_) return Refresh::None;
  if (overlay_ == Overlay::Busy) {
    log("ui: dev open refused reason=busy");
    return Refresh::None;
  }
  nowMs_ = nowMs;
  log("ui: dev open app=%s", card >= 0 ? cardApps_[static_cast<size_t>(card)].key.c_str() : appName(id));
  Refresh r = Refresh::None;
  {
    const UseFont use(*this, screenFont());
    // Leaving the screen shown as Home does: what is typed is saved, the
    // app's place kept, anything open closed.
    if (screen_ != Screen::Launcher || overlay_ != Overlay::None) r = goHome();
  }
  const UseFont use(*this, screenFont());
  return noteRefresh(moreRefresh(r, card >= 0 ? openCardApp(card) : openApp(id)));
}

Refresh App::devHome(uint32_t nowMs) {
  if (asleep_ || (screen_ == Screen::Launcher && overlay_ == Overlay::None)) return Refresh::None;
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  return noteRefresh(goHome());
}

}  // namespace ui
