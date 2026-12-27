// The Browser (docs/browser.md): web pages read on the device, a page at a
// time, as the Reader reads a book. Its first screen lists the pages kept
// on the card, Recent or Saved, or the Bookmarks, chosen at the title
// row's right; Go to… fetches an address. A page is read in the Reader's
// page view (app_reader.cpp), from a ReaderData of its own; Back in the
// title row goes to the page before, or the lists. A fetch is main.cpp's
// (net/web_service.h): asked for here, its status line over the screen's
// foot with Cancel, the page kept in Recent and opened when it ends.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../net/web_fetch.h"
#include "../web/instapaper.h"
#include "../web/web_pages.h"
#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

constexpr const char* kListNames[kBrowserLists] = {"Recent", "Saved", "Bookmarks", "Instapaper"};
constexpr const char* kListLogNames[kBrowserLists] = {"recent", "saved", "bookmarks", "instapaper"};
constexpr const char* kListFiles[kBrowserLists] = {web::kRecentList, web::kSavedList, web::kBookmarksList,
                                                   web::kInstapaperList};
constexpr int kInstapaperIndex = static_cast<int>(BrowserList::Instapaper);

// The state (as-browser): the list shown, and whether a page was open
// (the first of Recent, which opening a page puts there).
constexpr AppPref kBrowserStateList[] = {{"list", nullptr, nullptr, 0, 0}, {"view", nullptr, nullptr, 0, 0}};
constexpr int kStateList = 0, kStateView = 1;

// At Classic's line: the rows' text from the left, and room at the right
// for the scroll bar; Go to…'s width.
constexpr int kRowX = 16, kRowRight = 37;
constexpr int kGoW[2] = {150, 150};
constexpr const char* kGoLabel[2] = {"Go to…", "Refresh"};
constexpr int kCancelW[1] = {110};
constexpr const char* kCancelLabel[1] = {"Cancel"};
// Back, at the title row's left end, and where the title starts after it.
constexpr int kBackW = 48, kTitleX = 50;
// Between the title and the page's place in the title row, and the least
// of the row, in hundredths, kept for the place.
constexpr int kTitleCountGap = 24, kTitleRight = 30;
// Save, a ribbon left of the place: its touch width, and the ribbon's.
constexpr int kSaveW = 44, kRibbonW = 16, kRibbonH = 22, kRibbonNotch = 6;
// How far from a link's text a tap still takes it: a fingertip's
// half-width, about, at the panel's 220 dpi.
constexpr int kLinkReach = 20;
// Go to…, laid out as Preferences > Wi-Fi's dialog.
constexpr int kAddressW = 464, kAddressH = 288, kAddressLabelTop = 72, kAddressFieldTop = 112;

constexpr const char* kSchemes[] = {"https://", "http://"};

// "pages.example.test" from an address; empty when it does not read.
std::string hostOf(const std::string& url) {
  net::Url u;
  return net::parseUrl(url, u) ? u.host : std::string();
}

// What was typed, as an address: spaces at its ends dropped, and https://
// before one with no scheme. False when it is not one.
bool addressOf(std::string typed, std::string& url) {
  while (!typed.empty() && typed.back() == ' ') typed.pop_back();
  size_t start = 0;
  while (start < typed.size() && typed[start] == ' ') ++start;
  typed.erase(0, start);
  if (typed.empty()) return false;
  bool schemed = false;
  for (const char* s : kSchemes)
    if (typed.size() >= std::strlen(s) && std::equal(s, s + std::strlen(s), typed.begin(), [](char a, char b) {
          return a == (b >= 'A' && b <= 'Z' ? static_cast<char>(b - 'A' + 'a') : b);
        }))
      schemed = true;
  if (!schemed) typed = "https://" + typed;
  net::Url u;
  if (!net::parseUrl(typed, u)) return false;
  url = u.text();
  return true;
}

}  // namespace

const AppPrefsSpec kBrowserState = {"browser", nullptr, 1, kBrowserStateList, 2, AppPrefsKind::Unsaved};

// --- Its state --------------------------------------------------------------------

BrowserData& App::browser() const {
  if (!browser_) browser_ = std::make_unique<BrowserData>();
  return *browser_;
}

ReaderData& App::webPage() const {
  if (!webRd_) webRd_ = std::make_unique<ReaderData>();
  return *webRd_;
}

void App::saveBrowserState(const char* why) {
  if (browserState_ < 0) return;
  BrowserData& b = browser();
  browserKeepPlace();
  const uint32_t v[2] = {static_cast<uint32_t>(b.shown), b.page ? 1u : 0u};
  const bool changed = setAppState(browserState_, v);
  log("ui: app state save app=browser list=%s view=%s changed=%d why=%s", kListLogNames[static_cast<int>(b.shown)],
      b.page ? "page" : "lists", changed ? 1 : 0, why);
}

void App::leaveBrowser() {
  if (webRd_) letGoOfPage(*webRd_);
}

Refresh App::openBrowser(const char* why) {
  screen_ = Screen::Browser;
  BrowserData& b = browser();
  const uint32_t list = browserState_ < 0 ? 0 : appPrefs_.get(browserState_, kStateList);
  const uint32_t view = browserState_ < 0 ? 0 : appPrefs_.get(browserState_, kStateView);
  b.shown = static_cast<BrowserList>(std::min<uint32_t>(list, kBrowserLists - 1));
  if (b.shown == BrowserList::Instapaper && !browserInstapaperOn()) b.shown = BrowserList::Recent;
  log("ui: app state load app=browser list=%s view=%s why=%s", kListLogNames[static_cast<int>(b.shown)],
      view ? "page" : "lists", why);
  // Back from the launcher or Preferences: the page still open, as it was.
  if (view != 0 && b.page && webPage().open) return Refresh::Fast;
  b.page = false;
  b.listsRead = false;
  b.listPage = 0;
  browserReadLists();
  // After a restart, the page it was left on: Recent's first.
  if (view != 0 && b.cardReady && !b.entries[0].empty()) browserOpenPage(b.entries[0].front(), true, "reopen");
  return Refresh::Fast;
}

