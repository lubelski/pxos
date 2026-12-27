// Preferences > Wi-Fi (docs/wifi.md): the switch, the network the device
// syncs with, what the radio is doing or last did, Scan, Other… and Forget,
// and the networks in range; and the dialog that takes a password, or the
// name of a network that does not announce it, on the device's keyboard.
//
// The radio works in the background (net::WifiService): the panel shows
// "Scanning…" or "Joining …" in its status lines, which keep their room in
// every state, and goes on taking taps. A tap that asks for more radio work
// meanwhile waits its turn; nothing is dropped.

#include <algorithm>
#include <cstdio>

#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

// On the form's rows (App::formBlockTop()), as the other panels: Wi-Fi's
// toggle and the network (a line each), then two status lines
// 32 px apart (Classic's), the buttons 16 px under them, a rule 14 px
// under the buttons and the list 12 px under the rule.
constexpr int kWifiStatusLineH = 32;
constexpr int kWifiRowH = 56;
constexpr int kWifiButtonW[3] = {120, 140, 140};
constexpr const char* kWifiButtons[3] = {"Scan", "Other…", "Forget"};
constexpr size_t kMaxNetworkName = 32, kMaxPassword = 64;

// The dialog: a title, a line naming the network, the field, two buttons.
// 272 px at Classic's line (288 until 2026-12-27), so with the keyboard open
// it ends a margin above the keys and still stands at the dialogs' top.
constexpr int kWifiDialogH = 272;
constexpr int kWifiDialogLabelTop = 72, kWifiDialogFieldTop = 112;

// Signal bars: four, rising, filled up to the network's.
void drawBars(Surface& s, int x, int y, int bars) {
  for (int i = 0; i < 4; ++i) {
    const int h = 8 + i * 6;
    const Rect r = {x + i * 8, y + 26 - h, 6, h};
    if (i < bars) {
      s.fill(r, kBlack);
    } else {
      s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(1), 1.5f, kBlack);
    }
  }
}

// A padlock: a network that asks for a password.
void drawLock(Surface& s, int x, int y) {
  s.strokeRoundRect(x + 4, y, 12, 14, Corners::all(6), 2.5f, kBlack);
  s.fillRoundRect(x, y + 10, 20, 16, Corners::all(3), kBlack);
}

}  // namespace

// --- The panel ---------------------------------------------------------------------------

// The status lines' first: under the toggle's and the network's lines.
int App::wifiStatusTop() const { return formBlockTop(0, 2); }

Rect App::wifiButton(int i) const {
  const LineLayout l = layout();
  return chrome::rowButton(l, l.px(16), wifiStatusTop() + 2 * l.px(kWifiStatusLineH) + l.px(16), l.tapH(56),
                           kWifiButtonW, kWifiButtons, i);
}

int App::wifiRuleY() const { return wifiButton(0).bottom() + layout().px(14); }

Rect App::wifiRow(int i) const {
  const int h = layout().tapH(kWifiRowH);
  return {0, wifiRuleY() + 2 + layout().px(10) + i * h, formW(), h};
}

int App::wifiPanelBottom() const {
  const int rows = wifiOn() ? static_cast<int>(wifi_->state().networks.size()) : 0;
  return wifiRow(rows).y + layout().px(8);
}

// The status lines: what the radio is doing, or how its last work went.
std::string App::wifiStatus(int line) const {
  std::string text;
  if (!wifiOn()) {
    text = "Wi-Fi is off. Turn it on to see the networks in range.";
  } else {
    const WifiState& st = wifi_->state();
    if (st.job == WifiState::Job::Scanning) {
      text = "Scanning…";
    } else if (st.job == WifiState::Job::Joining) {
      text = "Joining " + st.joiningName + "…";
    } else if (st.joined == WifiState::Joined::Failed) {
      text = st.failure;
    } else if (st.joined == WifiState::Joined::Ok && st.joinedName == wifi_->network()) {
      text = "Joined " + st.joinedName + ". Signal: " + signalWord(st.joinedRssi) + ".";
    } else if (st.scanned && st.scanFailed) {
      text = "The scan did not finish. Scan again.";
    } else if (st.scanned && st.networks.empty()) {
      text = "No networks in range.";
    } else if (st.scanned) {
      const size_t n = st.networks.size();
      text = (n == 1 ? std::string("1 network") : std::to_string(n) + " networks") + " in range. Choose one to join.";
    } else if (!wifi_->network().empty()) {
      text = "Sync joins this network when it runs.";
    } else {
      text = "Scan to see the networks in range.";
    }
  }
  std::string a, b;
  // To where the form's controls end, short of the scroll bar.
  wrapTwo(fonts::kStandard, text, formBox(0).right() - layout().px(16), a, b);
  return line == 0 ? a : b;
}

