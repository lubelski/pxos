// The pictures in a book's text (docs/reader.md#pictures-in-the-text): each
// drawn in its box on the page, 1 bit, made from the book off the UI's loop
// by the cover's worker (reader_covers.h, CoverWork), handed out on the
// App's tick, and kept in the card's cache (reader_pictures.h); and a
// picture's view, on the whole screen in 4-level gray, after a tap on it.
#include <algorithm>
#include <cstring>

#include "../picture/draw.h"
#include "app.h"

namespace ui {

namespace {

// How long a page waits, from its first picture handed out, before the
// pictures that are in are drawn while others are still being made: a page
// of several is drawn once, not once each, unless they take long.
constexpr uint32_t kReaderPictureBudgetMs = 1500;

// The text of a picture's block, when it is alt text (not kNoAltText).
std::string altText(const book::Chapter& c, const ReaderLine& ln) {
  std::string alt(c.text.data() + ln.start, ln.end - ln.start);
  return alt == book::kNoAltText ? std::string() : alt;
}

}  // namespace

void App::drawReaderPicture(Surface& s, const ReaderLine& ln, const ReaderPicture& box, int x, int y,
                            uint8_t ink) const {
  ReaderData& r = reader();
  const Rect at = {x, y, box.w, box.h};
  const picture::Bitmap* pic = nullptr;
  ReaderPictures::Look look = ReaderPictures::Look::Wanted;
  if (books_) {
    r.pictures.setBook(*books_, r.current.key);
    look = r.pictures.look(*books_, r.chapter.source(box.picture), box.w, box.h, pic);
  }
  if (look == ReaderPictures::Look::Picture && pic) {
    // As itself on a dark page too: the system's Dark turns the whole
    // screen over after, so it is drawn turned to come out right.
    picture::draw(s, *pic, at.x, at.y, chrome::dark());
    return;
  }
  // Its frame, a pixel wide, until it is made; one that cannot be made
  // keeps it, with its alt text in it.
  s.fill({at.x, at.y, at.w, 1}, ink);
  s.fill({at.x, at.bottom() - 1, at.w, 1}, ink);
  s.fill({at.x, at.y, 1, at.h}, ink);
  s.fill({at.right() - 1, at.y, 1, at.h}, ink);
  if (look != ReaderPictures::Look::Bad) return;
  const std::string alt = altText(r.chapter, ln);
  const fonts::Family& fam = fonts::family(readerFont());
  const Font& f = *fam.standard;
  if (alt.empty() || at.h < f.lineHeight + 4 || at.w < 24) return;
  std::vector<TextLine> lines;
  wrapText(f, alt, at.w - 16, lines);
  const int pitch = r.pagesLine > 0 ? r.pagesLine : f.lineHeight;
  const int n = std::min<int>(static_cast<int>(lines.size()), std::max(1, (at.h - 8) / pitch));
  const int top = at.y + (at.h - n * pitch) / 2;
  const Rect clip = s.clip();
  s.setClip({at.x + 1, at.y + 1, at.w - 2, at.h - 2});
  for (int i = 0; i < n; ++i) {
    std::string line = alt.substr(static_cast<size_t>(lines[static_cast<size_t>(i)].start),
                                  static_cast<size_t>(lines[static_cast<size_t>(i)].end - lines[static_cast<size_t>(i)].start));
    while (!line.empty() && (line.back() == ' ' || line.back() == '\n')) line.pop_back();
    s.textCentered(f, at.x, at.w, top + i * pitch, line.c_str(), ink);
  }
  s.setClip(clip);
}

Rect App::readerPictureRect(int n) const {
  const ReaderData& r = reader();
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Page || !r.open || n < 0) return {0, 0, 0, 0};
  const UseFont use(*this, screenFont());
  const ReaderPages& p = readerPages();
  if (!r.chapterError.empty()) return {0, 0, 0, 0};
  const Rect tr = readerTextRect();
  const int page = p.pageOf(r.offset);
  int k = 0;
  for (uint32_t i = p.begin(page); i < p.end(page); ++i) {
    const ReaderLine& ln = p.lines[i];
    if (ln.kind != ReaderLineKind::Picture) continue;
    const ReaderPicture* box = p.pictureOf(i);
    if (!box || k++ != n) continue;
    return {tr.x + ln.column * p.columnStep + ln.x, tr.y + ln.y, box->w, box->h};
  }
  return {0, 0, 0, 0};
}