void App::browserReadLists() {
  BrowserData& b = browser();
  if (b.listsRead || !webPages_ || !webPages_->ready()) return;
  b.listsRead = true;
  b.cardReady = true;
  for (int i = 0; i < kBrowserLists; ++i) {
    std::string text;
    bool there = false;
    const bool read = webPages_->readList(kListFiles[i], text, there);
    std::vector<web::ListEntry> entries;
    const bool ok = read && (!there || web::parseList(text, entries));
    b.entries[i] = std::move(entries);
    b.listThere[i] = there;
    log("ui: browser list %s entries=%u there=%d ok=%d", kListLogNames[i], static_cast<unsigned>(b.entries[i].size()),
        there ? 1 : 0, ok ? 1 : 0);
  }
}

bool App::browserWriteList(BrowserList l) {
  const int i = static_cast<int>(l);
  const bool ok = webPages_ && webPages_->writeList(kListFiles[i], web::listText(browser().entries[i]));
  log("ui: browser list write %s entries=%u ok=%d", kListLogNames[i],
      static_cast<unsigned>(browser().entries[i].size()), ok ? 1 : 0);
  return ok;
}

Refresh App::browserTick() {
  if (screen_ != Screen::Browser || browser().listsRead) return Refresh::None;
  if (!webPages_ || !webPages_->ready()) return Refresh::None;
  browserReadLists();
  return Refresh::Fast;
}

// --- Pages --------------------------------------------------------------------------

void App::browserKeepPlace() {
  BrowserData& b = browser();
  if (!b.page || !webRd_ || !webRd_->open || b.open.name.empty()) return;
  const uint32_t place = webRd_->offset;
  b.open.place = place;
  for (int i = 0; i < kBrowserLists; ++i) {
    const int k = web::findPage(b.entries[i], b.open.name);
    if (k < 0 || b.entries[i][static_cast<size_t>(k)].place == place) continue;
    b.entries[i][static_cast<size_t>(k)].place = place;
    browserWriteList(static_cast<BrowserList>(i));
  }
}

void App::browserDropFile(const std::string& name) {
  BrowserData& b = browser();
  // Kept while Recent, Saved or Instapaper's list holds it (an article
  // read from Instapaper stays until it leaves that list).
  if (name.empty() || name == b.open.name || web::findPage(b.entries[0], name) >= 0 ||
      web::findPage(b.entries[1], name) >= 0 || web::findPage(b.entries[kInstapaperIndex], name) >= 0)
    return;
  for (const web::ListEntry& e : b.back)
    if (e.name == name) return;
  const bool ok = webPages_ && webPages_->remove(name);
  log("ui: browser page removed name=%s ok=%d", name.c_str(), ok ? 1 : 0);
}

void App::browserPutRecent(const web::ListEntry& e) {
  BrowserData& b = browser();
  std::vector<web::ListEntry> dropped;
  web::putFirst(b.entries[0], e, web::kRecentCap, &dropped);
  browserWriteList(BrowserList::Recent);
  for (const web::ListEntry& d : dropped) browserDropFile(d.name);
}

Refresh App::browserOpenPage(const web::ListEntry& entry, bool fresh, const char* why) {
  BrowserData& b = browser();
  const web::ListEntry e = entry;  // `entry` may be one of the lists'
  uint64_t bytes = 0;
  if (!webPages_ || !web::isPageName(e.name) || !webPages_->size(e.name, bytes)) {
    log("ui: browser open missing name=%s why=%s", e.name.c_str(), why);
    return openAlert("Browser", "Page not on the card", "It was removed from the card. Open its address again.");
  }
  // The page open: its place kept, and on the history unless this starts it.
  browserKeepPlace();
  if (fresh) {
    b.back.clear();
  } else if (b.page && !b.open.name.empty() && b.open.name != e.name) {
    b.back.push_back(b.open);
  }
  web::PageMeta meta;
  const bool hasMeta = webPages_->readMeta(e.name, meta);
  web::ListEntry kept = e;
  if (hasMeta) {
    if (!meta.url.empty()) kept.url = meta.url;
    if (!meta.title.empty()) kept.title = meta.title;
  }
  ReaderData& r = webPage();
  r.open = false;
  r.source.reset();
  r.web = true;
  r.webName = e.name;
  r.webUrl = !meta.finalUrl.empty() ? meta.finalUrl : kept.url;
  r.webType = hasMeta ? meta.contentType : std::string("text/html");
  r.webBytes = bytes;
  r.current = ReaderShelfBook();
  r.current.file = e.name;
  r.current.size = bytes;
  // Its title, else its site's name, else its file's.
  const std::string host = hostOf(r.webUrl);
  r.current.title = !kept.title.empty() ? kept.title : !host.empty() ? host : e.name;
  r.open = true;
  r.mapped = r.contentsMapped = false;
  r.spine = 0;
  r.chapter.clear();
  r.links.clear();
  r.chapterSpine = r.pagesSpine = -1;
  b.open = kept;
  b.page = true;
  fullScreenBars_ = false;
  log("ui: reader web open name=%s bytes=%llu meta=%d", e.name.c_str(), static_cast<unsigned long long>(bytes),
      hasMeta ? 1 : 0);
  log("ui: browser open name=%s place=%lu back=%u why=%s", e.name.c_str(), static_cast<unsigned long>(e.place),
      static_cast<unsigned>(b.back.size()), why);
  // At its place, on the page that holds it (the text may have changed).
  // On the Browser's screen, where reader() is this page's.
  r.offset = 0;
  if (e.place > 0 && screen_ == Screen::Browser) {
    const ReaderPages& p = readerPages();
    if (r.chapterError.empty()) r.offset = p.pageStart(p.pageOf(e.place));
  }
  browserPutRecent(kept);
  return Refresh::Fast;
}

