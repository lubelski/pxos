// The Browser (app_browser.cpp, docs/browser.md): its lists, Go to…, a
// fetch as main.cpp runs it (asked for, its steps, its end), its failures
// said in plain words, Save Page and Add Bookmark, Back, and a page's place
// kept. Included by test_ui.cpp, after test_ui_web.h, whose WebCard it
// uses. No network: each fetch's end is given as main.cpp would give it.
#pragma once

#include "../../src/web/web_lists.h"

namespace {

// The card's list `file` (/pxos/web/), as entries; empty when not there.
std::vector<web::ListEntry> cardList(const WebCard& wc, const char* file) {
  std::vector<web::ListEntry> out;
  const auto it = wc.card.files.find(std::string("/pxos/web/") + file);
  if (it == wc.card.files.end()) return out;
  const std::string text(it->second.begin(), it->second.end());
  CHECK(web::parseList(text, out));
  return out;
}

// The title row's list picker, at its right.
template <class Rig>
void chooseBrowserList(Rig& r, int list, const char* render = nullptr) {
  const Point p = r.app.tapPoint({r.app.screenAreaRect().w - 40, 20, 1, 1});
  CHECK(r.tap(p.x, p.y) == Refresh::Fast && over(r, "popup"));
  if (render) renderBoth(r.app, r.t, render);
  const Point q = r.app.tapPoint(r.app.popupItemRect(list));
  r.tap(q.x, q.y);
  CHECK(over(r, "none"));
}

// A row of the list shown, from the top, in Classic (the font
// test_browser() sets).
template <class Rig>
Refresh tapBrowserRow(Rig& r, int row) {
  const LineLayout l = fonts::lineLayout(FontFamily::Classic);
  return r.tap(200, l.listTop() + row * l.rowH() + l.rowH() / 2);
}

// The fetch the Browser asked for, ended as main.cpp ends it: the page
// put on the card under `name` first when it loaded.
template <class Rig>
Refresh endFetch(Rig& r, WebCard& wc, const char* name, const char* html, size_t len, const std::string& url) {
  std::string asked;
  CHECK(r.app.takeWebFetch(asked) && asked == url);
  // Its steps redraw the status line only while the Browser shows.
  const Refresh step = r.app.browserShown() ? Refresh::Fast : Refresh::None;
  CHECK(r.app.webFetchStep(WebStep::Joining, "Example Wi-Fi") == step);
  CHECK(r.app.webFetchStep(WebStep::Loading, "Example Wi-Fi") == step);
  wc.addPage(name, html, len, url);
  WebFetchEnd e;
  e.ok = true;
  e.name = name;
  return r.app.webFetchEnded(e, r.t += 1000);
}

// A flick on the page's middle, (dx, dy) long, quick.
template <class Rig>
Refresh browserFlick(Rig& r, int dx, int dy) {
  gApp = &r.app;
  const Refresh down = r.app.tap(240, 450, r.t += 1000);
  return moreRefresh(down, r.app.release(240 + dx, 450 + dy, 150, r.t += 150));
}

// A point on the page, in its left third or right of it, clear of every
// link shown by more than a fingertip; (-1, -1) when there is none.
template <class Rig>
Point clearOfLinks(Rig& r, bool left) {
  const std::vector<App::WebLinkShown> links = r.app.webLinksShown();
  const int x = left ? 30 : 420;
  for (int y = 80; y < 760; y += 4) {
    bool clear = true;
    for (const App::WebLinkShown& l : links)
      if (x >= l.box.x - 30 && x < l.box.right() + 30 && y >= l.box.y - 30 && y < l.box.bottom() + 30) clear = false;
    if (clear) return {x, y};
  }
  return {-1, -1};
}

// Taps the page's menu `menu` (Page 0, Options 1), item `item`.
// The title row opens the menus, right of Back.
template <class Rig>
void browserMenuTap(Rig& r) {
  r.tap(240, 20);
}
template <class Rig>
Refresh browserMenu(Rig& r, int item) {
  browserMenuTap(r);
  CHECK(over(r, "menu"));
  return tapMenu(r, item);
}

}  // namespace

