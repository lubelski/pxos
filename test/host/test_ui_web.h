// A web page in the Reader (app_reader_web.cpp, docs/web.md): `web open`
// shows a page fetched to the card in the Reader's page view, its links
// underlined and found where they are drawn. Included by test_ui.cpp,
// after test_ui_reader.h. The pages are test/host/web_pages.h's.
#pragma once

#include "../../src/web/web_pages.h"
#include "web_pages.h"

#include <set>

namespace {

// The model card with pages in /pxos/web/, each with its sidecar.
struct WebCard : ReaderCard {
  web::CardPages pages{card, lock, [this] { return ready; }};
  void addPage(const std::string& name, const char* html, size_t len, const std::string& url) {
    card.folders.insert("/pxos/web");
    card.files["/pxos/web/" + name] = std::vector<uint8_t>(html, html + len);
    web::PageMeta m{url, url, "text/html; charset=utf-8", web::pageTitle({html, len}, "text/html"), len};
    const std::string meta = web::metaText(m);
    card.files["/pxos/web/" + name + ".meta"] = std::vector<uint8_t>(meta.begin(), meta.end());
  }
};

constexpr const char* kLinksPage = "pages.example.test-links.html";
constexpr const char* kLampsPage = "pages.example.test-lamps.html";

// The page's pixel at (x, y), drawn in Mono.
uint8_t shownAt(const App& app, uint32_t t, int x, int y) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  app.draw(s, t);
  return s.at(x, y);
}