Refresh App::browserBack() {
  BrowserData& b = browser();
  if (b.back.empty()) return browserShowLists("back");
  const web::ListEntry e = b.back.back();
  b.back.pop_back();
  browserKeepPlace();
  // Not on the history again: Back goes back.
  b.page = false;
  const Refresh r = browserOpenPage(e, false, "back");
  log("ui: browser back to name=%s left=%u", e.name.c_str(), static_cast<unsigned>(b.back.size()));
  return r;
}

Refresh App::browserShowLists(const char* why) {
  BrowserData& b = browser();
  browserKeepPlace();
  b.page = false;
  b.back.clear();
  b.listPage = 0;
  if (webRd_) letGoOfPage(*webRd_);
  if (webRd_) webRd_->open = false;
  b.open = web::ListEntry();
  browserReadLists();
  log("ui: browser lists list=%s why=%s", kListLogNames[static_cast<int>(b.shown)], why);
  return Refresh::Fast;
}

bool App::browserSaved() const {
  const BrowserData& b = browser();
  return b.page && web::findPage(b.entries[1], b.open.name) >= 0;
}

void App::browserSetSaved(bool saved) {
  BrowserData& b = browser();
  if (!b.page || b.open.name.empty() || saved == browserSaved()) return;
  if (saved) {
    browserKeepPlace();
    web::putFirst(b.entries[1], b.open, web::kListMax);
  } else {
    b.entries[1].erase(b.entries[1].begin() + web::findPage(b.entries[1], b.open.name));
  }
  browserWriteList(BrowserList::Saved);
  log("ui: browser %s name=%s saved=%u", saved ? "saved" : "unsaved", b.open.name.c_str(),
      static_cast<unsigned>(b.entries[1].size()));
}

bool App::browserBookmarked() const {
  const BrowserData& b = browser();
  return b.page && !b.open.url.empty() && web::findUrl(b.entries[2], b.open.url) >= 0;
}

// --- The lists ----------------------------------------------------------------------

const char* const* App::browserListNames(int& count) const {
  count = browserInstapaperOn() ? kBrowserLists : kBrowserLists - 1;
  return kListNames;
}

bool App::browserInstapaperOn() const { return instapaperAccount_ && instapaperAccount_->isSet(); }

void App::browserChooseList(int i) {
  BrowserData& b = browser();
  int count = 0;
  browserListNames(count);
  b.shown = static_cast<BrowserList>(std::clamp(i, 0, count - 1));
  b.listPage = 0;
  log("ui: browser list shown=%s entries=%u", kListLogNames[static_cast<int>(b.shown)],
      static_cast<unsigned>(b.entries[static_cast<int>(b.shown)].size()));
  // Instapaper's list as last fetched, at once: it fetches by itself only
  // the first time, when the card has none. Refresh fetches it again.
  if (b.shown == BrowserList::Instapaper && b.cardReady && !b.listThere[kInstapaperIndex] && !b.fetching)
    browserFetchInstapaper(false, web::ListEntry(), "first");
}

int App::browserListTop() const { return layout().listTop(); }

int App::browserRowsPerPage() const {
  return std::max(1, (actionBarTop() - layout().px(8) - browserListTop()) / layout().rowH());
}

int App::browserPageCount() const {
  const BrowserData& b = browser();
  if (b.page) return webPage().open ? readerPages().pages() : 1;
  const int n = static_cast<int>(b.entries[static_cast<int>(b.shown)].size());
  return std::max(1, (n + browserRowsPerPage() - 1) / browserRowsPerPage());
}

int App::browserCurrentPage() const {
  const BrowserData& b = browser();
  if (b.page) return webPage().open ? readerPages().pageOf(webPage().offset) : 0;
  return std::min(b.listPage, browserPageCount() - 1);
}

const char* App::browserTitle() const {
  const BrowserData& b = browser();
  if (!b.page || !webPage().open) return "Browser";
  // drawBrowserTitle() draws the page's, after Back: the tab has none.
  return "";
}

Rect App::browserBackRect() const { return {0, 0, kBackW, layout().titleBandH()}; }

Rect App::browserSaveRect() const {
  // Where the place's room begins, which a long place pushes left.
  const chrome::TitleRow row = titleRow();
  const Font& bold = row.bold ? *row.bold : fonts::kBold;
  const std::string place = readerPageText();
  const int count = Surface::textWidth(bold, place.c_str()) + chrome::kTitleValueInset;
  const int right = std::max(count + kTitleCountGap / 2, area().w * kTitleRight / 100);
  return {area().w - right - kSaveW, 0, kSaveW, layout().titleBandH()};
}

Rect App::browserGoButton() const { return lowerLeftRow(0, kGoW, kGoLabel); }

Rect App::browserRefreshButton() const {
  if (browser().page || browser().shown != BrowserList::Instapaper) return {0, 0, 0, 0};
  return lowerLeftRow(1, kGoW, kGoLabel);
}

// --- The fetch ----------------------------------------------------------------------

Refresh App::browserFetch(const std::string& url, const char* why) { return browserAsk(BrowserFetch::Page, url, why); }

Refresh App::browserAsk(BrowserFetch kind, const std::string& url, const char* why) {
  BrowserData& b = browser();
  if (b.fetching) {
    log("ui: browser fetch refused reason=busy why=%s", why);
    return Refresh::None;
  }
  b.fetchKind = kind;
  b.fetching = true;
  b.fetchUrl = url;
  b.step = WebStep::Asked;
  b.fetchTaken = false;
  b.cancelWanted = false;
  b.fetchFromPage = b.page;
  b.fetchReload = false;
  // The host only: the path may carry a token.
  log("ui: browser fetch host=%s why=%s", hostOf(url).c_str(), why);
  return Refresh::Fast;
}

