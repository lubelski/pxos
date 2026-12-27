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

#include <cstring>

#include "../../src/web/instapaper.h"
#include "instapaper_answers.h"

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

// --- Instapaper's list in the Browser, and its articles -----------------------------

namespace {

// Instapaper's list fetch, taken as main.cpp takes it, ended with `json`
// read as main.cpp reads it (null: the answer did not come).
template <class Rig>
Refresh endInstapaperList(Rig& r, const char* json, const char* reason = "none", int status = 200) {
  std::string url;
  InstapaperAsk ask;
  CHECK(!r.app.takeWebFetch(url));  // never a page's
  CHECK(r.app.takeInstapaperFetch(ask) && !ask.article);
  CHECK(!r.app.takeInstapaperFetch(ask));
  CHECK(r.app.webFetchStep(WebStep::Loading, "Example Wi-Fi") == (r.app.browserShown() ? Refresh::Fast : Refresh::None));
  WebFetchEnd e;
  e.ok = json != nullptr;
  e.reason = reason;
  e.status = status;
  web::BookmarkPage page;
  const bool read = json && web::parseBookmarks(json, page, web::kInstapaperListLimit);
  return r.app.instapaperListEnded(e, read ? &page : nullptr, r.t += 1000);
}

// An article written to the card as the fetch's worker writes it.
void addArticle(WebCard& wc, int64_t id, const char* parse, const std::string& url) {
  net::WebBody body;
  CHECK(body.append(reinterpret_cast<const uint8_t*>(parse), std::strlen(parse), 1 << 22) ==
        net::WebBody::Append::Ok);
  size_t start = 0, len = 0;
  std::string title;
  CHECK(std::strcmp(web::instapaperArticlePage(body, start, len, title), "none") == 0);
  wc.addPage(web::instapaperPageName(id), reinterpret_cast<const char*>(body.data()) + start, len, url);
}

// An article's fetch, taken as main.cpp takes it, ended: its page on the
// card, or the failure given.
template <class Rig>
Refresh endInstapaperArticle(Rig& r, WebCard& wc, int64_t id, const char* parse, const char* reason = "none",
                             int status = 200) {
  InstapaperAsk ask;
  CHECK(r.app.takeInstapaperFetch(ask) && ask.article && ask.id == id);
  WebFetchEnd e;
  e.ok = parse != nullptr;
  e.reason = reason;
  e.status = status;
  if (parse) {
    addArticle(wc, id, parse, ask.pageUrl);
    e.name = web::instapaperPageName(id);
  }
  return r.app.webFetchEnded(e, r.t += 1000);
}

int popupCount(const App& app) { return app.popupItemCount(); }

}  // namespace

