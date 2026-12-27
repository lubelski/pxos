// Browser > Options > Instapaper… (app_instapaper.cpp, docs/instapaper.md):
// a token left on the card taken at boot and its file removed, a check
// asked of main.cpp and each way it ends said in plain words, the token
// typed and saved through the one way in, then checked at once, Clear, and
// files and typing that are not a token. The token is the placeholder
// "test-token-not-real", and kOwnersWords fails any log line holding it
// or the account's name. Included by test_ui.cpp, after
// test_ui_browser.h, whose helpers it uses. No network: each check's end
// is given as main.cpp would give it.
#pragma once

#include "../../src/web/instapaper.h"

namespace {

constexpr const char* kPlaceholderToken = "test-token-not-real";

struct UiTokenStore : web::TokenStore {
  std::string kept;
  bool load(std::string& t) override {
    t = kept;
    return !kept.empty();
  }
  bool save(std::string_view t) override {
    kept.assign(t.data(), t.size());
    return true;
  }
  void clear() override { kept.clear(); }
};

struct UiTokenFile : web::TokenFile {
  bool there = false;
  bool stuck = false;  // remove() fails, as on a write-protected card
  std::string text;
  Read read(std::string& out, size_t max) override {
    if (!there) return Read::Missing;
    if (text.size() > max) return Read::TooLarge;
    out = text;
    return Read::Ok;
  }
  bool remove() override {
    if (stuck) return false;
    there = false;
    text.clear();
    return true;
  }
};

// Types `text` into the dialog open, letters and '-' (from 123, and back).
template <class Rig>
void typeToken(Rig& r, const char* text) {
  for (const char* c = text; *c; ++c) {
    if (*c == '-') {
      r.press(kLayoutKey);
      r.press(keyOf('-'));
      r.press(kLayoutKey);
    } else {
      r.press(keyOf(*c));
    }
  }
}

// Browser > Options (on its lists) > Instapaper…, the fourth item.
template <class Rig>
void openInstapaperDialog(Rig& r) {
  browserMenuTap(r);
  CHECK(over(r, "menu"));
  CHECK(tapMenu(r, 3) != Refresh::None);  // fast, or full on every fifth close
  CHECK(over(r, "instapaper"));
}

// The check main.cpp would run: taken once, then ended as given.
template <class Rig>
Refresh endCheck(Rig& r, web::Check c, const char* username = "", const char* reason = "none", int status = 200) {
  CHECK(r.app.takeInstapaperCheck());
  CHECK(!r.app.takeInstapaperCheck());
  web::Account a;
  a.username = username;
  WebFetchEnd e;
  e.ok = c == web::Check::Accepted;
  e.reason = reason;
  e.status = status;
  e.network = "Example Wi-Fi";
  return r.app.instapaperChecked(static_cast<uint8_t>(c), a, e);
}

// What the dialog says holds the words, and fits its three lines whole
// (432 px across, inside the Classic dialog's margins).
bool statusSays(const App& app, const char* words) {
  const std::string text = app.instapaperStatusText();
  const bool fits = wrapLines(fonts::kStandard, text, 432, 4).size() <= 3;
  if (!fits) std::fprintf(stderr, "  does not fit three lines: %s\n", text.c_str());
  return fits && text.find(words) != std::string::npos;
}

}  // namespace