Refresh App::browserFollowLink(uint32_t n) {
  BrowserData& b = browser();
  const ReaderData& r = webPage();
  if (!b.page || n >= r.links.size()) return Refresh::None;
  const std::string url(r.links.url(n));
  // A page kept already, Saved's copy first, opens at once, with no Wi-Fi;
  // Reload in the Page menu fetches it again.
  for (const int l : {1, 0}) {
    const int k = web::findUrl(b.entries[l], url);
    if (k < 0) continue;
    const web::ListEntry e = b.entries[l][static_cast<size_t>(k)];
    uint64_t bytes = 0;
    if (e.name.empty() || e.name == b.open.name || !webPages_ || !webPages_->size(e.name, bytes)) continue;
    log("ui: browser link n=%u host=%s kept=1 list=%s", static_cast<unsigned>(n), hostOf(url).c_str(),
        kListLogNames[l]);
    return browserOpenPage(e, false, "link");
  }
  log("ui: browser link n=%u host=%s kept=0", static_cast<unsigned>(n), hostOf(url).c_str());
  return browserFetch(url, "link");
}

bool App::takeWebFetch(std::string& url) {
  if (!browser_ || !browser_->fetching || browser_->fetchTaken || browser_->fetchKind != BrowserFetch::Page)
    return false;
  browser_->fetchTaken = true;
  url = browser_->fetchUrl;
  return true;
}

// --- Instapaper's list and its articles (docs/instapaper.md) -----------------------

Refresh App::browserFetchInstapaper(bool article, const web::ListEntry& e, const char* why) {
  BrowserData& b = browser();
  int64_t id = 0;
  if (article && !web::instapaperIdOf(e.name, id)) return Refresh::None;
  // The API's address: what the status line and the log name is its host.
  const std::string url = article ? web::instapaperParseUrl(id)
                                  : web::instapaperBookmarksUrl(web::kInstapaperListLimit, 0);
  const bool busy = b.fetching;
  const Refresh r = browserAsk(article ? BrowserFetch::InstapaperArticle : BrowserFetch::InstapaperList, url, why);
  if (busy || !b.fetching) return r;
  b.instapaper = InstapaperAsk();
  b.instapaper.article = article;
  b.instapaper.id = id;
  b.instapaper.pageUrl = e.url;
  return r;
}

bool App::takeInstapaperFetch(InstapaperAsk& out) {
  if (!browser_ || !browser_->fetching || browser_->fetchTaken || browser_->fetchKind == BrowserFetch::Page)
    return false;
  browser_->fetchTaken = true;
  out = browser_->instapaper;
  return true;
}

Refresh App::instapaperListEnded(const WebFetchEnd& e, const web::BookmarkPage* page, uint32_t nowMs) {
  nowMs_ = nowMs;
  if (!browser_ || !browser_->fetching || browser_->fetchKind != BrowserFetch::InstapaperList) return Refresh::None;
  BrowserData& b = browser();
  const bool shown = screen_ == Screen::Browser && !asleep_;
  b.fetching = false;
  b.cancelWanted = false;
  log("ui: browser fetch ended ok=%d reason=%s status=%d", e.ok ? 1 : 0, e.reason.c_str(), e.status);
  if (e.reason == "cancelled") return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
  const UseFont use(*this, screenFont());
  if (!e.ok || !page) {
    if (!shown) return Refresh::None;
    if (overlay_ == Overlay::None) {
      WebFetchEnd no = e;
      if (e.ok) no.reason = "unreadable";
      instapaperFailed(no);
    }
    return noteRefresh(Refresh::Fast);
  }
  if (!b.listsRead) browserReadLists();
  // The new list, each article's place kept from the old.
  std::vector<web::ListEntry>& list = b.entries[kInstapaperIndex];
  std::vector<web::ListEntry> fresh;
  web::instapaperEntries(*page, web::kInstapaperListLimit, fresh);
  for (web::ListEntry& n : fresh) {
    const int k = web::findPage(list, n.name);
    if (k >= 0) n.place = list[static_cast<size_t>(k)].place;
  }
  std::vector<web::ListEntry> left;
  for (const web::ListEntry& o : list)
    if (web::findPage(fresh, o.name) < 0) left.push_back(o);
  list = std::move(fresh);
  b.listThere[kInstapaperIndex] = browserWriteList(BrowserList::Instapaper);
  log("ui: browser instapaper list entries=%u total=%lld left=%u", static_cast<unsigned>(list.size()),
      static_cast<long long>(page->total), static_cast<unsigned>(left.size()));
  // An article that left the list goes from the card, unless Recent or
  // Saved holds it, as any page does.
  for (const web::ListEntry& o : left) {
    uint64_t bytes = 0;
    if (webPages_ && webPages_->size(o.name, bytes)) browserDropFile(o.name);
  }
  if (!shown) return Refresh::None;
  if (!b.page && b.shown == BrowserList::Instapaper) b.listPage = 0;
  return noteRefresh(Refresh::Fast);
}

void App::instapaperFailed(const WebFetchEnd& e) {
  const BrowserData& b = browser();
  const bool article = b.fetchKind == BrowserFetch::InstapaperArticle;
  std::string headline, body;
  if (e.reason == "no_token") {
    headline = "No Instapaper token";
    body = "Set one in Options > Instapaper….";
  } else if (e.reason == "status" && e.status == 401) {
    headline = "Token not accepted";
    body = "Instapaper did not accept the token. Set a new one in Options > Instapaper….";
  } else if (e.reason == "status" && e.status == 403) {
    headline = "Instapaper refused PxOS";
    body = "The app is not approved, or is suspended.";
  } else if (e.reason == "status" && e.status == 429) {
    headline = "Instapaper is busy";
    body = "Instapaper asked PxOS to wait. Try again later.";
  } else if (e.reason == "unreadable") {
    headline = "Not read";
    body = "Instapaper's answer could not be read. Try again later.";
  } else if (e.reason == "status" && e.status >= 500) {
    headline = "Instapaper is not answering";
    body = "It answered with error " + std::to_string(e.status) + ". Try again later.";
  } else if (e.reason == "dns") {
    headline = "Instapaper not found";
    body = "Check that the Wi-Fi network reaches the internet.";
  } else {
    fetchFailureWords(e, "Instapaper", headline, body);
    if (e.reason == "status") body = "Instapaper answered with error " + std::to_string(e.status) + ".";
  }
  log("ui: browser failed reason=%s status=%d what=%s", e.reason.c_str(), e.status, article ? "article" : "list");
  openAlert("Instapaper", headline.c_str(), body.c_str());
}