int App::readerPictureAt(int x, int y) const {
  for (int n = 0;; ++n) {
    const Rect b = readerPictureRect(n);
    if (b.w <= 0) return -1;
    if (b.contains(x, y)) {
      const ReaderPages& p = readerPages();
      const int page = p.pageOf(reader().offset);
      int k = 0;
      for (const ReaderPicture& box : p.pictures)
        if (box.line >= p.begin(page) && box.line < p.end(page) && k++ == n) return box.picture;
      return -1;
    }
  }
}

Refresh App::readerPictureTick() {
  static constexpr CoverJob::Kind kText = CoverJob::Kind::Text;
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Page) {
    cancelCover(screen_ != Screen::Reader ? "left" : "view", &kText);
    picturesQueuedMs_ = 0;
    return Refresh::None;
  }
  // The view over the page: the job in hand goes on, for the page under it.
  if (readerPicture_ >= 0) return Refresh::None;
  ReaderData& r = reader();
  if (!r.open || r.web || !books_ || !books_->ready()) {
    cancelCover(!r.open || r.web ? "left" : "card", &kText);
    picturesQueuedMs_ = 0;
    return Refresh::None;
  }
  const UseFont use(*this, screenFont());
  const ReaderPages& p = readerPages();
  r.pictures.setBook(*books_, r.current.key);
  const CoverJob* j = coverWork_.job();
  const bool ours = j && j->kind == kText && j->key == r.current.key && j->listing == r.pictures.generation();
  bool left = false, inHand = false;
  const int page = p.pageOf(r.offset);
  // The wait is the page's: another page starts its own.
  const uint32_t pageKey = static_cast<uint32_t>(r.spine) << 16 ^ static_cast<uint32_t>(page);
  if (pageKey != picturesPage_) {
    picturesPage_ = pageKey;
    picturesQueuedMs_ = 0;
  }
  // The page shown first: each of its pictures not made yet, the first
  // handed to the worker when it is free, the rest after it, one at a time.
  // With none of them left, the next page's first not in the cache (in
  // this chapter), ahead, to the cache only, so it is drawn whole when the
  // page is turned to.
  for (int pg = page; r.chapterError.empty() && !left && pg <= page + 1 && pg < p.pages(); ++pg) {
    const bool shown = pg == page;
    for (uint32_t i = p.begin(pg); i < p.end(pg); ++i) {
      const ReaderPicture* box = p.pictureOf(i);
      if (!box) continue;
      const std::string_view path = r.chapter.source(box->picture);
      const PictureKey key{picturePathKey(path), box->w, box->h};
      if (shown) {
        const picture::Bitmap* pic = nullptr;
        if (r.pictures.look(*books_, path, box->w, box->h, pic) != ReaderPictures::Look::Wanted) continue;
        left = true;
      } else if (r.pictures.cached(path, box->w, box->h) || !r.pictures.hasRoom(box->w, box->h)) {
        continue;
      }
      if (ours && j->path == key.path && j->w == key.w && j->h == key.h) {
        inHand = true;
      } else if (!coverWork_.busy()) {
        CoverJob job;
        if (!r.book.fileEntry(std::string(path), job.entry)) {
          // Not in the book after all (its size read, so not missing then):
          // failed, as a file that does not read is, and drawn so.
          PictureMade m;
          r.pictures.took(r.pictures.generation(), key, m, {}, std::string());
          if (shown) r.pictures.noteFresh();
          log("ui: reader picture spine=%d n=%u page=%s is=failed format=unknown result=missing box=%dx%d", r.spine + 1,
              static_cast<unsigned>(box->picture), shown ? "shown" : "next", box->w, box->h);
          continue;
        }
        job.kind = kText;
        job.file = r.current.file;
        job.key = r.current.key;
        job.w = box->w;
        job.h = box->h;
        job.listing = r.pictures.generation();
        job.path = key.path;
        job.room = r.pictures.hasRoom(box->w, box->h);
        job.shown = shown;
        job.spine = r.spine;
        job.n = static_cast<uint32_t>(box->picture);
        job.queuedMs = nowMs_;
        if (coverWork_.start(*books_, std::move(job))) {
          log("ui: reader picture_job queued book=%08lx spine=%d n=%u page=%s box=%dx%d",
              static_cast<unsigned long>(r.current.key), r.spine + 1, static_cast<unsigned>(box->picture),
              shown ? "shown" : "next", box->w, box->h);
          if (shown && picturesQueuedMs_ == 0) picturesQueuedMs_ = nowMs_ | 1;
          inHand = true;
        }
      }
      if (!shown) break;  // one ahead at a time
    }
  }
  // One no longer wanted here: another page, another font's or turn's size,
  // another book, or the card listed again since.
  j = coverWork_.job();
  if (j && j->kind == kText && !inHand)
    cancelCover(j->key != r.current.key ? "book" : j->listing != r.pictures.generation() ? "card" : "page", &kText);
  // Drawn once, when none of the page's is left to make, if any came in
  // since the page was last drawn; or, while some are still being made,
  // once those in have waited kReaderPictureBudgetMs.
  const int fresh = r.pictures.fresh();
  const uint32_t waited = picturesQueuedMs_ ? nowMs_ - picturesQueuedMs_ : 0;
  if (fresh == 0 || (left && waited < kReaderPictureBudgetMs)) {
    if (!left) picturesQueuedMs_ = 0;
    return Refresh::None;
  }
  r.pictures.takeFresh();
  log("ui: reader pictures drawn page=%d pictures=%d left=%d waited_ms=%lu", page + 1, fresh, left ? 1 : 0,
      static_cast<unsigned long>(waited));
  picturesQueuedMs_ = left ? nowMs_ | 1 : 0;
  return Refresh::Fast;
}

