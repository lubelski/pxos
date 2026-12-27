// Browser > Options > Instapaper… (docs/instapaper.md): whether the
// account's token is kept, a check of it against Instapaper, and the ways
// to set or clear it. Two dialogs: Instapaper itself, with no keyboard,
// and Instapaper Token, the token typed with the keyboard below, as
// Preferences > Wi-Fi's password is.
//
// The token goes from the field to web::InstapaperAccount::set(), the one
// way in for every route, and is never shown again, never logged, and
// never kept here: the field is wiped whenever its dialog closes. What the
// dialog says comes from the last thing that happened, in two status
// lines that keep their room in every state, so nothing below them moves
// (design axiom 3).

#include <algorithm>
#include <cstring>

#include "../web/instapaper.h"
#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

// At Classic's line: the title band, "Token:", two status lines 32 px
// apart, a row of Set Token…, Check and Clear, and Done at the foot, 16 px
// above it.
constexpr int kDialogW = 464, kDialogH = 368;
constexpr int kTokenLineTop = 72, kStatusTop = 112, kStatusLineH = 32, kStatusLines = 3, kRowTop = 224;
constexpr const char* kRowLabels[3] = {"Set Token…", "Check", "Clear"};
// The row's buttons: each its label's width and the same room either side,
// 20 px at Classic's line, less where a font's wider letters need it to
// fit the dialog (never under the 4 px every button keeps), 16 px apart.
constexpr int kRowPad = 20, kRowGap = 16;
constexpr int kDoneW[1] = {124};
constexpr const char* kDoneLabel[1] = {"Done"};
// Instapaper Token: laid out as Wi-Fi's password dialog.
constexpr int kTokenW = 464, kTokenH = 288, kTokenLabelTop = 72, kTokenFieldTop = 112;

// Where the card's file is, as a person sees it on a computer.
constexpr const char* kFileOnComputer = "pxos/instapaper-token.txt";

}  // namespace

// --- What it says ----------------------------------------------------------------

std::string App::instapaperStatusText() const {
  const InstapaperData& d = instapaper_;
  using Note = InstapaperData::Note;
  const bool kept = instapaperAccount_ && instapaperAccount_->isSet();
  if (!instapaperAccount_) return "There is nowhere to keep a token on this device.";
  switch (d.note) {
    case Note::None:
      break;
    case Note::Saved:
      return "Token saved.";
    case Note::Cleared:
      return "Token cleared.";
    case Note::FileTaken:
      return "Token taken from the card, and its file removed.";
    case Note::FileTakenNotRemoved:
      return "Token taken, but its file stays on the card. Remove it on a computer.";
    case Note::FileProblem: {
      std::string why;
      switch (static_cast<web::FileResult>(d.file)) {
        case web::FileResult::Empty:
          why = "it is empty.";
          break;
        case web::FileResult::TooLong:
        case web::FileResult::TooLarge:
          why = "it is too long to be a token.";
          break;
        case web::FileResult::BadCharacter:
          why = "it holds spaces or characters a token does not.";
          break;
        case web::FileResult::Unreadable:
          why = "it could not be read.";
          break;
        default:
          why = "the token could not be kept.";
          break;
      }
      return "The card's token file was not used: " + why;
    }
    case Note::TypedProblem:
      switch (static_cast<web::TokenResult>(d.typed)) {
        case web::TokenResult::TooLong:
          return "Not saved: that is too long to be a token.";
        case web::TokenResult::BadCharacter:
          return "Not saved: a token has no spaces.";
        default:
          return "Not saved: the token could not be kept.";
      }
    case Note::Checking:
      return "Checking with Instapaper…";
    case Note::Checked:
      switch (static_cast<web::Check>(d.check)) {
        case web::Check::Accepted:
          return d.username.empty() ? std::string("Instapaper accepts the token.")
                                    : "Instapaper accepts the token: " + d.username + ".";
        case web::Check::NotAccepted:
          return "Instapaper did not accept the token. Set a new one.";
        case web::Check::Refused:
          return "Instapaper refused PxOS: the app is not approved, or is suspended.";
        case web::Check::RateLimited:
          return "Instapaper asked PxOS to wait. Try again later.";
        case web::Check::Unreadable:
          return "Instapaper's answer could not be read.";
        case web::Check::Failed: {
          // In the Browser's words (its alerts), but for Instapaper.
          if (d.failure.reason == "status")
            return "Instapaper answered with error " + std::to_string(d.failure.status) + ". Try again later.";
          if (d.failure.reason == "dns") return "Instapaper not found. Check that the Wi-Fi network reaches the internet.";
          std::string headline, body;
          fetchFailureWords(d.failure, "Instapaper", headline, body);
          return headline + ". " + body;
        }
      }
      break;
  }
  return kept ? std::string("A token is kept. Check asks Instapaper whether it takes it.")
              : std::string("No token. Set one here, or save it on the card as ") + kFileOnComputer + ".";
}

