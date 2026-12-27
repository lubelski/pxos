// The Reader's library (docs/reader.md#the-library): the books on the card
// as covers, in one of three orders. A cover is the book's picture where it
// has one that reads (docs/reader.md#covers), else one drawn with its title
// and author.
#include <algorithm>
#include <cctype>
#include <cstring>

#include "../picture/draw.h"
#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

constexpr const char* kPutBooks = "Put .epub files in the folder pxos/books on the card.";

// The orders, in the Reader's state by their numbers.
enum class Order : uint8_t { Recent, Title, Author };
constexpr const char* kOrders[] = {"Recent", "Title", "Author"};
constexpr const char* kOrderLogNames[] = {"recent", "title", "author"};

// The covers, at Classic's line: their size, the room under the title row
// and between two rows of them.
constexpr int kCoverW = 195, kCoverH = 291, kGridTop = 24, kGridGap = 27;
// In pixels: the least room between two covers, across and down; the
// shadow; and the area's right, where the scroll bar is.
constexpr int kLeastAcross = 8, kLeastDown = 10, kShadow = 4, kScrollRoom = 30;
// In a cover, its border, 1 px but on the spine's side; and at Classic's
// line: how far in its text is from the left, and from both sides; where
// its title starts; the rule under that, and the room above and below it;
// the author's foot, above the cover's; and the progress bar's place.
constexpr int kBorder = 1, kSpine = 3;
constexpr int kTextX = 12, kTextIn = 21, kTitleTop = 33, kRuleW = 42, kRuleH = 2, kRuleRoom = 12, kAuthorFoot = 45;
constexpr int kBarX = 21, kBarIn = 39, kBarFoot = 27;
constexpr int kBarThick = 5, kAuthorLines = 2;
// Over a picture, the progress bar's white plate reaches this far past it.
constexpr int kBarPlate = 4;

// A before b, A to Z, ignoring case (ASCII): less than 0, 0, or more.
int compared(const std::string& a, const std::string& b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const int ca = std::tolower(static_cast<unsigned char>(a[i]));
    const int cb = std::tolower(static_cast<unsigned char>(b[i]));
    if (ca != cb) return ca - cb;
  }
  return a.size() < b.size() ? -1 : a.size() > b.size() ? 1 : 0;
}

// A drawn cover's title and author, inside the frame at `r`.
void drawCoverText(Surface& s, const Rect& r, const LineLayout& l, const Font& body, const Font& bold,
                   const ReaderShelfBook& book) {
  const int x = r.x + l.px(kTextX), w = r.w - l.px(kTextIn);
  // The author from the foot up, then the title in what is left.
  const std::vector<std::string> author = wrapLines(body, book.author, w, kAuthorLines);
  const int authorTop = r.bottom() - l.px(kAuthorFoot) - l.line * static_cast<int>(author.size());
  const int titleTop = r.y + l.px(kTitleTop);
  const int most = std::max(1, (authorTop - 2 * l.px(kRuleRoom) - kRuleH - titleTop) / l.line);
  int y = titleTop;
  for (const std::string& line : wrapLines(bold, book.title, w, most)) {
    s.textCentered(bold, x, w, y, line.c_str(), kBlack);
    y += l.line;
  }
  const int rule = l.px(kRuleW);
  s.fill({x + (w - rule) / 2, y + l.px(kRuleRoom), rule, kRuleH}, kBlack);
  y = authorTop;
  for (const std::string& line : author) {
    s.textCentered(body, x, w, y, line.c_str(), kBlack);
    y += l.line;
  }
}

// Inside a cover's frame, where its picture goes.
Rect coverInside(const Rect& r) { return {r.x + kSpine, r.y + kBorder, r.w - kSpine - kBorder, r.h - 2 * kBorder}; }