void App::takeBookPicture(CoverResult& done) {
  const CoverJob& j = done.job;
  const PictureMade& m = done.text;
  const unsigned long queued = static_cast<unsigned long>(nowMs_ - j.queuedMs);
  if (m.is == PictureMade::Is::Stopped) {
    log("ui: reader picture_job stopped book=%08lx spine=%d n=%u ms=%lu queued_ms=%lu", static_cast<unsigned long>(j.key),
        j.spine + 1, static_cast<unsigned>(j.n), static_cast<unsigned long>(m.ms), queued);
    return;
  }
  // `ms` is the worker's time on it, of which `read_ms` the book opened
  // again and the picture's file read, `decode_ms` its decoding, the rest
  // the cache's write; `queued_ms` from its handing out to now, taken in;
  // `stack_min_free` the least of the worker's stack ever free (0 off the
  // device).
  log("ui: reader picture spine=%d n=%u page=%s is=%s format=%s result=%s size=%dx%d shrink=%d bytes=%lu box=%dx%d "
      "ms=%lu read_ms=%lu decode_ms=%lu queued_ms=%lu stack_min_free=%lu",
      j.spine + 1, static_cast<unsigned>(j.n), j.shown ? "shown" : "next", pictureMadeName(m.is),
      picture::formatName(m.info.format), picture::resultName(m.result), m.info.width, m.info.height, m.info.shrink,
      static_cast<unsigned long>(m.bytes), j.w, j.h, static_cast<unsigned long>(m.ms),
      static_cast<unsigned long>(m.readMs), static_cast<unsigned long>(m.decodeMs), queued,
      static_cast<unsigned long>(done.stackFree));
  // The Reader's own data (reader() is the Browser's page in the Browser).
  if (!rd_ || !rd_->open || rd_->current.key != j.key || j.listing != rd_->pictures.generation()) return;
  ReaderData& r = *rd_;
  const PictureKey key{j.path, j.w, j.h};
  r.pictures.took(j.listing, key, m, std::move(done.pic), done.kept);
  // A picture of the page shown, or its frame and alt text, is drawn when
  // the page has all of its own (readerPictureTick()).
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Page || r.web || !r.chapterError.empty()) return;
  const UseFont use(*this, screenFont());
  const ReaderPages& p = readerPages();
  const int page = p.pageOf(r.offset);
  for (uint32_t i = p.begin(page); i < p.end(page); ++i) {
    const ReaderPicture* box = p.pictureOf(i);
    if (box && box->w == j.w && box->h == j.h && picturePathKey(r.chapter.source(box->picture)) == j.path) {
      r.pictures.noteFresh();
      return;
    }
  }
}