// --- The card's file ---------------------------------------------------------------

void App::instapaperLookAtCard(const char* why) {
  if (!instapaperAccount_ || !instapaperFile_) return;
  const web::FileResult r = instapaperAccount_->takeFile(*instapaperFile_);
  if (r == web::FileResult::None) return;
  log("ui: instapaper token file result=%s why=%s", web::fileResultWord(r), why);
  InstapaperData& d = instapaper_;
  d.file = static_cast<uint8_t>(r);
  d.note = r == web::FileResult::Taken             ? InstapaperData::Note::FileTaken
           : r == web::FileResult::TakenNotRemoved ? InstapaperData::Note::FileTakenNotRemoved
                                                   : InstapaperData::Note::FileProblem;
  d.username.clear();
}

// --- The check ----------------------------------------------------------------------

Refresh App::instapaperCheck(const char* why) {
  InstapaperData& d = instapaper_;
  if (!instapaperAccount_ || !instapaperAccount_->isSet()) return Refresh::None;
  if (d.checkWanted) {
    log("ui: instapaper check refused reason=busy why=%s", why);
    return Refresh::None;
  }
  d.checkWanted = true;
  d.checkTaken = false;
  d.note = InstapaperData::Note::Checking;
  d.username.clear();
  log("ui: instapaper check asked why=%s", why);
  return Refresh::Fast;
}

bool App::takeInstapaperCheck() {
  InstapaperData& d = instapaper_;
  if (!d.checkWanted || d.checkTaken) return false;
  d.checkTaken = true;
  return true;
}

Refresh App::instapaperChecked(uint8_t check, const web::Account& account, const WebFetchEnd& failure) {
  InstapaperData& d = instapaper_;
  if (!d.checkWanted) return Refresh::None;
  d.checkWanted = d.checkTaken = false;
  d.note = InstapaperData::Note::Checked;
  d.check = check;
  d.username = static_cast<web::Check>(check) == web::Check::Accepted ? account.username : std::string();
  d.failure = failure;
  // The account's name is shown, never logged.
  log("ui: instapaper check ended result=%s reason=%s status=%d", web::checkWord(static_cast<web::Check>(check)),
      failure.reason.c_str(), failure.status);
  return overlay_ == Overlay::Instapaper && !asleep_ ? noteRefresh(Refresh::Fast) : Refresh::None;
}

// --- The dialog ---------------------------------------------------------------------

Refresh App::openInstapaper() {
  // A file left on the card since the boot (a card put in later) is taken
  // now, before the dialog says what is kept.
  instapaperLookAtCard("dialog");
  overlay_ = Overlay::Instapaper;
  log("ui: dialog open name=instapaper set=%d", instapaperAccount_ && instapaperAccount_->isSet() ? 1 : 0);
  return Refresh::Fast;
}

Rect App::instapaperRect() const {
  const Size a = area();
  const LineLayout l = layout();
  const int w = std::min(l.px(kDialogW), a.w - 16), h = l.dialogH(kDialogH, 16);
  const int x = (a.w - w) / 2;
  if (turned(orientation())) return {x, std::max(4, (a.h - h) / 2), w, h};
  return {x, std::max(4, dialogFoot() - h), w, h};
}