Refresh App::tapInstapaperUnavailable(int x, int y) {
  BrowserData& b = browser();
  if (questionButton(1).contains(x, y)) {
    log("ui: dialog cancel name=instapaper_unavailable");
    b.unavailableUrl.clear();
    return closeOverlay("cancel");
  }
  if (!questionButton(0).contains(x, y)) return Refresh::None;
  const std::string url = b.unavailableUrl;
  b.unavailableUrl.clear();
  log("ui: dialog ok name=instapaper_unavailable");
  const Refresh closed = closeOverlay("open_page");
  return moreRefresh(closed, browserFetch(url, "instapaper_page"));
}

bool App::takeWebCancel() {
  if (!browser_ || !browser_->cancelWanted) return false;
  browser_->cancelWanted = false;
  return true;
}

Refresh App::browserCancel() {
  BrowserData& b = browser();
  if (!b.fetching || b.step == WebStep::Stopping) return Refresh::None;
  log("ui: browser fetch cancel taken=%d", b.fetchTaken ? 1 : 0);
  if (!b.fetchTaken) {
    // Not begun: nothing to stop.
    b.fetching = false;
    return Refresh::Fast;
  }
  b.cancelWanted = true;
  b.step = WebStep::Stopping;
  return Refresh::Fast;
}

Refresh App::webFetchStep(WebStep step, const std::string& network) {
  if (!browser_ || !browser_->fetching || browser_->step == WebStep::Stopping) return Refresh::None;
  if (browser_->step == step && browser_->network == network) return Refresh::None;
  browser_->step = step;
  browser_->network = network;
  log("ui: browser fetch step=%s", step == WebStep::Joining ? "joining" : "loading");
  return screen_ == Screen::Browser && !asleep_ ? noteRefresh(Refresh::Fast) : Refresh::None;
}

std::string App::browserStatusText() const {
  const BrowserData& b = browser();
  switch (b.step) {
    case WebStep::Joining:
      return b.network.empty() ? std::string("Joining Wi-Fi…") : "Joining " + b.network + "…";
    case WebStep::Stopping:
      return "Stopping…";
    case WebStep::Asked:
    case WebStep::Loading:
      break;
  }
  if (b.fetchKind != BrowserFetch::Page) return "Loading from Instapaper…";
  const std::string host = hostOf(b.fetchUrl);
  return "Loading " + (host.empty() ? std::string("the page") : host) + "…";
}

Rect App::browserStatusRect() const {
  const int top = actionBarTop();
  return {0, top, area().w, contentBottom() - top};
}

Rect App::browserCancelButton() const {
  const LineLayout l = layout();
  const Rect r = lowerLeftRow(0, kCancelW, kCancelLabel);
  return {area().w - l.px(16) - r.w, r.y, r.w, r.h};
}

void fetchFailureWords(const WebFetchEnd& e, const std::string& site, std::string& headline, std::string& body) {
  const std::string& why = e.reason;
  headline = "Page not loaded";
  body = "Something went wrong. Try again.";
  if (why == "no_network") {
    headline = "No Wi-Fi network";
    body = "Choose one in Preferences > Wi-Fi.";
  } else if (why == "wifi_off") {
    headline = "Wi-Fi is off";
    body = "Turn it on in Preferences > Wi-Fi.";
  } else if (why == "join") {
    headline = "Could not join Wi-Fi";
    body = e.network.empty() ? std::string("Check that the network is in range and its password is right.")
                             : "Check that " + e.network + " is in range and its password is right.";
  } else if (why == "radio_busy" || why == "busy") {
    headline = "Wi-Fi is busy";
    body = "Wait for it to finish, then try again.";
  } else if (why == "dns") {
    headline = "Site not found";
    body = "No site answers to " + site + ". Check the address.";
  } else if (why == "connect") {
    headline = "Connection refused";
    body = site + " did not let PxOS connect.";
  } else if (why == "tls" && e.certOutOfDate) {
    headline = "Certificate out of date";
    body = site + "'s certificate is not valid on this device's date. Check the date in Preferences > General.";
  } else if (why == "tls") {
    headline = "Certificate not accepted";
    body = site + "'s certificate could not be checked, so the page was not loaded.";
  } else if (why == "timeout" || why == "closed") {
    headline = "No answer";
    body = site + " stopped answering. Try again.";
  } else if (why == "status") {
    headline = e.status == 404 ? "Page not found" : "The site said no";
    body = e.status == 404 ? site + " has no page at this address."
                           : site + " answered with error " + std::to_string(e.status) + ".";
  } else if (why == "too_large") {
    headline = "Page too large";
    body = "PxOS loads pages of up to 2 MB.";
  } else if (why == "no_memory") {
    headline = "Not enough memory";
    body = "There is not enough memory to load this page.";
  } else if (why == "no_card") {
    headline = "No card";
    body = "Pages are kept on the card. Put a microSD card in.";
  } else if (why == "card_full") {
    headline = "Card full";
    body = "There is no room on the card for this page.";
  } else if (why == "card_write") {
    headline = "Can't write to the card";
    body = "The page could not be kept on the card.";
  } else if (why == "not_html") {
    headline = "Not a web page";
    body = "This address is a file PxOS can't show.";
  } else if (why == "url" || why == "location" || why == "redirects") {
    headline = why == "url" ? "Not an address" : "Too many redirects";
    body = why == "url" ? "Type an address like example.com." : site + " sent the page on too many times.";
  }
}