void test_instapaper_list() {
  namespace ia = instapaper_answers;
  WebCard wc;
  MemoRig r;
  r.app.setBooks(&wc.books);
  r.app.setWebPages(&wc.pages);
  setBrowserPref(r, 0, 1);  // Classic
  UiTokenStore store;
  UiTokenFile file;
  web::InstapaperAccount account(store);
  account.load();
  r.app.setInstapaper(&account, &file);
  CHECK(r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser)) == Refresh::Fast);
  r.after();

  // No token: the picker has the three lists.
  {
    const Point p = r.app.tapPoint({r.app.screenAreaRect().w - 40, 20, 1, 1});
    r.tap(p.x, p.y);
    CHECK(over(r, "popup") && popupCount(r.app) == 3);
    r.key(Key::BottomButton);
    r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    r.after();
  }
  // With one, Instapaper's is fourth. The first time, with no list on the
  // card, it fetches by itself.
  store.kept = kPlaceholderToken;
  account.load();
  logLines.clear();
  chooseBrowserList(r, 3, "browser-list-picker-instapaper");
  CHECK(r.at("screen=browser:instapaper"));
  CHECK(logged("ui: browser fetch host=www.instapaper.com why=first"));
  CHECK(r.app.browserStatusText() == "Loading from Instapaper…");
  CHECK(r.app.lowerLeftButtonAt(1).h > 0);  // Refresh, beside Go to…
  renderBoth(r.app, r.t, "browser-instapaper-loading");
  CHECK(endInstapaperList(r, ia::kBookmarks) == Refresh::Fast);
  CHECK(logged("ui: browser instapaper list entries=3 total=3 left=0"));
  CHECK(logged("ui: browser list write instapaper entries=3 ok=1"));
  // Newest first, kept on the card for Wi-Fi off.
  const std::vector<web::ListEntry> kept = cardList(wc, web::kInstapaperList);
  CHECK(kept.size() == 3 && kept[0].name == "instapaper_1001.html" && kept[2].name == "instapaper_1003.html");
  CHECK(kept[0].url == "https://pages.example.test/lamps");
  renderBoth(r.app, r.t, "browser-instapaper-list");
  // Picked again: the copy at once, no fetch.
  chooseBrowserList(r, 0);
  logLines.clear();
  chooseBrowserList(r, 3);
  InstapaperAsk ask;
  CHECK(!r.app.takeInstapaperFetch(ask) && !logged("ui: browser fetch host="));
  // Go to… stays where it is on every list.
  {
    const Rect onInstapaper = r.app.lowerLeftButtonAt(0);
    chooseBrowserList(r, 0);
    const Rect onRecent = r.app.lowerLeftButtonAt(0);
    CHECK(onInstapaper.x == onRecent.x && onInstapaper.y == onRecent.y && onInstapaper.w == onRecent.w);
    CHECK(r.app.lowerLeftButtonAt(1).h == 0);
    chooseBrowserList(r, 3);
  }

  // Refresh fetches it again. Its failures, in Instapaper's words.
  struct Failure {
    const char* reason;
    int status;
    const char* headline;
  };
  const Failure kFailures[] = {{"status", 401, "Token not accepted"},
                              {"status", 403, "Instapaper refused PxOS"},
                              {"status", 429, "Instapaper is busy"},
                              {"status", 503, "Instapaper is not answering"},
                              {"wifi_off", 0, "Wi-Fi is off"},
                              {"dns", 0, "Instapaper not found"},
                              {"no_token", 0, "No Instapaper token"},
                              {"none", 200, "Not read"}};
  for (const Failure& f : kFailures) {
    logLines.clear();
    CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
    CHECK(logged("ui: browser fetch host=www.instapaper.com why=refresh"));
    endInstapaperList(r, std::strcmp(f.reason, "none") == 0 ? "<html>" : nullptr, f.reason, f.status);
    CHECK(over(r, "alert") && r.app.alertHeadline() == f.headline);
    if (r.app.alertHeadline() != f.headline) std::fprintf(stderr, "  headline: %s\n", r.app.alertHeadline().c_str());
    if (f.status == 401) renderBoth(r.app, r.t, "browser-instapaper-not-accepted-alert");
    tapButton(r, 0);
  }
  CHECK(cardList(wc, web::kInstapaperList).size() == 3);  // the list kept as it was

  // An article: fetched from Instapaper, its page on the card, opened, and
  // in Recent under its own address.
  logLines.clear();
  CHECK(tapBrowserRow(r, 0) == Refresh::Fast);
  CHECK(logged("ui: browser row list=instapaper row=1") && logged("ui: browser fetch host=www.instapaper.com why=row"));
  CHECK(endInstapaperArticle(r, wc, 1001, ia::kParse1001) == Refresh::Fast);
  CHECK(r.at("screen=browser:page") && r.app.webPageTitle() == "The lamp keeper's year");
  CHECK(logged("ui: browser open name=instapaper_1001.html place=0 back=0 why=fetch"));
  renderBoth(r.app, r.t, "browser-instapaper-article");
  const std::vector<web::ListEntry> recent = cardList(wc, web::kRecentList);
  CHECK(!recent.empty() && recent[0].name == "instapaper_1001.html" &&
        recent[0].url == "https://pages.example.test/lamps");
  // Its link is read against its own address.
  {
    const std::vector<App::WebLinkShown> links = r.app.webLinksShown();
    CHECK(!links.empty() && links[0].url == "https://pages.example.test/links");
  }
  // Reload: from Instapaper again.
  logLines.clear();
  browserMenu(r, 2);
  CHECK(logged("ui: browser fetch host=www.instapaper.com why=reload"));
  CHECK(endInstapaperArticle(r, wc, 1001, ia::kParse1001) == Refresh::Fast);
  CHECK(r.at("screen=browser:page"));
  // Back to the list: the same row opens the copy, no fetch.
  r.tap(20, 20);
  CHECK(r.at("screen=browser:instapaper"));
  logLines.clear();
  CHECK(tapBrowserRow(r, 0) == Refresh::Fast && r.at("screen=browser:page"));
  CHECK(!r.app.takeInstapaperFetch(ask) && logged("why=list"));
  r.tap(20, 20);

  // No text from Instapaper (400): its own page offered instead.
  logLines.clear();
  CHECK(tapBrowserRow(r, 1) == Refresh::Fast);
  CHECK(endInstapaperArticle(r, wc, 1002, nullptr, "status", 400) == Refresh::Fast);
  CHECK(over(r, "instapaper_unavailable"));
  CHECK(logged("ui: dialog open name=instapaper_unavailable host=pages.example.test"));
  renderBoth(r.app, r.t, "browser-instapaper-unavailable");
  // Cancel: nothing; then Open Page: the page itself, fetched as any page.
  tapButton(r, 1);
  CHECK(over(r, "none") && logged("ui: dialog cancel name=instapaper_unavailable"));
  tapBrowserRow(r, 1);
  endInstapaperArticle(r, wc, 1002, nullptr, "status", 400);
  CHECK(tapButton(r, 0) != Refresh::None && logged("ui: dialog ok name=instapaper_unavailable"));
  CHECK(logged("ui: browser fetch host=pages.example.test why=instapaper_page"));
  CHECK(endFetch(r, wc, kLampsPage, web_pages::kLamps, web_pages::kLampsBytes,
                 "https://pages.example.test/item?id=101") == Refresh::Fast);
  CHECK(r.at("screen=browser:page"));
  r.tap(20, 20);
  // Any other failure: an alert.
  tapBrowserRow(r, 2);
  endInstapaperArticle(r, wc, 1003, nullptr, "status", 401);
  CHECK(over(r, "alert") && r.app.alertHeadline() == "Token not accepted");
  tapButton(r, 0);
  // Cancelled: nothing said.
  tapBrowserRow(r, 2);
  endInstapaperArticle(r, wc, 1003, nullptr, "cancelled", 0);
  CHECK(over(r, "none"));

  // The token cleared: the list leaves the picker, the Browser on Recent.
  browserMenuTap(r);
  tapMenu(r, 3);
  CHECK(over(r, "instapaper"));
  tapButton(r, 2);  // Clear
  tapButton(r, 3);  // Done
  CHECK(r.at("screen=browser:recent"));
  {
    const Point p = r.app.tapPoint({r.app.screenAreaRect().w - 40, 20, 1, 1});
    r.tap(p.x, p.y);
    CHECK(popupCount(r.app) == 3);
    r.key(Key::BottomButton);
  }
}

