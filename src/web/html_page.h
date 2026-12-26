// A fetched web page as the Reader reads it (docs/web.md, "Reading a
// page"): HTML, however it is written, into the same blocks an EPUB's
// chapter gives (book/epub.h), with the page's links kept beside them and
// its title. No layout, no CSS, no scripts, no pictures. Original code for
// this project. Pure C++.
//
// What it does, in order:
//   - The charset: the Content-Type's, else a <meta> one, else UTF-8.
//     UTF-8, Windows-1252, ISO-8859-1 (read as Windows-1252, as browsers
//     do), ISO-8859-15 and US-ASCII are decoded; any other is read as UTF-8
//     with a byte that is not UTF-8 taken as Windows-1252, and said so
//     (PageInfo::decodedAs "utf-8", charsetKnown false).
//   - Tag soup: script, style, textarea and title read as raw text, to
//     their end tag; void elements (br, img, input, ...) need no end tag;
//     an end tag that closes nothing open is ignored; an unclosed one ends
//     with its block. Entities: XML's, HTML 4's, the HTML 5 names pages use,
//     and the old ones written without their ';' (&amp &nbsp &copy ...).
//   - The article, cheaply: the page's <main> (or role="main") when it
//     holds at least a fifth of the page's text; else its largest
//     <article> when that holds half of all its articles' text and a fifth
//     of the page's; else the whole body. Inside, navigation, asides,
//     footers, forms and controls are dropped (and the site's <header>,
//     when it is the whole body). A page that loses three quarters of its
//     text that way (a list of links in a <nav>, a page wrapped in a
//     <form>) is read again whole, with only scripts, styles and controls
//     dropped. A link list page so comes through as its list.
//   - Blocks as book::parseChapter() makes them: headings, paragraphs and
//     list items (with their markers), table rows a block each with their
//     cells a space apart, block quotes, <pre> as written, <br> kept. A
//     <p> or <div> inside a link does not end its block, so a link that
//     wraps a block or two reads as one run.
//   - Links: every <a href> whose text is not empty and whose address
//     resolves (against <base href>, else the page's own URL) to an http or
//     https URL of at most net::kWebMaxUrlBytes, without its #fragment. A
//     link to a place in the same page, javascript:, mailto: and the like
//     are not kept (PageInfo::linksDropped counts them).
//   - Characters the fonts lack: the many Unicode spaces as a space, the
//     hyphens as '-', invisible marks dropped; anything else is left for
//     the fonts, which draw a Latin letter they lack as its base letter
//     and the rest as the empty box (docs/fonts.md).
//
// Memory: the chapter's text, its blocks and the links, in bulk memory.
// The text is cut at kMaxPageText, with a line saying so.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "../book/epub.h"
#include "../store/memory.h"

namespace web {

// The most bytes a page's file may have to be read: step 1's cap on a
// fetched body (net::kWebMaxBodyBytes).
constexpr size_t kMaxPageBytes = 2 * 1024 * 1024;
// The most bytes of text a page gives, and links it keeps.
constexpr size_t kMaxPageText = 2 * 1024 * 1024;
constexpr size_t kMaxPageLinks = 5000;

// A link: bytes [start, start + len) of the chapter's text, and its URL,
// bytes [url, url + urlLen) of PageLinks::urls.
struct PageLink {
  uint32_t start = 0, len = 0;
  uint32_t url = 0;
  uint16_t urlLen = 0;
};

// The links of a page, in the order of their text.
struct PageLinks {
  store::Text urls;
  store::List<PageLink> list;
  size_t size() const { return list.size(); }
  std::string_view url(size_t i) const {
    return std::string_view(urls.data() + list[i].url, list[i].urlLen);
  }
  void clear() {
    urls.clear();
    list.clear();
  }
};

struct PageInfo {
  std::string title;           // <title>, else the first heading; may be empty
  std::string charset;         // as declared, lower case; "" for none
  const char* decodedAs = "utf-8";  // "utf-8", "windows-1252" or "iso-8859-15"
  bool charsetKnown = true;    // false: declared, and not one decoded here
  const char* extract = "body";  // "main", "article", "body" or "all"
  uint32_t linksDropped = 0;   // <a href> not kept (above)
  uint32_t textBytes = 0;      // the page's visible text, before extraction
  bool cut = false;            // the text was cut at kMaxPageText
};

// Reads `html` into `out` and `links`. `pageUrl` is the URL the page came
// from, after redirects, for its relative links ("" for none: only
// absolute ones are kept); `contentType` the Content-Type it came with
// ("" for none). A page with no text gets one paragraph saying so.
void parsePage(std::string_view html, std::string_view pageUrl, std::string_view contentType, book::Chapter& out,
               PageLinks& links, PageInfo& info);

// Only the title (<title>, decoded, spaces collapsed), from the page's
// first 64 KB: what a fetch keeps beside the page, without reading it all.
std::string pageTitle(std::string_view html, std::string_view contentType);

// The charset parameter of a Content-Type, lower case: "utf-8" from
// "text/html; charset=UTF-8". "" for none.
std::string charsetOf(std::string_view contentType);

}  // namespace web