void App::drawWifi(Surface& s) const {
  const LineLayout lay = layout();
  drawToggle(s, Toggle::Wifi);
  const std::string net = wifi_ && !wifi_->network().empty() ? wifi_->network() : "None";
  formValueRow(s, formBlockTop(0, 1), "Network:", net.c_str());
  // Two lines, kept whatever the status says, so nothing below moves.
  for (int l = 0; l < 2; ++l)
    s.text(fonts::kStandard, lay.px(16), wifiStatusTop() + l * lay.px(kWifiStatusLineH), wifiStatus(l).c_str(),
           kBlack);
  const bool remembered = wifi_ && !wifi_->network().empty();
  for (int i = 0; i < 3; ++i) {
    if (i == 2 && !remembered) continue;  // Forget, the last, only with a network to forget
    chrome::commandButton(s, wifiButton(i), kWifiButtons[i], false, lay);
  }
  s.fill({lay.px(16), wifiRuleY(), formW() - 2 * lay.px(16), 2}, kBlack);
  if (!wifiOn()) return;
  const std::vector<WifiNetwork>& nets = wifi_->state().networks;
  for (size_t i = 0; i < nets.size(); ++i) {
    const Rect r = wifiRow(static_cast<int>(i));
    const WifiNetwork& n = nets[i];
    drawBars(s, 24, r.y + (r.h - 28) / 2, signalBars(n.rssi));
    // The network remembered stands out, as a category chosen does.
    const Font& f = remembered && n.name == wifi_->network() ? fonts::kBold : fonts::kStandard;
    s.text(f, 72, r.y + (r.h - f.lineHeight) / 2, fitted(f, n.name, formW() - 72 - 72).c_str(), kBlack);
    if (n.secured) drawLock(s, formW() - 48, r.y + (r.h - 26) / 2);
    if (i + 1 < nets.size()) s.fill({72, r.bottom() - 1, formW() - 88, 1}, kBlack);
  }
}

Refresh App::tapWifi(int x, int y) {
  if (!wifi_) return Refresh::None;
  if (toggleRow(Toggle::Wifi).band.contains(x, y)) return tapToggle(Toggle::Wifi, x);
  if (wifiButton(0).contains(x, y)) {
    log("ui: wifi tap scan");
    if (!wifi_->enabled()) wifi_->setEnabled(true);
    wifi_->scan();
    return Refresh::Fast;
  }
  if (wifiButton(1).contains(x, y)) return openWifiDialog(WifiDialog::Name, "");
  if (!wifi_->network().empty() && wifiButton(2).contains(x, y)) {
    log("ui: wifi tap forget");
    wifi_->forget();
    return Refresh::Fast;
  }
  if (!wifi_->enabled()) return Refresh::None;
  const std::vector<WifiNetwork>& nets = wifi_->state().networks;
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!wifiRow(static_cast<int>(i)).contains(x, y)) continue;
    const WifiNetwork& n = nets[i];
    log("ui: wifi tap network=%u secured=%d", static_cast<unsigned>(i), n.secured ? 1 : 0);
    // The network remembered joins with its saved password; another that
    // asks for one asks; an open one joins.
    if (n.name == wifi_->network()) {
      wifi_->rejoin();
      return Refresh::Fast;
    }
    if (n.secured) return openWifiDialog(WifiDialog::Password, n.name);
    wifi_->join(n.name, "");
    return Refresh::Fast;
  }
  return Refresh::None;
}

Refresh App::wifiChanged() {
  // The launcher's bar shows the Wi-Fi fan: a refresh when it changes.
  if (!asleep_ && screen_ == Screen::Launcher && overlay_ == Overlay::None && pressedCell_ < 0) {
    if (barWifiKey() == barWifiShown_) return Refresh::None;
    int bands = 0;
    const chrome::WifiLook look = barWifi(bands);
    log("ui: launcher wifi look=%s bands=%d",
        look == chrome::WifiLook::Off ? "off" : look == chrome::WifiLook::Joined ? "joined" : "not_joined", bands);
    return noteRefresh(Refresh::Fast);
  }
  // The first screen's Wi-Fi row: when what it says changes.
  if (!asleep_ && screen_ == Screen::Prefs && prefsIndex_ && overlay_ == Overlay::None &&
      prefsPanelValue(PrefsPanel::Wifi) != prefsWifiShown_) {
    log("ui: wifi changed");
    return noteRefresh(Refresh::Fast);
  }
  if (asleep_ || !onPanel(PrefsPanel::Wifi) || overlay_ != Overlay::None) return Refresh::None;
  // The list may have grown or shrunk: the page it shows stays in it.
  prefsPage_ = std::min(prefsPage_, prefsPages() - 1);
  log("ui: wifi changed");
  return noteRefresh(Refresh::Fast);
}

// --- The dialog --------------------------------------------------------------------------

Refresh App::openWifiDialog(WifiDialog d, const std::string& network) {
  wifiDialog_ = d;
  wifiFor_ = network;
  wifiText_.clear();
  if (!kbOpen_) {
    setKeyboardOpen(true);
    wifiKbOpened_ = true;
  }
  kbLayout_ = lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  overlay_ = Overlay::WifiText;
  log("ui: dialog open name=%s", d == WifiDialog::Password ? "wifi_password" : "wifi_name");
  return Refresh::Fast;
}