// One book's cover, at `r`: its picture `pic`, or drawn when null; `far`
// is how far into it reading is, of kReaderWhole, or 0 for a book not
// begun. The frame, spine and shadow are the same either way, so a picture
// that arrives moves nothing.
void drawCover(Surface& s, const Rect& r, const LineLayout& l, const Font& body, const Font& bold,
               const ReaderShelfBook& book, uint16_t far, const picture::Bitmap* pic) {
  if (chrome::dark()) {
    // Dark: no shadow.
  } else if (s.gray()) {
    s.softShadow(r.x, r.y, r.w, r.h, 0, 1, 2, kShadow, 0.3f);
  } else {
    s.checker({r.right(), r.y + kShadow, kShadow, r.h - kShadow}, kBlack, kWhite);
    s.checker({r.x + kShadow, r.bottom(), r.w, kShadow}, kBlack, kWhite);
  }
  s.fill(r, kBlack);
  const Rect inside = coverInside(r);
  const Rect bar = {r.x + l.px(kBarX), r.bottom() - l.px(kBarFoot), r.w - l.px(kBarIn), kBarThick};
  if (pic) {
    // Drawn turned in dark mode, which turns the screen over at the end
    // (App::darkRect()), so it shows as it is, not as its negative. No
    // title over it: the picture has its own.
    picture::draw(s, *pic, inside.x, inside.y, chrome::dark());
    if (far != 0) s.fill({bar.x - kBarPlate, bar.y - kBarPlate, bar.w + 2 * kBarPlate, bar.h + 2 * kBarPlate}, kWhite);
  } else {
    s.fill(inside, kWhite);
    drawCoverText(s, r, l, body, bold, book);
  }
  if (far == 0) return;
  // A line, thick as far as the reader is, where that is known: a square
  // of it at the least.
  s.fill({bar.x, bar.y + kBarThick / 2, bar.w, 1}, kBlack);
  if (far <= kReaderWhole) s.fill({bar.x, bar.y, std::max(kBarThick, bar.w * far / kReaderWhole), bar.h}, kBlack);
}

}  // namespace

// --- The order ------------------------------------------------------------------------

const char* const* App::readerOrders(int& count) const {
  count = static_cast<int>(sizeof(kOrders) / sizeof(kOrders[0]));
  return kOrders;
}

void App::readerChooseOrder(int order) {
  if (order == readerOrder()) return;
  setReaderOrder(order);
  readerListPage_ = 0;
  readerSort();
  log("ui: reader order=%s", kOrderLogNames[order]);
}

void App::readerSort() {
  ReaderData& r = reader();
  const Order order = static_cast<Order>(readerOrder());
  std::stable_sort(r.shelf.begin(), r.shelf.end(), [&](const ReaderShelfBook& a, const ReaderShelfBook& b) {
    if (order == Order::Recent) {
      // As the places keep them, and then the books never opened.
      const int sa = r.places.since(a.key), sb = r.places.since(b.key);
      if (sa != sb) return sa < sb;
    }
    if (order == Order::Author) {
      // Those with none last.
      if (a.author.empty() != b.author.empty()) return b.author.empty();
      if (const int c = compared(a.author, b.author)) return c < 0;
    }
    return compared(a.title, b.title) < 0;
  });
}

// --- The grid -------------------------------------------------------------------------

App::ReaderGrid App::readerGrid() const {
  const LineLayout l = layout();
  ReaderGrid g;
  g.w = l.px(kCoverW);
  g.h = l.px(kCoverH);
  const int across = area().w - kScrollRoom;
  g.cols = std::max(1, (across - kLeastAcross) / (g.w + kLeastAcross));
  const int gap = (across - g.cols * g.w) / (g.cols + 1);
  g.x = gap;
  g.dx = g.w + gap;
  g.y = l.titleH() + l.px(kGridTop);
  const int down = contentBottom() - 2 * kShadow - g.y;  // the shadow, and as much under it
  g.rows = std::max(1, (down + kLeastDown) / (g.h + kLeastDown));
  g.dy = g.h + (g.rows > 1 ? std::min(l.px(kGridGap), (down - g.rows * g.h) / (g.rows - 1)) : 0);
  return g;
}

uint32_t App::readerBookAt(int i) const {
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Library) return 0;
  const UseFont use(*this, screenFont());
  if (i < 0 || i >= readerRowsPerPage()) return 0;
  const size_t k = static_cast<size_t>(readerCurrentPage() * readerRowsPerPage() + i);
  return k < reader().shelf.size() ? reader().shelf[k].key : 0;
}