void App::browserFailed(const WebFetchEnd& e) {
  const std::string host = hostOf(browser().fetchUrl);
  const std::string site = host.empty() ? std::string("The site") : host;
  const std::string& why = e.reason;
  std::string headline, body;
  fetchFailureWords(e, site, headline, body);
  log("ui: browser failed reason=%s status=%d", why.c_str(), e.status);
  openAlert("Browser", headline.c_str(), body.c_str());
}

Refresh App::webFetchEnded(const WebFetchEnd& e, uint32_t nowMs) {
  nowMs_ = nowMs;
  if (!browser_ || !browser_->fetching) return Refresh::None;
  BrowserData& b = browser();
  const bool shown = screen_ == Screen::Browser && !asleep_;
  b.fetching = false;
  b.cancelWanted = false;
  log("ui: browser fetch ended ok=%d reason=%s status=%d", e.ok ? 1 : 0, e.reason.c_str(), e.status);
  if (e.reason == "cancelled") return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
  const UseFont use(*this, screenFont());
  const bool article = b.fetchKind == BrowserFetch::InstapaperArticle;
  if (article && !e.ok) {
    if (!shown || overlay_ != Overlay::None) return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
    if (e.reason == "status" && e.status == 400 && !b.instapaper.pageUrl.empty()) {
      // No text from Instapaper: its own page offered instead.
      b.unavailableUrl = b.instapaper.pageUrl;
      overlay_ = Overlay::InstapaperUnavailable;
      log("ui: browser failed reason=status status=400 what=article");
      log("ui: dialog open name=instapaper_unavailable host=%s", hostOf(b.unavailableUrl).c_str());
    } else {
      instapaperFailed(e);
    }
    return noteRefresh(Refresh::Fast);
  }
  if (e.ok) {
    // Only what the Browser reads: an HTML page.
    const bool html = e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, ".html") == 0;
    if (!html) {
      if (webPages_) webPages_->remove(e.name);
      WebFetchEnd no = e;
      no.reason = "not_html";
      if (shown && overlay_ == Overlay::None) browserFailed(no);
      return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
    }
    web::ListEntry entry;
    entry.name = e.name;
    // An article's page is its own address's, not the API's.
    entry.url = article ? b.instapaper.pageUrl : b.fetchUrl;
    // Reloaded: at the place it was read to, as near as the new text has it.
    if (b.fetchReload && b.page && b.open.name == e.name) entry.place = b.reloadPlace;
    if (!b.listsRead) browserReadLists();
    if (!shown) {
      // Kept for later, not opened: the Browser was left meanwhile.
      web::PageMeta meta;
      if (webPages_ && webPages_->readMeta(e.name, meta)) entry.title = meta.title;
      browserPutRecent(entry);
      return Refresh::None;
    }
    const bool fromPage = b.fetchFromPage && b.page;
    if (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) closeOverlay("fetch");
    return noteRefresh(browserOpenPage(entry, !fromPage, "fetch"));
  }
  if (!shown) return Refresh::None;
  if (overlay_ == Overlay::None) browserFailed(e);
  return noteRefresh(Refresh::Fast);
}

// --- The menus ------------------------------------------------------------------------

bool App::browserMenuItem(const char* name, Refresh& r) {
  BrowserData& b = browser();
  r = Refresh::None;
  if (std::strcmp(name, "Go to…") == 0) {
    r = openWebAddress();
  } else if (std::strcmp(name, "Instapaper…") == 0) {
    r = openInstapaper();
  } else if (std::strcmp(name, "Save Page") == 0) {
    browserSetSaved(true);
    r = Refresh::Fast;  // the title row's ribbon
  } else if (std::strcmp(name, "Remove from Saved") == 0) {
    browserSetSaved(false);
    r = Refresh::Fast;
  } else if (std::strcmp(name, "Reload") == 0) {
    if (!b.page || b.open.url.empty()) return true;
    browserKeepPlace();
    const bool busy = b.fetching;
    // An Instapaper article from Instapaper again, the rest from its site.
    int64_t id = 0;
    r = web::instapaperIdOf(b.open.name, id) ? browserFetchInstapaper(true, b.open, "reload")
                                              : browserFetch(b.open.url, "reload");
    if (!busy && b.fetching) {
      b.fetchReload = true;
      b.reloadPlace = b.open.place;
    }
  } else if (std::strcmp(name, "Add Bookmark") == 0) {
    if (!b.page || b.open.url.empty()) return true;
    web::ListEntry m;
    m.url = b.open.url;
    m.title = b.open.title;
    web::putFirst(b.entries[2], m, web::kListMax);
    browserWriteList(BrowserList::Bookmarks);
    log("ui: browser bookmarked bookmarks=%u", static_cast<unsigned>(b.entries[2].size()));
  } else if (std::strcmp(name, "Remove Bookmark") == 0) {
    const int k = web::findUrl(b.entries[2], b.open.url);
    if (k < 0) return true;
    b.entries[2].erase(b.entries[2].begin() + k);
    browserWriteList(BrowserList::Bookmarks);
    log("ui: browser unbookmarked bookmarks=%u", static_cast<unsigned>(b.entries[2].size()));
  } else {
    return false;
  }
  return true;
}

// --- Taps -------------------------------------------------------------------------------