// What is kept on the card: an article read from Instapaper stays while
// Instapaper's list holds it, even past Recent's end, and goes when it
// leaves the list unless Recent or Saved still holds it.
void test_instapaper_keeping() {
  namespace ia = instapaper_answers;
  WebCard wc;
  // The card as a session left it: Instapaper's list of three, the copies
  // of 1001 and 1003, and Recent full, 1003 its oldest.
  {
    web::BookmarkPage page;
    CHECK(web::parseBookmarks(ia::kBookmarks, page));
    std::vector<web::ListEntry> list;
    web::instapaperEntries(page, 50, list);
    wc.card.folders.insert("/pxos/web");
    const std::string text = web::listText(list);
    wc.card.files["/pxos/web/instapaper.list"] = std::vector<uint8_t>(text.begin(), text.end());
    addArticle(wc, 1001, ia::kParse1001, "https://pages.example.test/lamps");
    addArticle(wc, 1003, ia::kParse1003, "https://pages.example.test/article");
    std::vector<web::ListEntry> recent;
    for (int i = 0; i < 49; ++i) {
      web::ListEntry e;
      e.name = "pages.example.test-p" + std::to_string(i) + ".html";
      e.url = "https://pages.example.test/p" + std::to_string(i);
      recent.push_back(e);
    }
    web::ListEntry last;
    last.name = "instapaper_1003.html";
    last.url = "https://pages.example.test/article";
    recent.push_back(last);
    const std::string r = web::listText(recent);
    wc.card.files["/pxos/web/recent.list"] = std::vector<uint8_t>(r.begin(), r.end());
  }
  MemoRig r;
  r.app.setBooks(&wc.books);
  r.app.setWebPages(&wc.pages);
  setBrowserPref(r, 0, 1);
  UiTokenStore store;
  store.kept = kPlaceholderToken;
  UiTokenFile file;
  web::InstapaperAccount account(store);
  account.load();
  r.app.setInstapaper(&account, &file);
  r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
  r.after();
  logLines.clear();
  chooseBrowserList(r, 3);
  InstapaperAsk ask;
  CHECK(!r.app.takeInstapaperFetch(ask));  // the card's copy: no fetch
  // 1001's copy opens with no Wi-Fi; Recent's oldest, 1003, falls out but
  // stays on the card: Instapaper's list holds it.
  CHECK(tapBrowserRow(r, 0) == Refresh::Fast && r.at("screen=browser:page"));
  CHECK(!r.app.takeInstapaperFetch(ask));
  CHECK(wc.card.files.count("/pxos/web/instapaper_1003.html") == 1);
  CHECK(!logged("ui: browser page removed name=instapaper_1003.html"));
  r.tap(20, 20);
  // Refreshed: 1001 has left the list but Recent holds it, so it stays;
  // 1003 is still listed; 1004 is new, with no copy yet.
  logLines.clear();
  tapLowerLeft(r, 1);
  CHECK(endInstapaperList(r, ia::kBookmarksLater) == Refresh::Fast);
  CHECK(logged("ui: browser instapaper list entries=3 total=3 left=1"));
  CHECK(wc.card.files.count("/pxos/web/instapaper_1001.html") == 1);
  CHECK(cardList(wc, web::kInstapaperList)[0].name == "instapaper_1004.html");
  // The next refresh drops 1003 from the list too: listed nowhere else, its
  // copy goes, sidecar and all.
  static const char kOnlyNew[] =
      "{\"bookmarks\": [{\"id\": 1004, \"url\": \"https://pages.example.test/story\", \"title\": \"Saved since\", "
      "\"time\": 1755000500}], \"total\": 1}";
  logLines.clear();
  tapLowerLeft(r, 1);
  CHECK(endInstapaperList(r, kOnlyNew) == Refresh::Fast);
  CHECK(logged("ui: browser page removed name=instapaper_1003.html ok=1"));
  CHECK(wc.card.files.count("/pxos/web/instapaper_1003.html") == 0 &&
        wc.card.files.count("/pxos/web/instapaper_1003.html.meta") == 0);
  CHECK(wc.card.files.count("/pxos/web/instapaper_1001.html") == 1);  // Recent's
  renderBoth(r.app, r.t, "browser-instapaper-list-refreshed");
  // The list empty: says so, and how to fill it.
  logLines.clear();
  tapLowerLeft(r, 1);
  endInstapaperList(r, "{\"bookmarks\": [], \"total\": 0}");
  CHECK(logged("ui: browser instapaper list entries=0 total=0 left=1"));
  renderBoth(r.app, r.t, "browser-instapaper-empty");
}

