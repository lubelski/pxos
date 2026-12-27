// The sleep screen's choice, Preferences > Display > Sleep screen
// (docs/power.md#the-sleep-screen): Text, drawn by drawSleep() in app.cpp;
// Pictures, one of the sleep pictures WxOS shows (src/picture/
// sleep_pictures.h), a different one at each sleep; or Book cover, the cover
// of the book last open in the Reader, the whole screen in 1 bit, with no
// text over it.
//
// The sleep screen is drawn just before the card powers down, with the card
// copy perhaps holding its lock, so nothing is read from the card at a
// sleep: the cover is made beforehand, handed out on the App's tick to the
// cover's worker (reader_covers.h, CoverWork), off the UI's loop, and held
// in bulk memory (48,000 bytes) until the book last open changes or Book
// cover is no longer chosen. A sleep before it is made, or with no cover
// to make, shows a picture; a sleep while it is being made stops it, and
// it is made again after the wake.
#include <cstdio>
#include <utility>

#include "../picture/draw.h"
#include "app.h"

namespace ui {

const char* App::sleepScreenKey(SleepScreen s) {
  switch (s) {
    case SleepScreen::Text:
      return "text";
    case SleepScreen::Pictures:
      return "pictures";
    case SleepScreen::BookCover:
      return "book_cover";
  }
  return "?";
}

void App::dropSleepCover(const char* why) {
  if (sleepCoverKey_ != 0)
    log("ui: sleep_cover drop book=%08lx why=%s", static_cast<unsigned long>(sleepCoverKey_), why);
  sleepCover_ = {};
  sleepGray_ = {};
  sleepCoverKey_ = 0;
  sleepCoverTried_ = 0;
}

void App::sleepCoverTick() {
  if (settings_.sleepScreen != SleepScreen::BookCover || asleep_) return;
  const uint32_t want = readerLastBook();
  if (want == 0 || want == sleepCoverKey_ || want == sleepCoverTried_) return;
  // Not while the Reader waits for the card to list or reopen its books,
  // nor while the cover's worker has a job in hand (the library's covers
  // go first): those come first.
  if (!books_ || !books_->ready() || (screen_ == Screen::Reader && readerWaiting_) || coverWork_.busy()) return;
  if (sleepCoverKey_ != 0) dropSleepCover("book");
  sleepCoverTried_ = want;
  readReaderFiles();  // the titles, with each book's file's name
  ReaderShelfBook b;
  if (!readerFindBook(want, b)) {
    log("ui: sleep_cover book=%08lx is=missing", static_cast<unsigned long>(want));
    return;
  }
  // Made on the cover's worker, off the UI's loop: tookSleepCover() holds it.
  CoverJob job;
  job.kind = CoverJob::Kind::Sleep;
  job.file = b.file;
  job.key = want;
  job.w = kScreenW;
  job.h = kScreenH;
  if (coverWork_.start(*books_, std::move(job)))
    log("ui: reader cover_job queued book=%08lx kind=sleep", static_cast<unsigned long>(want));
}

void App::tookSleepCover(CoverResult& r) {
  const uint32_t key = r.job.key;
  const CoverMade& m = r.made;
  if (m.is == CoverMade::Is::Stopped) {
    // Stopped by a sleep or Drive: tried again after it.
    if (sleepCoverTried_ == key) sleepCoverTried_ = 0;
    return;
  }
  // Held while it is still the cover wanted: Book cover chosen, and that
  // book the last one open.
  const bool held = (m.is == CoverMade::Is::Made || m.is == CoverMade::Is::Cached || m.is == CoverMade::Is::NotSaved) &&
                    settings_.sleepScreen == SleepScreen::BookCover && key == readerLastBook();
  if (held) {
    sleepCover_ = std::move(r.pic);
    sleepGray_ = std::move(r.gray);
    sleepCoverKey_ = key;
  }
  log("ui: sleep_cover book=%08lx is=%s source=%s format=%s result=%s size=%dx%d shrink=%d bytes=%lu gray=%d ms=%lu",
      static_cast<unsigned long>(key), coverMadeName(m.is), m.source, picture::formatName(m.format),
      picture::resultName(m.result), m.info.width, m.info.height, m.info.shrink, static_cast<unsigned long>(m.bytes),
      held && !sleepGray_.empty() ? 1 : 0, static_cast<unsigned long>(m.ms));
}

void App::chooseSleepScreen() {
  sleepShows_ = SleepShows::Text;
  sleepPictureFailed_ = false;
  const SleepScreen choice = settings_.sleepScreen;
  const char* why = "chosen";
  if (sleepLowBattery_ && choice != SleepScreen::Text) {
    why = "low_battery";  // what to do about it is said in words
  } else if (choice == SleepScreen::BookCover && sleepCoverKey_ != 0 && sleepCoverKey_ == readerLastBook()) {
    sleepShows_ = SleepShows::Cover;
  } else if (choice != SleepScreen::Text) {
    if (choice == SleepScreen::BookCover) why = readerLastBook() == 0 ? "no_book" : "no_cover";
    // A deep sleep's wake is a boot: the clock makes the first picture
    // after one other than the last boot's first.
    if (sleepShuffle_ == 0) sleepShuffle_ = static_cast<uint32_t>(sleepClock_) * 2654435761u | 1u;
    sleepPicture_ = picture::shuffledSleepPicture(sleepShuffle_, sleepPicture_);
    if (sleepPicture_) sleepShows_ = SleepShows::Picture;
  }
  const char* shows = sleepShows_ == SleepShows::Cover ? "cover" : sleepShows_ == SleepShows::Picture ? "picture" : "text";
  char what[48] = "";
  if (sleepShows_ == SleepShows::Picture) std::snprintf(what, sizeof(what), " picture=%s", sleepPicture_->key());
  if (sleepShows_ == SleepShows::Cover)
    std::snprintf(what, sizeof(what), " book=%08lx", static_cast<unsigned long>(sleepCoverKey_));
  log("ui: sleep_screen shows=%s choice=%s why=%s%s", shows, sleepScreenKey(choice), why, what);
}

// The picture or the cover, upright on the whole panel whatever the
// orientation: each is 480 x 800, made for the panel held upright, and the
// surface is left upright for the glue to present it so. Drawn the same in
// Dark: the sleep screen is never turned over. The cover in 2 bits on a
// Gray4 surface, else in 1. A sleep picture is inflated as it is drawn
// (sleep_pictures.h); if that fails, nothing may stop the sleep, so the
// screen is Text instead, said once in the log.
bool App::drawSleepPicture(Surface& s) const {
  if (sleepShows() == SleepShows::Text) return false;
  s.setOrientation(Orientation::Upright);
  s.setShiftX(0);
  s.setShiftY(0);
  s.clearClip();
  if (sleepShows_ == SleepShows::Cover) {
    s.clear(kWhite);
    picture::draw(s, s.gray() && !sleepGray_.empty() ? sleepGray_ : sleepCover_, 0, 0, false);
    return true;
  }
  const char* why = "?";
  if (sleepPicture_ && sleepPicture_->draw(s, &why)) return true;
  sleepPictureFailed_ = true;
  log("ui: sleep_screen shows=text choice=%s why=picture_failed picture=%s result=%s",
      sleepScreenKey(settings_.sleepScreen), sleepPicture_ ? sleepPicture_->key() : "none", why);
  return false;
}

}  // namespace ui