Refresh App::tapBrowser(int x, int y) {
  BrowserData& b = browser();
  if (b.fetching && browserStatusRect().contains(x, y)) {
    // The status line takes its own taps: Cancel, and nothing else.
    return browserCancelButton().contains(x, y) ? browserCancel() : Refresh::None;
  }
  if (b.page) {
    if (y < layout().titleH()) return Refresh::None;
    // A link's text, or near it, follows it; between two, the nearer.
    std::vector<ReaderLinkBox> boxes;
    readerLinkBoxesShown(boxes);
    const int link = readerLinkAt(boxes, x, y, kLinkReach);
    if (link >= 0) return browserFollowLink(static_cast<uint32_t>(link));
    // Elsewhere the left third of the page goes back; the rest goes on.
    return readerTurn(x < area().w / 3 ? -1 : +1, "tap");
  }
  if (browserGoButton().contains(x, y)) return openWebAddress();
  if (browserRefreshButton().contains(x, y)) return browserFetchInstapaper(false, web::ListEntry(), "refresh");
  if (!b.cardReady || y < browserListTop() || x >= area().w - 28) return Refresh::None;
  const int row = (y - browserListTop()) / layout().rowH();
  if (row >= browserRowsPerPage()) return Refresh::None;
  const std::vector<web::ListEntry>& list = b.entries[static_cast<int>(b.shown)];
  const int i = browserCurrentPage() * browserRowsPerPage() + row;
  if (i < 0 || i >= static_cast<int>(list.size())) return Refresh::None;
  const web::ListEntry e = list[static_cast<size_t>(i)];
  log("ui: browser row list=%s row=%d", kListLogNames[static_cast<int>(b.shown)], i + 1);
  // A kept page opens at once; a bookmark is an address, fetched; an
  // Instapaper article opens its copy, else is fetched from Instapaper.
  if (b.shown == BrowserList::Bookmarks) return browserFetch(e.url, "bookmark");
  if (b.shown == BrowserList::Instapaper) {
    uint64_t bytes = 0;
    if (!webPages_ || !webPages_->size(e.name, bytes)) return browserFetchInstapaper(true, e, "row");
  }
  return browserOpenPage(e, true, "list");
}

// --- Drawing ------------------------------------------------------------------------------

void App::drawBrowserTitle(Surface& s) const {
  const BrowserData& b = browser();
  if (!b.page || !webPage().open) return;
  const chrome::TitleRow row = titleRow();
  const Font& bold = row.bold ? *row.bold : fonts::kBold;
  // Back: a chevron, as Datebook's arrows are drawn.
  const Rect a = browserBackRect();
  const float cy = a.y + a.h / 2.0f;
  const float chevron[] = {a.x + 28.0f, cy - 10, a.x + 18.0f, cy, a.x + 28.0f, cy + 10};
  s.polyline(chevron, 3, 3, kBlack);
  // Save: a ribbon, filled once Saved, where it stays as the place grows.
  const Rect sv = browserSaveRect();
  const float x0 = sv.x + (sv.w - kRibbonW) / 2.0f, x1 = x0 + kRibbonW, xm = x0 + kRibbonW / 2.0f;
  const float y0 = sv.y + (sv.h - kRibbonH) / 2.0f, y1 = y0 + kRibbonH, yn = y1 - kRibbonNotch;
  if (browserSaved()) {
    s.fill({static_cast<int>(x0), static_cast<int>(y0), kRibbonW, kRibbonH - kRibbonNotch}, kBlack);
    s.fillTriangle(x0, yn, x0, y1, xm, yn, kBlack);
    s.fillTriangle(x1, yn, x1, y1, xm, yn, kBlack);
  } else {
    const float ribbon[] = {x0 + 1, y0 + 1, x1 - 1, y0 + 1, x1 - 1, y1 - 1, xm, yn, x0 + 1, y1 - 1, x0 + 1, y0 + 1};
    s.polyline(ribbon, 6, 2, kBlack);
  }
  // The page's title, cut to end before Save.
  const std::string place = readerPageText();
  const std::string t = fitted(bold, webPage().current.title, sv.x - kTitleX - kTitleCountGap / 3);
  s.text(bold, kTitleX, row.textTop, t.c_str(), kBlack);
  if (!place.empty()) chrome::titleValue(s, place.c_str(), area(), row);
}

void App::drawBrowser(Surface& s) const {
  const BrowserData& b = browser();
  const LineLayout l = layout();
  if (b.page && webPage().open) {
    drawReaderPage(s);
  } else {
    const int list = static_cast<int>(b.shown);
    const std::vector<web::ListEntry>& entries = b.entries[list];
    if (!b.cardReady) {
      const CardWords& w = cardWords();
      drawEmptyList(s, actionBarTop(), w.what, w.then);
    } else if (entries.empty()) {
      static const char* const kWhat[kBrowserLists] = {"No pages yet", "No saved pages", "No bookmarks",
                                                       "No unread articles"};
      static const char* const kThen[kBrowserLists] = {
          "Tap Go to… and type an address.", "To keep a page, choose Save Page in its Page menu.",
          "To add one, choose Add Bookmark in a page's Page menu.",
          "Tap Refresh to get them from Instapaper."};
      drawEmptyList(s, actionBarTop(), kWhat[list], kThen[list]);
    }
    const fonts::Family& fam = fonts::family(readerFont());
    const Font& body = *fam.standard;
    const int rows = browserRowsPerPage(), first = browserCurrentPage() * rows, rowH = l.rowH();
    const int textInset = (rowH - body.lineHeight) / 2 - 1;
    const int width = area().w - l.px(kRowX) - kRowRight;
    for (int k = 0; k < rows && first + k < static_cast<int>(entries.size()); ++k) {
      const int top = browserListTop() + k * rowH;
      const std::string label = fitted(body, web::entryLabel(entries[static_cast<size_t>(first + k)]), width);
      s.text(body, l.px(kRowX), top + textInset, label.c_str(), kBlack);
    }
    chrome::actionButton(s, browserGoButton(), kGoLabel[0]);
    if (b.shown == BrowserList::Instapaper) chrome::actionButton(s, browserRefreshButton(), kGoLabel[1]);
  }
  if (b.fetching) {
    // Over the foot: what stood there stays put under it.
    const Rect st = browserStatusRect();
    s.fill(st, kWhite);
    s.fill({st.x, st.y, st.w, 2}, kBlack);
    const Rect cancel = browserCancelButton();
    const Font& f = fonts::kStandard;
    const int x = l.px(16);
    const std::string text = fitted(f, browserStatusText(), cancel.x - x - l.px(16));
    s.text(f, x, cancel.y + (cancel.h - f.lineHeight) / 2, text.c_str(), kBlack);
    chrome::actionButton(s, cancel, kCancelLabel[0]);
  }
}