Rect App::readerBookRect(int i) const {
  if (readerBookAt(i) == 0) return {0, 0, 0, 0};
  const UseFont use(*this, screenFont());
  return readerGrid().at(i);
}

Refresh App::tapReaderLibrary(int x, int y) {
  const ReaderGrid g = readerGrid();
  ReaderData& r = reader();
  for (int k = 0; k < g.perPage(); ++k) {
    const size_t i = static_cast<size_t>(readerCurrentPage() * g.perPage() + k);
    if (i >= r.shelf.size()) break;
    if (!g.at(k).contains(x, y)) continue;
    const ReaderShelfBook b = r.shelf[i];
    const ReaderKept* kept = r.places.find(b.key);
    readerOpenBook(b, kept ? kept->place : 0, "library");
    return Refresh::Fast;
  }
  return Refresh::None;
}

void App::drawReaderLibrary(Surface& s) const {
  const ReaderData& r = reader();
  if (r.shelf.empty()) {
    const CardWords& card = readerCard_ ? *readerCard_ : cardWords();
    drawEmptyList(s, contentBottom(), r.cardReady ? "No books" : card.what, r.cardReady ? kPutBooks : card.then);
    return;
  }
  const fonts::Family& f = fonts::family(readerFont());
  const LineLayout l = layout();
  const ReaderGrid g = readerGrid();
  // The pictures, at this font's size; only the page's are held.
  ReaderCovers& covers = reader().covers;
  int pw = 0, ph = 0;
  readerCoverSize(g, pw, ph);
  covers.setSize(pw, ph);
  std::vector<uint32_t> shown;
  const int first = readerCurrentPage() * g.perPage();
  for (int k = 0; k < g.perPage() && first + k < static_cast<int>(r.shelf.size()); ++k) {
    const ReaderShelfBook& b = r.shelf[static_cast<size_t>(first + k)];
    const ReaderKept* kept = r.places.find(b.key);
    const picture::Bitmap* pic = nullptr;
    if (books_) covers.look(*books_, b.key, pic);
    drawCover(s, g.at(k), l, *f.standard, *f.bold, b, kept ? kept->far : 0, pic);
    shown.push_back(b.key);
  }
  covers.keepOnly(shown);
}

// --- The covers' pictures -------------------------------------------------------------

void App::readerCoverSize(const ReaderGrid& g, int& w, int& h) const {
  const Rect inside = coverInside({0, 0, g.w, g.h});
  w = inside.w;
  h = inside.h;
}

static const char* coverKindName(CoverJob::Kind k) { return k == CoverJob::Kind::Sleep ? "sleep" : "library"; }

void App::cancelCover(const char* why, const CoverJob::Kind* kind) {
  const CoverJob* j = coverWork_.job();
  if (!j || coverWork_.cancelled() || (kind && j->kind != *kind)) return;
  coverWork_.cancel();
  if (j->kind == CoverJob::Kind::Text)
    log("ui: reader picture_job cancelled book=%08lx spine=%d n=%u why=%s", static_cast<unsigned long>(j->key),
        j->spine + 1, static_cast<unsigned>(j->n), why);
  else
    log("ui: reader cover_job cancelled book=%08lx kind=%s why=%s", static_cast<unsigned long>(j->key),
        coverKindName(j->kind), why);
}