// The Instapaper dialog's row in each of the four fonts (the Browser's
// Font…): Set Token…, Check and Clear each with the same room either side
// of its label, at least 8 px at Classic's line, inside the dialog.
void test_instapaper_buttons() {
  for (int f = 0; f < kFontFamilyCount; ++f) {
    MemoRig r;
    WebCard wc;
    r.app.setWebPages(&wc.pages);
    setBrowserPref(r, 0, static_cast<uint32_t>(f + 1));
    UiTokenStore store;
    store.kept = kPlaceholderToken;
    UiTokenFile file;
    web::InstapaperAccount account(store);
    account.load();
    r.app.setInstapaper(&account, &file);
    r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    r.after();
    openInstapaperDialog(r);
    const FontFamily family = static_cast<FontFamily>(f);
    const LineLayout l = fonts::lineLayout(family);
    const Font& standard = *fonts::family(family).standard;
    const int areaW = r.app.screenAreaRect().w, w = std::min(l.px(464), areaW - 16);
    const int innerRight = (areaW - w) / 2 + w - l.px(16);
    static const char* const kLabels[3] = {"Set Token…", "Check", "Clear"};
    int pads[3];
    for (int i = 0; i < 3; ++i) pads[i] = r.app.overlayButtonAt(i).w - Surface::textWidth(standard, kLabels[i]);
    CHECK(pads[0] == pads[1] && pads[1] == pads[2]);
    CHECK(pads[0] >= 2 * l.px(8));
    CHECK(r.app.overlayButtonAt(2).right() <= innerRight);
    if (pads[0] < 2 * l.px(8) || r.app.overlayButtonAt(2).right() > innerRight)
      std::fprintf(stderr, "  %s: pad %d, right %d of %d\n", fontFamilyName(family), pads[0],
                   r.app.overlayButtonAt(2).right(), innerRight);
    renderBoth(r.app, r.t, (std::string("browser-instapaper-buttons-") + fontFamilyName(family)).c_str());
  }
}