void test_reader_web_page() {
  WebCard wc;
  wc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  wc.addPage(kLinksPage, web_pages::kLinks, web_pages::kLinksBytes, "https://pages.example.test/links");
  wc.addPage(kLampsPage, web_pages::kLamps, web_pages::kLampsBytes, "https://pages.example.test/lamps");
  Rig r;
  r.app.setBooks(&wc.books);
  setReaderPref(r, 0, 1);  // Classic, whatever the default font
  setReaderPref(r, 1, 0);  // Full screen Off: the title row shows the page's title
  setReaderPref(r, 5, 1);  // Side keys Off
  bool found = true;
  // No pages given: none opens.
  CHECK(r.app.openWebPage(kLinksPage, r.t += 1000, found) == Refresh::None && !found);
  r.app.setWebPages(&wc.pages);
  CHECK(r.app.openWebPage("missing.html", r.t += 1000, found) == Refresh::None && !found);
  CHECK(r.app.openWebPage("../books/lamp-keeper.epub", r.t += 1000, found) == Refresh::None && !found);
  CHECK(r.at("screen=launcher"));

  // The link list page: its entries, each with its two links underlined.
  logLines.clear();
  CHECK(r.app.openWebPage(kLinksPage, r.t += 1000, found) != Refresh::None && found);
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(logged("ui: open app=Reader"));
  CHECK(logged("ui: reader web open name=pages.example.test-links.html bytes=") && logged(" meta=1"));
  CHECK(logged("ui: reader web page name=pages.example.test-links.html bytes=") && logged(" blocks=11 links=16 ") &&
        logged(" extract=body charset=utf-8 decoded=utf-8 known=1 cut=0 ") && logged(" result=none"));
  CHECK(r.app.webPageTitle() == "Placeholder News \xE2\x80\x93 newest first");
  std::vector<App::WebLinkShown> shown = r.app.webLinksShown();
  renderBoth(r.app, r.t, "reader-web-links");
  // Every link on one page or the next: a box for each line of its text.
  std::set<uint32_t> seen;
  for (const App::WebLinkShown& l : shown) seen.insert(l.link);
  for (int page = 1; page < pageOf(r).second; ++page) {
    r.tap(400, 400);
    for (const App::WebLinkShown& l : r.app.webLinksShown()) seen.insert(l.link);
  }
  CHECK(seen.size() == 16 && *seen.begin() == 0 && *seen.rbegin() == 15);
  if (shown.size() >= 2) {
    CHECK(shown[0].url == "https://pages.example.test/item?id=101");
    CHECK(shown[1].url == "https://blog.example.test/2026/tide-tables");
    // The counts and the title share a line: the title starts right of the counts.
    CHECK(shown[1].box.y == shown[0].box.y && shown[1].box.x > shown[0].box.right());
    // Each box inside the page's text, none over another on its page.
    const Rect page = r.app.screenAreaRect();
    const std::vector<App::WebLinkShown> last = r.app.webLinksShown();
    for (size_t i = 0; i < last.size(); ++i) {
      CHECK(last[i].box.x >= 0 && last[i].box.right() <= page.w && last[i].box.w > 0 && last[i].box.h > 20);
      for (size_t k = i + 1; k < last.size(); ++k) {
        const Rect& a = last[i].box;
        const Rect& b = last[k].box;
        CHECK(a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y);
      }
    }
  }

  // An article: its links in its text, the site's menu and sidebar gone.
  logLines.clear();
  CHECK(r.app.openWebPage(kLampsPage, r.t += 1000, found) != Refresh::None && found);
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(logged(" links=3 ") && logged(" extract=main "));
  CHECK(r.app.webPageTitle().rfind("A short history", 0) == 0);
  shown = r.app.webLinksShown();
  CHECK(!shown.empty() && shown[0].url == "https://pages.example.test/notes/fires.html");
  if (!shown.empty()) {
    // Its underline: inked under the link's text, two below the baseline,
    // the full width of the text, not past it.
    const Rect b = shown[0].box;
    const int under = b.y + fonts::family(FontFamily::Classic).standard->ascent + 2;
    int inked = 0;
    for (int x = b.x; x < b.right(); ++x) inked += shownAt(r.app, r.t, x, under) == kBlack;
    CHECK(inked == b.w);
    CHECK(shownAt(r.app, r.t, b.right() + 1, under) == kWhite || shownAt(r.app, r.t, b.right() + 2, under) == kWhite);
  }
  renderBoth(r.app, r.t, "reader-web-article");
  // Dark: the underline in the page's ink.
  setReaderPref(r, 7, 1);
  renderBoth(r.app, r.t, "reader-web-article-dark");
  setReaderPref(r, 7, 0);

  // Its pages turn as a book's; its Contents is the one page.
  const int pages = pageOf(r).second;
  CHECK(pages >= 1);
  r.tap(400, 400);
  CHECK(pages == 1 || r.at("screen=reader:page page=2/"));

  // Home and back: still the page (it keeps no place, and was not a book's).
  r.app.devHome(r.t += 1000);
  CHECK(r.at("screen=launcher"));
  r.app.devOpenApp("reader", r.t += 1000, found);
  CHECK(r.at("screen=reader:page") && r.app.webPageTitle().rfind("A short history", 0) == 0);
  CHECK(!r.app.webLinksShown().empty() || pages > 1);

  // A page too large to open, and one gone from the card: said on the page.
  wc.card.files["/pxos/web/huge.html"] = std::vector<uint8_t>(web::kMaxPageBytes + 1, 'x');
  logLines.clear();
  CHECK(r.app.openWebPage("huge.html", r.t += 1000, found) != Refresh::None && found);
  CHECK(logged("ui: reader web open name=huge.html bytes=2097153 meta=0"));
  CHECK(logged(" result=too_large") && r.at("screen=reader:page"));
  CHECK(r.app.webLinksShown().empty());

  // The library: books only, and the page closed on the way.
  CHECK(r.app.openWebPage(kLinksPage, r.t += 1000, found) != Refresh::None);
  logLines.clear();
  r.menuTap();
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(logged("ui: reader web close name=pages.example.test-links.html"));
  CHECK(logged("ui: reader view=library why=menu") && logged("ui: reader list books=1"));
  CHECK(r.app.webPageTitle().empty() && r.app.webLinksShown().empty());
  // A book opened after: a book, as ever.
  tapBook(r, 0);
  CHECK(r.at("screen=reader:page") && logged("ui: reader open book=") && r.app.webLinksShown().empty());
}

}  // namespace