void App::takeCover() {
  CoverResult done;
  if (!coverWork_.take(done)) return;
  if (done.job.kind == CoverJob::Kind::Text) {
    takeBookPicture(done);
    return;
  }
  const CoverJob& j = done.job;
  const CoverMade& m = done.made;
  if (m.is == CoverMade::Is::Stopped) {
    log("ui: reader cover_job stopped book=%08lx kind=%s ms=%lu", static_cast<unsigned long>(j.key),
        coverKindName(j.kind), static_cast<unsigned long>(m.ms));
    if (j.kind == CoverJob::Kind::Sleep) tookSleepCover(done);
    return;
  }
  if (j.kind == CoverJob::Kind::Sleep) {
    tookSleepCover(done);
    return;
  }
  // `ms` is the worker's time on it: opening the book, reading its
  // picture, making it and writing it to the cache.
  log("ui: reader cover book=%08lx is=%s source=%s format=%s result=%s size=%dx%d shrink=%d bytes=%lu box=%dx%d ms=%lu",
      static_cast<unsigned long>(j.key), coverMadeName(m.is), m.source, picture::formatName(m.format),
      picture::resultName(m.result), m.info.width, m.info.height, m.info.shrink, static_cast<unsigned long>(m.bytes),
      j.w, j.h, static_cast<unsigned long>(m.ms));
  ReaderCovers& covers = reader().covers;
  if (!covers.took(j.key, j.w, j.h, j.listing, m, std::move(done.pic), done.kept)) return;
  // A picture for the page shown is drawn when the page has all of its own.
  for (int i = 0; i < readerRowsPerPage(); ++i)
    if (readerBookAt(i) == j.key) covers.noteFresh();
}

Refresh App::readerCoverTick() {
  static constexpr CoverJob::Kind kLibrary = CoverJob::Kind::Library;
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Library || readerWaiting_) {
    cancelCover(screen_ != Screen::Reader ? "left" : readerWaiting_ ? "card" : "open", &kLibrary);
    coversQueuedMs_ = 0;
    return Refresh::None;
  }
  ReaderData& r = reader();
  if (!r.listed || !r.covers.listed() || !books_ || !books_->ready() || r.shelf.empty()) {
    cancelCover("card", &kLibrary);
    coversQueuedMs_ = 0;
    return Refresh::None;
  }
  const UseFont use(*this, screenFont());
  const ReaderGrid g = readerGrid();
  int pw = 0, ph = 0;
  readerCoverSize(g, pw, ph);
  r.covers.setSize(pw, ph);
  // The page's covers not made yet: the first handed to the worker when it
  // is free, the rest after it, one at a time.
  const CoverJob* j = coverWork_.job();
  const bool ours = j && j->kind == kLibrary && j->listing == r.covers.listing() && j->w == pw && j->h == ph;
  bool left = false, inHand = false;
  const int first = readerCurrentPage() * g.perPage();
  for (int k = 0; k < g.perPage() && first + k < static_cast<int>(r.shelf.size()); ++k) {
    const ReaderShelfBook& b = r.shelf[static_cast<size_t>(first + k)];
    const picture::Bitmap* pic = nullptr;
    if (r.covers.look(*books_, b.key, pic) != ReaderCovers::Look::Wanted) continue;
    left = true;
    if (ours && j->key == b.key) {
      inHand = true;
      continue;
    }
    if (coverWork_.busy()) continue;
    CoverJob job;
    job.file = b.file;
    job.key = b.key;
    job.w = pw;
    job.h = ph;
    job.listing = r.covers.listing();
    if (!coverWork_.start(*books_, std::move(job))) continue;
    log("ui: reader cover_job queued book=%08lx kind=library", static_cast<unsigned long>(b.key));
    if (coversQueuedMs_ == 0) coversQueuedMs_ = nowMs_ | 1;
    j = coverWork_.job();
    inHand = true;
  }
  // One no longer wanted here: another page, another font's size, or a
  // list made again since.
  if (j && j->kind == kLibrary && !inHand)
    cancelCover(j->listing != r.covers.listing() ? "card" : j->w != pw || j->h != ph ? "size" : "page", &kLibrary);
  if (left) return Refresh::None;
  // None of the page's left to make: drawn once, if any of them came as a
  // picture since the page was last drawn. A book with none looks as it did.
  const int fresh = r.covers.takeFresh();
  if (fresh > 0)
    log("ui: reader covers drawn page=%d pictures=%d waited_ms=%lu", readerCurrentPage() + 1, fresh,
        static_cast<unsigned long>(coversQueuedMs_ ? nowMs_ - coversQueuedMs_ : 0));
  coversQueuedMs_ = 0;
  return fresh > 0 ? Refresh::Fast : Refresh::None;
}

}  // namespace ui