void test_instapaper() {
  WebCard wc;
  MemoRig r;
  r.app.setBooks(&wc.books);
  r.app.setWebPages(&wc.pages);
  setBrowserPref(r, 0, 1);  // Classic, whatever the default font
  UiTokenStore store;
  UiTokenFile file;
  web::InstapaperAccount account(store);
  account.load();
  r.app.setInstapaper(&account, &file);

  // At boot: a token left on the card from a computer, a line end after
  // it as an editor saves it. Kept, and the file removed.
  file.there = true;
  file.text = std::string(kPlaceholderToken) + "\n";
  logLines.clear();
  r.app.instapaperLookAtCard("boot");
  CHECK(logged("ui: instapaper token file result=taken why=boot"));
  CHECK(store.kept == kPlaceholderToken && !file.there && account.isSet());

  CHECK(r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser)) == Refresh::Fast);
  r.after();
  // The lists' Options menu: Go to…, Font…, Preferences…, Instapaper…, About.
  browserMenuTap(r);
  renderBoth(r.app, r.t, "browser-options-menu");
  r.menuTap();
  openInstapaperDialog(r);
  CHECK(logged("ui: dialog open name=instapaper set=1"));
  CHECK(statusSays(r.app, "Token taken from the card, and its file removed."));
  renderBoth(r.app, r.t, "browser-instapaper-taken");

  // Check: "Checking…", then the account. Its name is shown, never logged.
  logLines.clear();
  CHECK(tapButton(r, 1) == Refresh::Fast);
  CHECK(logged("ui: instapaper check asked why=button"));
  CHECK(statusSays(r.app, "Checking with Instapaper…"));
  renderBoth(r.app, r.t, "browser-instapaper-checking");
  CHECK(tapButton(r, 1) == Refresh::None);  // one at a time
  CHECK(endCheck(r, web::Check::Accepted, "reader@example.test") == Refresh::Fast);
  CHECK(logged("ui: instapaper check ended result=accepted reason=none status=200"));
  CHECK(statusSays(r.app, "Instapaper accepts the token: reader@example.test."));
  renderBoth(r.app, r.t, "browser-instapaper-accepted");

  // Set Token…: the token typed, shown as typed, with the keyboard below.
  CHECK(tapButton(r, 0) == Refresh::Fast);
  CHECK(over(r, "instapaper_token") && logged("ui: dialog open name=instapaper_token"));
  CHECK(r.where().find(" kb=letters") != std::string::npos);
  store.kept = "earlier-placeholder";
  logLines.clear();
  typeToken(r, kPlaceholderToken);
  CHECK(logged("ui: kb key=*"));
  renderBoth(r.app, r.t, "browser-instapaper-token");
  // Save: kept through the one way in, the keyboard gone, checked at once.
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(store.kept == kPlaceholderToken);
  CHECK(logged("ui: dialog ok name=instapaper_token result=saved"));
  CHECK(logged("ui: instapaper check asked why=saved"));
  CHECK(over(r, "instapaper") && r.where().find(" kb=") == std::string::npos);
  CHECK(endCheck(r, web::Check::NotAccepted, "", "status", 401) == Refresh::Fast);
  CHECK(statusSays(r.app, "Instapaper did not accept the token. Set a new one."));
  renderBoth(r.app, r.t, "browser-instapaper-not-accepted");

  // Each other way a check ends.
  struct Ending {
    web::Check check;
    const char* reason;
    int status;
    const char* says;
  };
  const Ending endings[] = {
      {web::Check::Refused, "status", 403, "Instapaper refused PxOS"},
      {web::Check::RateLimited, "status", 429, "Instapaper asked PxOS to wait."},
      {web::Check::Unreadable, "none", 200, "Instapaper's answer could not be read."},
      {web::Check::Failed, "wifi_off", 0, "Wi-Fi is off. Turn it on in Preferences > Wi-Fi."},
      {web::Check::Failed, "no_network", 0, "No Wi-Fi network."},
      {web::Check::Failed, "dns", 0, "Instapaper not found."},
      {web::Check::Failed, "timeout", 0, "No answer. Instapaper stopped answering."},
      {web::Check::Failed, "status", 500, "Instapaper answered with error 500. Try again later."},
  };
  for (const Ending& e : endings) {
    CHECK(tapButton(r, 1) == Refresh::Fast);
    endCheck(r, e.check, "", e.reason, e.status);
    CHECK(statusSays(r.app, e.says));
    if (!statusSays(r.app, e.says)) std::fprintf(stderr, "  says: %s\n", r.app.instapaperStatusText().c_str());
  }
  renderBoth(r.app, r.t, "browser-instapaper-failed");

  // Typed with a space: not saved, the token kept as it was.
  tapButton(r, 0);
  typeToken(r, "two");
  r.press(kSpace);
  typeToken(r, "words");
  logLines.clear();
  tapButton(r, 0);
  CHECK(logged("ui: dialog ok name=instapaper_token result=bad_character") && !logged("instapaper check asked"));
  CHECK(store.kept == kPlaceholderToken && statusSays(r.app, "Not saved: a token has no spaces."));
  // Nothing typed: Save does nothing. Cancel goes back, the keyboard with it.
  tapButton(r, 0);
  CHECK(tapButton(r, 0) == Refresh::None && over(r, "instapaper_token"));
  typeToken(r, "abc");
  CHECK(tapButton(r, 1) != Refresh::None && over(r, "instapaper") && r.where().find(" kb=") == std::string::npos);
  CHECK(logged("ui: dialog cancel name=instapaper_token") && store.kept == kPlaceholderToken);

  // Clear: none kept; Check and Clear go, Set Token… and Done stay put.
  const Rect setAt = r.app.overlayButtonAt(0), doneAt = r.app.overlayButtonAt(3);
  CHECK(tapButton(r, 2) == Refresh::Fast);
  CHECK(logged("ui: instapaper token cleared") && store.kept.empty() && !account.isSet());
  CHECK(statusSays(r.app, "Token cleared."));
  renderBoth(r.app, r.t, "browser-instapaper-cleared");
  auto sameRect = [](const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
  CHECK(sameRect(r.app.overlayButtonAt(0), setAt) && sameRect(r.app.overlayButtonAt(3), doneAt));
  CHECK(tapButton(r, 1) == Refresh::None && tapButton(r, 2) == Refresh::None);  // not there
  // Done closes it; open again with nothing kept: how to set one.
  CHECK(tapButton(r, 3) != Refresh::None && over(r, "none"));
  openInstapaperDialog(r);
  CHECK(logged("ui: dialog open name=instapaper set=0"));
  renderBoth(r.app, r.t, "browser-instapaper-none");
  tapButton(r, 3);

  // A file that is not a token, found when the dialog opens: left on the
  // card, nothing kept, and said.
  file.there = true;
  file.text = "two words\n";
  logLines.clear();
  openInstapaperDialog(r);
  CHECK(logged("ui: instapaper token file result=bad_character why=dialog"));
  CHECK(file.there && store.kept.empty() && statusSays(r.app, "The card's token file was not used"));
  renderBoth(r.app, r.t, "browser-instapaper-file-refused");
  tapButton(r, 3);
  file.text = "";
  openInstapaperDialog(r);
  CHECK(statusSays(r.app, "it is empty."));
  tapButton(r, 3);
  // A token whose file will not go: kept, and the file named to remove.
  file.text = kPlaceholderToken;
  file.stuck = true;
  openInstapaperDialog(r);
  CHECK(store.kept == kPlaceholderToken && file.there);
  CHECK(statusSays(r.app, "Token taken, but its file stays on the card. Remove it on a computer."));
  renderBoth(r.app, r.t, "browser-instapaper-file-stuck");
  tapButton(r, 3);
  file.stuck = false;
  file.there = false;

  // Home with the token half typed: the dialogs and the keyboard go.
  openInstapaperDialog(r);
  tapButton(r, 0);
  typeToken(r, "half");
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher") && r.where().find(" kb=") == std::string::npos);
}
