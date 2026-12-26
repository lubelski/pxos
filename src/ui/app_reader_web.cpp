// A web page in the Reader's page view (docs/web.md): a page kept on the
// card, which the Browser opens (app_browser.cpp), read as one chapter,
// its links underlined.
#include <algorithm>
#include <cstring>

#include "../net/web_fetch.h"
#include "../web/web_pages.h"
#include "app.h"

namespace ui {

int App::readerSpines() const {
  const ReaderData& r = reader();
  return r.web ? 1 : r.book.spineCount();
}

void App::readerLoadWebPage() const {
  ReaderData& r = reader();
  r.chapter.clear();
  r.links.clear();
  r.webInfo = web::PageInfo{};
  r.chapterSpine = r.spine;
  r.pagesSpine = -1;
  const uint32_t began = webPages_ ? webPages_->nowMs() : 0;
  const char* result = "none";
  if (!webPages_) {
    result = "no_card";
  } else {
    store::Text html;
    result = webPages_->read(r.webName, html, web::kMaxPageBytes);
    // The text is never longer than the page; asked for first, so a page
    // too big for what is left fails here and not in the middle.
    void* room = std::strcmp(result, "none") == 0 ? store::bulkAlloc(html.size() + 1) : nullptr;
    if (std::strcmp(result, "none") == 0 && !room) result = "no_memory";
    if (room) {
      store::bulkFree(room);
      web::parsePage(std::string_view(html.data(), html.size()), r.webUrl, r.webType, r.chapter, r.links,
                     r.webInfo);
    }
  }
  if (std::strcmp(result, "too_large") == 0) {
    r.chapterError = "This page is larger than 2 MB, the most the Browser opens.";
  } else if (std::strcmp(result, "no_memory") == 0) {
    r.chapterError = "There is not enough memory to open this page.";
  } else if (std::strcmp(result, "none") != 0) {
    r.chapterError = "This page could not be read from the card.";
  }
  if (!r.chapterError.empty()) {
    r.chapter.clear();
    r.links.clear();
  }
  const web::PageInfo& i = r.webInfo;
  log("ui: reader web page name=%s bytes=%llu text=%u blocks=%u links=%u links_dropped=%lu extract=%s charset=%s "
      "decoded=%s known=%d cut=%d ms=%lu result=%s",
      r.webName.c_str(), static_cast<unsigned long long>(r.webBytes), static_cast<unsigned>(r.chapter.text.size()),
      static_cast<unsigned>(r.chapter.blocks.size()), static_cast<unsigned>(r.links.size()),
      static_cast<unsigned long>(i.linksDropped), i.extract, i.charset.empty() ? "none" : i.charset.c_str(),
      i.decodedAs, i.charsetKnown ? 1 : 0, i.cut ? 1 : 0,
      static_cast<unsigned long>(webPages_ ? webPages_->nowMs() - began : 0), result);
  if (heapProbe_) heapProbe_("reader_chapter");
}

void App::readerLinkBoxesShown(std::vector<ReaderLinkBox>& out) const {
  out.clear();
  const ReaderData& r = reader();
  if (!r.open || !r.web || !readerOnPage()) return;
  const ReaderPages& p = readerPages();
  if (!r.chapterError.empty()) return;
  const fonts::Family& fam = fonts::family(readerFont());
  const Rect tr = readerTextRect();
  readerLinkBoxes(r.chapter, r.links, p, p.pageOf(r.offset), *fam.standard, *fam.bold, r.pagesIndent, tr.x, tr.y,
                  tr.w, out);
}

std::vector<App::WebLinkShown> App::webLinksShown() const {
  std::vector<ReaderLinkBox> boxes;
  readerLinkBoxesShown(boxes);
  std::vector<WebLinkShown> out;
  for (const ReaderLinkBox& b : boxes) out.push_back({b.box, std::string(reader().links.url(b.link)), b.link});
  return out;
}

std::string App::webPageTitle() const {
  const ReaderData& r = reader();
  return r.open && r.web ? r.current.title : std::string();
}

}  // namespace ui