Refresh App::openReaderPicture(int n, const char* why) {
  ReaderData& r = reader();
  if (!r.open || n < 0 || static_cast<size_t>(n) >= r.chapter.pictures.size()) return Refresh::None;
  const uint32_t began = books_ ? books_->nowMs() : 0;
  const std::string path(r.chapter.source(static_cast<size_t>(n)));
  const bool t = turned(orientation());
  const int sw = t ? kScreenH : kScreenW, sh = t ? kScreenW : kScreenH;
  // As large as the screen holds, its own shape: the screen round it is
  // the view's, white or black, not the picture's.
  const book::Picture& own = r.chapter.pictures[static_cast<size_t>(n)];
  int w = sw, h = sh;
  if (own.shown()) {
    if (static_cast<int64_t>(own.width) * sh > static_cast<int64_t>(own.height) * sw) {
      h = std::max(1, static_cast<int>(static_cast<int64_t>(own.height) * sw / own.width));
    } else {
      w = std::max(1, static_cast<int>(static_cast<int64_t>(own.width) * sh / own.height));
    }
  }
  store::Text file;
  picture::Info info;
  picture::Result one = picture::Result::NoMemory, two = picture::Result::NoMemory;
  picture::Bitmap mono, gray;
  if (books_ && books_->ready() && r.book.readFile(path, file, book::kMaxPictureBytes)) {
    const uint8_t* d = reinterpret_cast<const uint8_t*>(file.data());
    one = picture::render(d, file.size(), w, h, picture::Fit::Contain, 1, mono, &info);
    if (one == picture::Result::Ok) two = picture::render(d, file.size(), w, h, picture::Fit::Contain, 2, gray);
  }
  const unsigned long ms = static_cast<unsigned long>((books_ ? books_->nowMs() : 0) - began);
  if (one != picture::Result::Ok) {
    // It stays on the page: the box shows what it can.
    log("ui: reader picture_view n=%d result=%s why=%s ms=%lu", n, picture::resultName(one), why, ms);
    return Refresh::None;
  }
  readerPicture_ = n;
  readerPictureMono_ = std::move(mono);
  readerPictureGray_ = std::move(gray);
  readerPictureGrayShown_ = false;
  fullScreenBars_ = false;
  log("ui: reader picture_view n=%d open format=%s size=%dx%d box=%dx%d gray=%s bytes=%lu why=%s ms=%lu", n,
      picture::formatName(info.format), info.width, info.height, w, h,
      readerPictureGray_.empty() ? picture::resultName(two) : "made", static_cast<unsigned long>(file.size()), why, ms);
  return Refresh::Full;
}

Refresh App::closeReaderPicture(const char* why) {
  if (readerPicture_ < 0) return Refresh::None;
  log("ui: reader picture_view n=%d close why=%s", readerPicture_, why);
  readerPicture_ = -1;
  readerPictureMono_ = {};
  readerPictureGray_ = {};
  readerPictureGrayShown_ = false;
  // Full: the panel held gray, which a fast refresh leaves traces of.
  return Refresh::Full;
}

void App::readerGrayPictureShown(const char* how) {
  if (readerPicture_ < 0 || readerPictureGrayShown_) return;
  readerPictureGrayShown_ = true;
  log("ui: reader picture_view n=%d gray=%s", readerPicture_, how);
}

void App::drawReaderPictureView(Surface& s) const {
  // The page's colour round it: white, or black in Dark; the picture as
  // itself either way, never turned over.
  s.clear(dark() || readerDarkPage() ? kBlack : kWhite);
  const picture::Bitmap& b =
      s.mode() == RenderMode::Gray4 && !readerPictureGray_.empty() ? readerPictureGray_ : readerPictureMono_;
  picture::draw(s, b, (s.width() - b.w) / 2, (s.height() - b.h) / 2, false);
}

}  // namespace ui