void test_browser() {
  WebCard wc;
  MemoRig r;
  r.app.setBooks(&wc.books);
  r.app.setWebPages(&wc.pages);
  setBrowserPref(r, 0, 1);  // Classic, whatever the default font
  // In the launcher, first A to Z.
  CHECK(r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser)) == Refresh::Fast);
  CHECK(logged("ui: press app=Browser"));
  r.after();
  // No page yet: Recent says so, and how to begin.
  CHECK(r.at("screen=browser:recent page=1/1 overlay=none"));
  CHECK(logged("ui: browser list recent entries=0 there=0 ok=1"));
  renderBoth(r.app, r.t, "browser-recent-empty");
  // The lists, as the Reader's orders: Recent, Saved, Bookmarks.
  chooseBrowserList(r, 1, "browser-list-picker");
  CHECK(r.at("screen=browser:saved") && logged("ui: browser list shown=saved entries=0"));
  renderBoth(r.app, r.t, "browser-saved-empty");
  chooseBrowserList(r, 2);
  CHECK(r.at("screen=browser:bookmarks"));
  renderBoth(r.app, r.t, "browser-bookmarks-empty");
  chooseBrowserList(r, 0);
  // Rows past the list's end, and the scroll bar's edge, do nothing.
  CHECK(tapBrowserRow(r, 0) == Refresh::None);

  // Go to…: a dialog over the keyboard, an address typed. A bare host
  // gains https://.
  const Rect go = r.app.lowerLeftButtonAt(0);
  CHECK(go.h > 0);
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  CHECK(over(r, "web_address") && logged("ui: dialog open name=web_address"));
  CHECK(r.where().find(" kb=letters") != std::string::npos);
  r.type("pages.example.test");
  CHECK(logged("ui: kb key=*") && !logged("pages.example"));
  renderBoth(r.app, r.t, "browser-go-to");
  logLines.clear();
  CHECK(tapButton(r, 0) != Refresh::None);  // Go
  CHECK(logged("ui: dialog ok name=web_address valid=1"));
  CHECK(logged("ui: browser fetch host=pages.example.test why=address"));
  CHECK(over(r, "none") && r.where().find(" kb=") == std::string::npos);
  // Asked for, not yet begun: Loading, and Cancel. What stood there stays.
  renderBoth(r.app, r.t, "browser-loading");
  std::string asked;
  CHECK(r.app.takeWebFetch(asked) && asked == "https://pages.example.test/");
  CHECK(!r.app.takeWebFetch(asked));  // once
  CHECK(r.app.webFetchStep(WebStep::Joining, "Example Wi-Fi") == Refresh::Fast);
  CHECK(r.app.webFetchStep(WebStep::Joining, "Example Wi-Fi") == Refresh::None);
  CHECK(logged("ui: browser fetch step=joining"));
  renderBoth(r.app, r.t, "browser-joining");
  // The status line takes its own taps: only Cancel does anything.
  CHECK(r.tap(60, 780) == Refresh::None);
  // Ended: the page, opened, its Back in the title row; kept in Recent.
  wc.addPage(kLinksPage, web_pages::kLinks, web_pages::kLinksBytes, "https://pages.example.test/");
  WebFetchEnd ok;
  ok.ok = true;
  ok.name = kLinksPage;
  CHECK(r.app.webFetchEnded(ok, r.t += 1000) == Refresh::Fast);
  CHECK(r.at("screen=browser:page page=1/"));
  CHECK(logged("ui: browser fetch ended ok=1 reason=none status=0"));
  CHECK(logged("ui: browser open name=pages.example.test-links.html place=0 back=0 why=fetch"));
  CHECK(r.app.webPageTitle() == "Placeholder News \xE2\x80\x93 newest first");
  std::vector<web::ListEntry> recent = cardList(wc, web::kRecentList);
  CHECK(recent.size() == 1 && recent[0].name == kLinksPage && recent[0].url == "https://pages.example.test/" &&
        recent[0].title == "Placeholder News \xE2\x80\x93 newest first");
  renderBoth(r.app, r.t, "browser-page");
  // Its pages turn by flicks, up or left the next, down or right the one
  // before, and by the side buttons. (Taps follow links: test_browser_links.)
  const int pages = pageOf(r).second;
  CHECK(pages >= 2);
  CHECK(browserFlick(r, 0, -120) == Refresh::Fast && r.at("screen=browser:page page=2/"));
  CHECK(browserFlick(r, 0, 120) == Refresh::Fast && r.at("screen=browser:page page=1/"));
  CHECK(browserFlick(r, -120, 0) == Refresh::Fast && r.at("screen=browser:page page=2/"));
  CHECK(browserFlick(r, 120, 0) == Refresh::Fast && r.at("screen=browser:page page=1/"));
  CHECK(r.key(Key::RightButton) == Refresh::Fast && r.at("screen=browser:page page=2/"));

  // The Page menu: Save Page, Add Bookmark, Go to….
  browserMenuTap(r);
  CHECK(over(r, "menu"));
  renderBoth(r.app, r.t, "browser-page-menu");
  CHECK(tapMenu(r, 0) != Refresh::None);
  CHECK(logged("ui: browser saved name=pages.example.test-links.html saved=1"));
  std::vector<web::ListEntry> saved = cardList(wc, web::kSavedList);
  CHECK(saved.size() == 1 && saved[0].name == kLinksPage && saved[0].place > 0);
  browserMenu(r, 1);
  CHECK(logged("ui: browser bookmarked bookmarks=1"));
  std::vector<web::ListEntry> marks = cardList(wc, web::kBookmarksList);
  CHECK(marks.size() == 1 && marks[0].name.empty() && marks[0].url == "https://pages.example.test/");
  // Now Remove from Saved and Remove Bookmark.
  browserMenuTap(r);
  CHECK(r.app.menuItemRect(0).h > 0);
  renderBoth(r.app, r.t, "browser-page-menu-kept");
  r.menuTap();

  // Go to… from the page: the page stays under the status line, and the
  // next page goes on the history.
  browserMenu(r, 3);
  CHECK(over(r, "web_address"));
  r.type("pages.example.test");
  tapButton(r, 0);
  logLines.clear();
  CHECK(endFetch(r, wc, kLampsPage, web_pages::kLamps, web_pages::kLampsBytes, "https://pages.example.test/") ==
        Refresh::Fast);
  CHECK(logged("ui: browser open name=pages.example.test-lamps.html place=0 back=1 why=fetch"));
  CHECK(r.app.webPageTitle().rfind("A short history", 0) == 0);
  // Back, in the title row: the page before, at its place.
  logLines.clear();
  CHECK(r.tap(20, 20) == Refresh::Fast);
  CHECK(logged("ui: browser back to name=pages.example.test-links.html left=0"));
  CHECK(r.at("screen=browser:page page=2/"));
  // Back again: the lists, Recent the newest first.
  CHECK(r.tap(20, 20) == Refresh::Fast);
  CHECK(r.at("screen=browser:recent page=1/1"));
  recent = cardList(wc, web::kRecentList);
  CHECK(recent.size() == 2 && recent[0].name == kLinksPage && recent[1].name == kLampsPage);
  renderBoth(r.app, r.t, "browser-recent");
  // A row opens its kept copy, at its place, with no fetch.
  CHECK(tapBrowserRow(r, 1) == Refresh::Fast);
  CHECK(logged("ui: browser row list=recent row=2") && r.app.webPageTitle().rfind("A short history", 0) == 0);
  CHECK(!r.app.takeWebFetch(asked));
  r.tap(20, 20);
  recent = cardList(wc, web::kRecentList);
  CHECK(recent.size() == 2 && recent[0].name == kLampsPage);
  // Saved: the one saved, at its place.
  chooseBrowserList(r, 1);
  renderBoth(r.app, r.t, "browser-saved");
  CHECK(tapBrowserRow(r, 0) == Refresh::Fast && r.at("screen=browser:page page=2/"));
  // Its menu now undoes both.
  browserMenu(r, 0);
  CHECK(logged("ui: browser unsaved name=pages.example.test-links.html saved=0"));
  browserMenu(r, 1);
  CHECK(logged("ui: browser unbookmarked bookmarks=0"));
  CHECK(cardList(wc, web::kSavedList).empty() && cardList(wc, web::kBookmarksList).empty());
  browserMenu(r, 1);  // and a bookmark again, for below
  r.tap(20, 20);
  CHECK(r.at("screen=browser:saved"));

  // A bookmark is an address: fetched, not a kept copy.
  chooseBrowserList(r, 2);
  renderBoth(r.app, r.t, "browser-bookmarks");
  logLines.clear();
  CHECK(tapBrowserRow(r, 0) == Refresh::Fast);
  CHECK(logged("ui: browser fetch host=pages.example.test why=bookmark"));
  // Cancel before main.cpp took it: nothing to stop.
  const Point cancel = r.app.tapPoint({r.app.screenAreaRect().w - 80, 760, 1, 1});
  CHECK(r.tap(cancel.x, cancel.y) == Refresh::Fast);
  CHECK(logged("ui: browser fetch cancel taken=0") && !r.app.takeWebFetch(asked));
  // Cancel once taken: passed on, Stopping… until it ends.
  tapBrowserRow(r, 0);
  CHECK(r.app.takeWebFetch(asked));
  CHECK(r.tap(cancel.x, cancel.y) == Refresh::Fast);
  CHECK(r.app.takeWebCancel() && !r.app.takeWebCancel());
  renderBoth(r.app, r.t, "browser-stopping");
  CHECK(r.app.webFetchStep(WebStep::Loading, "Example Wi-Fi") == Refresh::None);  // stopping stays
  WebFetchEnd cancelled;
  cancelled.reason = "cancelled";
  CHECK(r.app.webFetchEnded(cancelled, r.t += 1000) == Refresh::Fast);
  CHECK(over(r, "none") && r.at("screen=browser:bookmarks"));

  // Failures, in plain words.
  const auto fails = [&](const char* reason, int status, const char* headline, const char* render,
                         bool certOutOfDate = false) {
    tapBrowserRow(r, 0);
    r.app.takeWebFetch(asked);
    WebFetchEnd e;
    e.reason = reason;
    e.status = status;
    e.certOutOfDate = certOutOfDate;
    e.network = "Example Wi-Fi";
    logLines.clear();
    CHECK(r.app.webFetchEnded(e, r.t += 1000) == Refresh::Fast);
    CHECK(over(r, "alert") && logged((std::string("ui: browser failed reason=") + reason).c_str()));
    CHECK(logged("ui: alert open title=\"Browser\"") && r.app.alertHeadline() == headline);
    if (render) renderBoth(r.app, r.t, render);
    tapButton(r, 0);
    CHECK(over(r, "none"));
  };
  fails("no_network", 0, "No Wi-Fi network", "browser-failed-no-network");
  fails("join", 0, "Could not join Wi-Fi", "browser-failed-join");
  fails("dns", 0, "Site not found", "browser-failed-not-found");
  fails("connect", 0, "Connection refused", nullptr);
  fails("tls", 0, "Certificate not accepted", "browser-failed-certificate");
  // Refused for its dates alone: the device's date may be what is wrong.
  fails("tls", 0, "Certificate out of date", "browser-failed-certificate-date", true);
  fails("status", 404, "Page not found", nullptr);
  fails("status", 503, "The site said no", nullptr);
  fails("too_large", 0, "Page too large", nullptr);
  fails("no_card", 0, "No card", nullptr);
  fails("timeout", 0, "No answer", nullptr);
  // Not a web page: the file it got goes again.
  tapBrowserRow(r, 0);
  r.app.takeWebFetch(asked);
  wc.card.files["/pxos/web/pages.example.test-data.bin"] = std::vector<uint8_t>(10, 'x');
  WebFetchEnd bin;
  bin.ok = true;
  bin.name = "pages.example.test-data.bin";
  r.app.webFetchEnded(bin, r.t += 1000);
  CHECK(over(r, "alert") && logged("ui: browser failed reason=not_html"));
  CHECK(wc.card.files.count("/pxos/web/pages.example.test-data.bin") == 0);
  tapButton(r, 0);
  // Not an address.
  tapLowerLeft(r, 0);
  r.type("no");
  r.press(kSpace);
  r.type("such");
  tapButton(r, 0);
  CHECK(logged("ui: dialog ok name=web_address valid=0") && over(r, "alert"));
  tapButton(r, 0);

  // Home during a fetch: it goes on, and its page is kept in Recent, not
  // opened.
  chooseBrowserList(r, 2);
  tapBrowserRow(r, 0);
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher"));
  CHECK(endFetch(r, wc, "pages.example.test-later.html", web_pages::kLamps, web_pages::kLampsBytes,
                 "https://pages.example.test/") == Refresh::None);
  CHECK(r.at("screen=launcher"));
  recent = cardList(wc, web::kRecentList);
  CHECK(recent.size() == 3 && recent[0].name == "pages.example.test-later.html");

  // Kept across a restart: the list shown, and the page it was left on.
  r.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
  r.after();
  CHECK(r.at("screen=browser:bookmarks"));
  chooseBrowserList(r, 0);
  tapBrowserRow(r, 1);  // the links page, at its place
  CHECK(r.at("screen=browser:page page=2/"));
  r.app.sleep(r.t += 1000, 80, false);
  {
    Rig boot;
    boot.app.setBooks(&wc.books);
    boot.app.setWebPages(&wc.pages);
    boot.app.setAppPrefs(r.app.appPrefs());
    boot.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    boot.after();
    CHECK(boot.at("screen=browser:page page=2/"));
    CHECK(logged("why=reopen"));
  }

  // Recent keeps 50: the oldest falls out, its file with it unless Saved.
  {
    std::vector<web::ListEntry> many;
    for (size_t i = 0; i < web::kRecentCap; ++i) {
      web::ListEntry e;
      e.name = "pages.example.test-old" + std::to_string(i) + ".html";
      e.url = "https://pages.example.test/old" + std::to_string(i);
      wc.addPage(e.name, web_pages::kLamps, web_pages::kLampsBytes, e.url);
      many.push_back(e);
    }
    const std::string text = web::listText(many);
    wc.card.files["/pxos/web/recent.list"] = std::vector<uint8_t>(text.begin(), text.end());
    Rig q;
    q.app.setBooks(&wc.books);
    q.app.setWebPages(&wc.pages);
    q.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    q.after();
    CHECK(logged("ui: browser list recent entries=50 there=1 ok=1"));
    CHECK(q.at("screen=browser:recent page=1/"));
    renderBoth(q.app, q.t, "browser-recent-many");
    logLines.clear();
    bool found = false;
    CHECK(q.app.openWebPage(kLinksPage, q.t += 1000, found) != Refresh::None && found);
    CHECK(logged("ui: browser page removed name=pages.example.test-old49.html ok=1"));
    CHECK(wc.card.files.count("/pxos/web/pages.example.test-old49.html") == 0);
    CHECK(wc.card.files.count("/pxos/web/pages.example.test-old49.html.meta") == 0);
    CHECK(cardList(wc, web::kRecentList).size() == 50);
  }

  // No card: the lists say so, as Files and the Reader do.
  {
    WebCard none;
    none.ready = false;
    Rig n;
    n.app.setWebPages(&none.pages);
    n.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    n.after();
    CHECK(n.at("screen=browser:recent"));
    renderBoth(n.app, n.t, "browser-no-card");
    none.ready = true;
    CHECK(n.app.tick(n.t += 1000) != Refresh::None);
    CHECK(logged("ui: browser list recent entries=0 there=0 ok=1"));
  }

  // Links: a tap on a link's text, or near it, follows it.
  {
    WebCard lc;
    Rig q;
    q.app.setWebPages(&lc.pages);
    setBrowserPref(q, 0, 1);
    lc.addPage(kLinksPage, web_pages::kLinks, web_pages::kLinksBytes, "https://pages.example.test/");
    q.tap(kAppX(AppId::Browser), kAppY(AppId::Browser));
    q.after();
    bool found = false;
    CHECK(q.app.openWebPage(kLinksPage, q.t += 1000, found) != Refresh::None && found);
    std::string asked;
    const std::vector<App::WebLinkShown> shown = q.app.webLinksShown();
    CHECK(shown.size() >= 2 && shown[0].url == "https://pages.example.test/item?id=101");
    if (shown.size() >= 2) {
      // Its text: not kept, so fetched, and the page stays under the status
      // line. Only the host is logged.
      logLines.clear();
      const Rect b0 = shown[0].box;
      CHECK(q.tap(b0.x + b0.w / 2, b0.y + b0.h / 2) == Refresh::Fast);
      CHECK(logged("ui: browser link n=0 host=pages.example.test kept=0"));
      CHECK(logged("ui: browser fetch host=pages.example.test why=link") && !logged("item?id"));
      CHECK(q.at("screen=browser:page page=1/"));
      renderBoth(q.app, q.t, "browser-link-loading");
      CHECK(endFetch(q, lc, kLampsPage, web_pages::kLamps, web_pages::kLampsBytes,
                     "https://pages.example.test/item?id=101") == Refresh::Fast);
      CHECK(logged("ui: browser open name=pages.example.test-lamps.html place=0 back=1 why=fetch"));
      // Back, then the same link again: its copy opens at once, no fetch.
      q.tap(20, 20);
      CHECK(q.app.webPageTitle() == "Placeholder News \xE2\x80\x93 newest first");
      logLines.clear();
      CHECK(q.tap(b0.x + b0.w / 2, b0.y + b0.h / 2) == Refresh::Fast);
      CHECK(logged("ui: browser link n=0 host=pages.example.test kept=1 list=recent"));
      CHECK(logged("ui: browser open name=pages.example.test-lamps.html place=0 back=1 why=link"));
      CHECK(!q.app.takeWebFetch(asked));
      // An article: away from its links, the left third goes back, the rest on.
      const Point on = clearOfLinks(q, false), back = clearOfLinks(q, true);
      CHECK(on.x >= 0 && back.x >= 0);
      CHECK(q.tap(on.x, on.y) == Refresh::Fast && q.at("screen=browser:page page=2/"));
      CHECK(q.tap(back.x, back.y) == Refresh::Fast && q.at("screen=browser:page page=1/"));
      q.key(Key::RightButton);
      CHECK(q.at("screen=browser:page page=2/"));
      // Reload, in the Page menu: fetched again, opened at its place, and
      // not on the history twice.
      browserMenu(q, 2);
      CHECK(logged("ui: browser fetch host=pages.example.test why=reload"));
      logLines.clear();
      CHECK(endFetch(q, lc, kLampsPage, web_pages::kLamps, web_pages::kLampsBytes,
                     "https://pages.example.test/item?id=101") == Refresh::Fast);
      CHECK(logged("ui: browser open name=pages.example.test-lamps.html place=") && logged(" back=1 why=fetch"));
      CHECK(q.at("screen=browser:page page=2/"));
      q.tap(20, 20);
      // Between two links, the nearer: just left of the second's text.
      const Rect b1 = shown[1].box;
      logLines.clear();
      CHECK(q.tap(b1.x - 4, b1.y + b1.h / 2) == Refresh::Fast);
      CHECK(logged("ui: browser link n=1 host=blog.example.test kept=0"));
      CHECK(q.app.takeWebFetch(asked) && asked == "https://blog.example.test/2026/tide-tables");
      WebFetchEnd stopped;
      stopped.reason = "cancelled";
      q.app.webFetchEnded(stopped, q.t += 1000);
    }
    // Save, the ribbon in the title row: filled once Saved; a tap again
    // takes it out.
    const Rect sv = q.app.browserSaveRect();
    CHECK(sv.w > 0);
    logLines.clear();
    CHECK(q.tap(sv.x + sv.w / 2, sv.y + sv.h / 2) == Refresh::Fast);
    CHECK(logged("ui: browser saved name=pages.example.test-links.html saved=1"));
    CHECK(cardList(lc, web::kSavedList).size() == 1);
    renderBoth(q.app, q.t, "browser-page-saved");
    CHECK(q.tap(sv.x + sv.w / 2, sv.y + sv.h / 2) == Refresh::Fast);
    CHECK(logged("ui: browser unsaved name=pages.example.test-links.html saved=0"));
    CHECK(cardList(lc, web::kSavedList).empty());
  }
}