// Laid out for the default font's line (chrome::DialogBox), as the
// category name dialog is: its buttons 16 px above its foot.
Rect App::wifiDialogRect() const {
  const LineLayout l = layout();
  return dialogPlace(l.dialogH(kWifiDialogH, 16), l);
}

Rect App::wifiDialogField() const {
  const chrome::DialogBox d = {wifiDialogRect(), layout()};
  return {d.x(16), d.y(kWifiDialogFieldTop), d.r.w - 2 * d.type.px(16), d.type.tapH(56)};
}

Rect App::wifiDialogButton(int i) const {
  static constexpr int kW[2] = {124, 140};
  const char* const labels[2] = {wifiDialog_ == WifiDialog::Password ? "Join" : "Next", "Cancel"};
  return chrome::DialogBox{wifiDialogRect(), layout()}.button(kW, labels, i);
}

Refresh App::tapWifiDialog(int x, int y) {
  if (kbBelow() && y >= kbRuleY()) {
    const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY(), false);  // no Hide
    return k ? wifiDialogKey(*k) : Refresh::None;
  }
  if (wifiDialogButton(0).contains(x, y)) return wifiDialogOk();
  if (wifiDialogButton(1).contains(x, y)) {
    log("ui: dialog cancel name=%s", wifiDialog_ == WifiDialog::Password ? "wifi_password" : "wifi_name");
    return closeWifiDialog();
  }
  return Refresh::None;  // modal
}

Refresh App::wifiDialogKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // the dialog's keyboard has none (App::kbHasHide())
      return modeKey(k);
    case KeyKind::Return:
      log("ui: kb key=return");
      return wifiDialogOk();
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (wifiText_.empty()) return Refresh::None;
      while (!wifiText_.empty() && (static_cast<unsigned char>(wifiText_.back()) & 0xC0) == 0x80) wifiText_.pop_back();
      if (!wifiText_.empty()) wifiText_.pop_back();
      return Refresh::Fast;
    case KeyKind::Tab:
      return Refresh::None;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      // A password or a network's name is never logged, a key at a time
      // or whole.
      log("ui: kb key=*");
      const size_t most = wifiDialog_ == WifiDialog::Password ? kMaxPassword : kMaxNetworkName;
      if (wifiText_.size() >= most) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(wifiText_.size()));
        return Refresh::None;
      }
      wifiText_.push_back(c);
      if (kbShift_ == keyboard::Shift::Once && k.kind == KeyKind::Char) kbShift_ = keyboard::Shift::Off;
      return Refresh::Fast;
    }
  }
  return Refresh::None;
}

Refresh App::wifiDialogOk() {
  if (wifiDialog_ == WifiDialog::Name) {
    // An empty name does nothing; else on to its password (none for an
    // open network).
    if (wifiText_.empty()) return Refresh::None;
    log("ui: dialog ok name=wifi_name bytes=%u", static_cast<unsigned>(wifiText_.size()));
    const std::string name = wifiText_;
    const bool opened = wifiKbOpened_;
    wifiKbOpened_ = false;
    Refresh r = openWifiDialog(WifiDialog::Password, name);
    wifiKbOpened_ = opened;
    return r;
  }
  log("ui: dialog ok name=wifi_password");
  if (wifi_) {
    if (!wifi_->enabled()) wifi_->setEnabled(true);
    wifi_->join(wifiFor_, wifiText_);
  }
  return closeWifiDialog();
}

Refresh App::closeWifiDialog() {
  // What was typed goes no further than the join.
  std::fill(wifiText_.begin(), wifiText_.end(), '\0');
  wifiText_.clear();
  if (wifiKbOpened_) {
    wifiKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::None;
  return closeRefresh();
}

void App::drawWifiDialog(Surface& s) const {
  const Rect r = wifiDialogRect();
  const bool password = wifiDialog_ == WifiDialog::Password;
  const chrome::DialogBox d = {r, layout()};
  chrome::dialogFrame(s, r, password ? "Password" : "Other Network", d.type);
  const std::string label = password ? "For " + wifiFor_ : std::string("The network's name:");
  s.text(fonts::kStandard, d.x(16), d.y(kWifiDialogLabelTop),
         fitted(fonts::kStandard, label, r.w - 2 * d.type.px(16)).c_str(), kBlack);
  const Rect f = wifiDialogField();
  s.strokeRoundRect(f.x, f.y, f.w, f.h, Corners::all(6), 3, s.gray() ? kDark : kBlack);
  // Shown as typed: on a keyboard on glass, a password typed blind is a
  // password typed wrong. The field shows its last characters.
  const std::string shown = tail(fonts::kStandard, wifiText_, f.w - 40);
  const int top = f.y + (f.h - fonts::kStandard.lineHeight) / 2;
  const int end = s.text(fonts::kStandard, f.x + 16, top, shown.c_str(), kBlack);
  s.fill({end + 2, top + 2, 2, fonts::kStandard.lineHeight - 4}, kBlack);
  chrome::dialogButton(s, wifiDialogButton(0), password ? "Join" : "Next", true, d.type);
  chrome::dialogButton(s, wifiDialogButton(1), "Cancel", false, d.type);
}

}  // namespace ui