Rect App::instapaperButton(int i) const {
  const chrome::DialogBox d = {instapaperRect(), layout()};
  if (i == 3) return d.button(kDoneW, kDoneLabel, 0, 16, 16);
  int labels[3], sum = 0;
  for (int k = 0; k < 3; ++k) sum += labels[k] = Surface::textWidth(fonts::kStandard, kRowLabels[k]);
  const int gap = d.type.px(kRowGap), room = d.r.w - 2 * d.type.px(16) - 2 * gap - sum;
  const int pad = std::clamp(room / 6, d.type.buttonPad(), d.type.px(kRowPad));
  int x = d.x(16);
  for (int k = 0; k < i; ++k) x += labels[k] + 2 * pad + gap;
  return {x, d.y(kRowTop), labels[i] + 2 * pad, d.type.buttonH()};
}

Refresh App::tapInstapaper(int x, int y) {
  const bool kept = instapaperAccount_ && instapaperAccount_->isSet();
  if (instapaperButton(0).contains(x, y) && instapaperAccount_) return openInstapaperToken();
  if (kept && instapaperButton(1).contains(x, y)) return instapaperCheck("button");
  if (kept && instapaperButton(2).contains(x, y)) {
    instapaperAccount_->clear();
    // Instapaper's list leaves the Browser's picker with the token.
    if (browser_ && browser_->shown == BrowserList::Instapaper) browserChooseList(0);
    instapaper_.note = InstapaperData::Note::Cleared;
    instapaper_.username.clear();
    log("ui: instapaper token cleared");
    return Refresh::Fast;
  }
  if (instapaperButton(3).contains(x, y)) {
    log("ui: dialog ok name=instapaper");
    return closeOverlay("done");
  }
  return Refresh::None;  // modal
}

void App::drawInstapaper(Surface& s) const {
  const Rect r = instapaperRect();
  const chrome::DialogBox d = {r, layout()};
  chrome::dialogFrame(s, r, "Instapaper", d.type);
  const bool kept = instapaperAccount_ && instapaperAccount_->isSet();
  // Whether one is kept, never what it is.
  const int end = s.text(fonts::kBold, d.x(16), d.y(kTokenLineTop), "Token:", kBlack);
  s.text(fonts::kStandard, end + d.type.px(8), d.y(kTokenLineTop), kept ? "Set" : "None", kBlack);
  // Three lines kept for what it says, whatever it says, so nothing below moves.
  const std::vector<std::string> lines =
      wrapLines(fonts::kStandard, instapaperStatusText(), r.w - 2 * d.type.px(16), kStatusLines);
  for (size_t i = 0; i < lines.size(); ++i)
    s.text(fonts::kStandard, d.x(16), d.y(kStatusTop + static_cast<int>(i) * kStatusLineH), lines[i].c_str(), kBlack);
  // Check and Clear only with a token kept, in their places either way.
  for (int i = 0; i < 3; ++i) {
    if (i > 0 && !kept) continue;
    chrome::commandButton(s, instapaperButton(i), kRowLabels[i], false, d.type);
  }
  chrome::commandButton(s, instapaperButton(3), kDoneLabel[0], true, d.type);
}

// --- Instapaper Token -----------------------------------------------------------------

Refresh App::openInstapaperToken() {
  wipeInstapaperField();
  if (!kbOpen_) {
    setKeyboardOpen(true);
    webKbOpened_ = true;
  }
  kbLayout_ = lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  overlay_ = Overlay::InstapaperToken;
  log("ui: dialog open name=instapaper_token");
  return Refresh::Fast;
}

Rect App::instapaperTokenRect() const {
  const Size a = area();
  const LineLayout l = layout();
  const int w = std::min(l.px(kTokenW), a.w - 16), h = l.dialogH(kTokenH, 16);
  const int x = (a.w - w) / 2;
  if (turned(orientation())) return {x, std::max(4, (a.h - h) / 2), w, h};
  const int bottom = kbBelow() ? kbRuleY() - 8 : dialogFoot();
  return {x, std::max(4, bottom - h), w, h};
}

Rect App::instapaperTokenField() const {
  const chrome::DialogBox d = {instapaperTokenRect(), layout()};
  return {d.x(16), d.y(kTokenFieldTop), d.r.w - 2 * d.type.px(16), d.type.tapH(56)};
}