// --- Go to… ---------------------------------------------------------------------------------

Refresh App::openWebAddress() {
  BrowserData& b = browser();
  b.address.clear();
  if (!kbOpen_) {
    setKeyboardOpen(true);
    webKbOpened_ = true;
  }
  kbLayout_ = lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  overlay_ = Overlay::WebAddress;
  log("ui: dialog open name=web_address");
  return Refresh::Fast;
}

Rect App::webAddressRect() const {
  const Size a = area();
  const LineLayout l = layout();
  const int w = std::min(l.px(kAddressW), a.w - 16), h = l.dialogH(kAddressH, 16);
  const int x = (a.w - w) / 2;
  if (turned(orientation())) return {x, std::max(4, (a.h - h) / 2), w, h};
  const int bottom = kbBelow() ? kbRuleY() - 8 : dialogFoot();
  return {x, std::max(4, bottom - h), w, h};
}

Rect App::webAddressField() const {
  const chrome::DialogBox d = {webAddressRect(), layout()};
  return {d.x(16), d.y(kAddressFieldTop), d.r.w - 2 * d.type.px(16), d.type.tapH(56)};
}

Rect App::webAddressButton(int i) const {
  static constexpr int kW[2] = {124, 140};
  static const char* const kLabels[2] = {"Go", "Cancel"};
  return chrome::DialogBox{webAddressRect(), layout()}.button(kW, kLabels, i, 16, 16);
}

Refresh App::tapWebAddress(int x, int y) {
  if (kbBelow() && y >= kbRuleY()) {
    const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY(), false);  // no Hide
    return k ? webAddressKey(*k) : Refresh::None;
  }
  if (webAddressButton(0).contains(x, y)) return webAddressGo();
  if (webAddressButton(1).contains(x, y)) {
    log("ui: dialog cancel name=web_address");
    return closeWebAddress();
  }
  return Refresh::None;  // modal
}

Refresh App::webAddressKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  std::string& text = browser().address;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // the dialog's keyboard has none (App::kbHasHide())
      return modeKey(k);
    case KeyKind::Return:
      log("ui: kb key=return");
      return webAddressGo();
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
      // An address may carry a token: never logged.
      log("ui: kb key=*");
      if (text.size() >= net::kWebMaxUrlBytes - 8) {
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

Refresh App::webAddressGo() {
  std::string url;
  if (browser().address.empty()) return Refresh::None;
  if (!addressOf(browser().address, url)) {
    log("ui: dialog ok name=web_address valid=0");
    closeWebAddress();
    WebFetchEnd no;
    no.reason = "url";
    browserFailed(no);
    return Refresh::Fast;
  }
  log("ui: dialog ok name=web_address valid=1");
  const Refresh closed = closeWebAddress();
  return moreRefresh(closed, browserFetch(url, "address"));
}

Refresh App::closeWebAddress() {
  browser().address.clear();
  if (webKbOpened_) {
    webKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::None;
  return closeRefresh();
}

void App::drawWebAddress(Surface& s) const {
  const Rect r = webAddressRect();
  const chrome::DialogBox d = {r, layout()};
  chrome::dialogFrame(s, r, "Go to", d.type);
  s.text(fonts::kStandard, d.x(16), d.y(kAddressLabelTop), "The page's address:", kBlack);
  const Rect f = webAddressField();
  s.strokeRoundRect(f.x, f.y, f.w, f.h, Corners::all(6), 3, s.gray() ? kDark : kBlack);
  const std::string shown = tail(fonts::kStandard, browser().address, f.w - 40);
  const int top = f.y + (f.h - fonts::kStandard.lineHeight) / 2;
  const int end = s.text(fonts::kStandard, f.x + 16, top, shown.c_str(), kBlack);
  s.fill({end + 2, top + 2, 2, fonts::kStandard.lineHeight - 4}, kBlack);
  chrome::commandButton(s, webAddressButton(0), "Go", true, d.type);
  chrome::commandButton(s, webAddressButton(1), "Cancel", false, d.type);
}

// --- `web open` ------------------------------------------------------------------------------

Refresh App::openWebPage(const std::string& name, uint32_t nowMs, bool& found) {
  found = false;
  uint64_t bytes = 0;
  if (!webPages_ || !web::isPageName(name) || !webPages_->size(name, bytes)) return Refresh::None;  // the caller says
  found = true;
  if (asleep_) return Refresh::None;
  if (overlay_ == Overlay::Busy) {
    log("ui: reader web open refused reason=busy");
    return Refresh::None;
  }
  nowMs_ = nowMs;
  Refresh shown = Refresh::None;
  {
    const UseFont use(*this, screenFont());
    if (screen_ != Screen::Browser || overlay_ != Overlay::None) shown = goHome();
  }
  if (screen_ != Screen::Browser) {
    const UseFont use(*this, screenFont());
    shown = moreRefresh(shown, openApp(AppId::Browser));
  }
  const UseFont use(*this, screenFont());
  web::ListEntry e;
  e.name = name;
  const int k = web::findPage(browser().entries[0], name);
  if (k >= 0) e = browser().entries[0][static_cast<size_t>(k)];
  shown = moreRefresh(shown, browserOpenPage(e, true, "serial"));
  return noteRefresh(moreRefresh(shown, Refresh::Fast));
}

}  // namespace ui
