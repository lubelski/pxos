// Where a web page's links are on a Reader page (docs/web.md): a box for
// each piece of a link's text on the page's lines, one for each line a
// link wraps onto. The page draws a line under each box's text; a tap will
// be hit-tested against them (the boxes are as tall as the line). Pure C++.
#pragma once

#include <cstdint>
#include <vector>

#include "../book/epub.h"
#include "../web/html_page.h"
#include "font.h"
#include "gfx.h"
#include "reader_layout.h"

namespace ui {

struct ReaderLinkBox {
  Rect box;           // the link's text on one line, the line's height tall
  int underline = 0;  // the underline's y
  uint32_t link = 0;  // its index in web::PageLinks
};

// The boxes for page `page` of `pages`, laid out from `c` with fonts
// `body` and `bold` and first-line indent `indent`, in a text area whose
// top left is (`x`, `y`) and width `w` (a column's, in columns). Lines in
// a chapter's opening heading, drawn at twice the bold's size, get none.
void readerLinkBoxes(const book::Chapter& c, const web::PageLinks& links, const ReaderPages& pages, int page,
                     const Font& body, const Font& bold, int indent, int x, int y, int w,
                     std::vector<ReaderLinkBox>& out);

// The link at (`px`, `py`), or -1: the box it is in, or failing that the
// nearest box within `slop` px, so a finger a little off still finds it.
int readerLinkAt(const std::vector<ReaderLinkBox>& boxes, int px, int py, int slop);

}  // namespace ui