Rect App::instapaperTokenButton(int i) const {
  static constexpr int kW[2] = {124, 140};
  static const char* const kLabels[2] = {"Save", "Cancel"};
  return chrome::DialogBox{instapaperTokenRect(), layout()}.button(kW, kLabels, i, 16, 16);
}

Refresh App::tapInstapaperToken(int x, int y) {
  if (kbBelow() && y >= kbRuleY()) {
    const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY(), false);  // no Hide
    return k ? instapaperTokenKey(*k) : Refresh::None;
  }
  if (instapaperTokenButton(0).contains(x, y)) return instapaperTokenSave();
  if (instapaperTokenButton(1).contains(x, y)) {
    log("ui: dialog cancel name=instapaper_token");
    return closeInstapaperToken();
  }
  return Refresh::None;  // modal
}

Refresh App::instapaperTokenKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  std::string& text = instapaper_.field;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // the dialog's keyboard has none (App::kbHasHide())
      return modeKey(k);
    case KeyKind::Return:
      log("ui: kb key=return");
      return instapaperTokenSave();
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (text.empty()) return Refresh::None;
      dropLastCharacter(text);
      return Refresh::Fast;
    case KeyKind::Tab:
      return Refresh::None;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      // The token is never logged, a key at a time or whole.
      log("ui: kb key=*");
      if (text.size() >= web::kTokenMaxBytes) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(text.size()));
        return Refresh::None;
      }
      text.push_back(c);
      if (kbShift_ == keyboard::Shift::Once && k.kind == KeyKind::Char) kbShift_ = keyboard::Shift::Off;
      return Refresh::Fast;
    }
  }
  return Refresh::None;
}

Refresh App::instapaperTokenSave() {
  InstapaperData& d = instapaper_;
  // Nothing typed does nothing, as Wi-Fi's name.
  if (!instapaperAccount_ || d.field.empty()) return Refresh::None;
  const web::TokenResult r = instapaperAccount_->set(d.field);
  log("ui: dialog ok name=instapaper_token result=%s", web::tokenResultWord(r));
  d.username.clear();
  if (r == web::TokenResult::Saved) {
    d.note = InstapaperData::Note::Saved;
  } else {
    d.note = InstapaperData::Note::TypedProblem;
    d.typed = static_cast<uint8_t>(r);
  }
  const Refresh closed = closeInstapaperToken();
  // A token saved is checked at once: the dialog says whether it works.
  return r == web::TokenResult::Saved ? moreRefresh(closed, instapaperCheck("saved")) : closed;
}

void App::wipeInstapaperField() {
  std::string& f = instapaper_.field;
  std::fill(f.begin(), f.end(), '\0');
  f.clear();
}

Refresh App::closeInstapaperToken() {
  wipeInstapaperField();
  if (webKbOpened_) {
    webKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::Instapaper;
  return closeRefresh();
}

void App::drawInstapaperToken(Surface& s) const {
  const Rect r = instapaperTokenRect();
  const chrome::DialogBox d = {r, layout()};
  chrome::dialogFrame(s, r, "Instapaper Token", d.type);
  s.text(fonts::kStandard, d.x(16), d.y(kTokenLabelTop), "The account's access token:", kBlack);
  const Rect f = instapaperTokenField();
  s.strokeRoundRect(f.x, f.y, f.w, f.h, Corners::all(6), 3, s.gray() ? kDark : kBlack);
  // Shown as typed, as Wi-Fi's password is: typed blind on glass, it would
  // be typed wrong. Once saved it is never shown again.
  const std::string shown = tail(fonts::kStandard, instapaper_.field, f.w - 40);
  const int top = f.y + (f.h - fonts::kStandard.lineHeight) / 2;
  const int end = s.text(fonts::kStandard, f.x + 16, top, shown.c_str(), kBlack);
  s.fill({end + 2, top + 2, 2, fonts::kStandard.lineHeight - 4}, kBlack);
  chrome::commandButton(s, instapaperTokenButton(0), "Save", true, d.type);
  chrome::commandButton(s, instapaperTokenButton(1), "Cancel", false, d.type);
}

}  // namespace ui
