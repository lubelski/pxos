// The library's covers (docs/reader.md#covers): each book's cover picture,
// made from the book once, at the size the library draws it, and kept in
// the Reader's cache on the card (book::kCacheFolder/covers). The sleep
// screen's book cover is one more size of the same, the whole screen's,
// with a 2-bit (4-level gray) one beside it (readOrMakeCover()). Not for
// use outside the App. Pure C++.
//
// A file in the cache folder is one of:
//   <key>-<w>x<h>.bmp  a book's cover at w x h, 1 bit (picture::writeBmp)
//   <key>-<w>x<h>-gray.bmp  the same in 2 bits, for the sleep screen's gray
//   <key>-none         the book names no cover picture
//   <key>-bad-<format> it names one that could not be made into a picture
//                      (its reason in it: a "bad-gif" saying "unsupported",
//                      from before GIF was read, is removed when the
//                      folder is listed, so the cover is tried again)
// where <key> is the book's (readerBookKey()), eight hex digits. A size is
// made only for the size drawn: a dithered picture scaled again aliases, so
// a font whose covers are another size makes its own. The files of a book
// no longer on the card are removed when the library lists the card.
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../book/card_books.h"
#include "../picture/picture.h"
#include "reader_pictures.h"

namespace ui {

struct ReaderShelfBook;  // reader.h

// The cache's folder for covers, in book::kCacheFolder.
constexpr const char* kCoversFolder = "covers";

std::string coverFileName(uint32_t key, int w, int h);  // "0a1b2c3d-190x287.bmp"
std::string grayCoverFileName(uint32_t key, int w, int h);  // "0a1b2c3d-480x800-gray.bmp"
std::string noCoverFileName(uint32_t key);              // "0a1b2c3d-none"
std::string badCoverFileName(uint32_t key, const char* format);  // "0a1b2c3d-bad-gif"
// The key a cache file's name starts with; false for a name not of this
// form (anything else in the folder is left alone).
bool coverFileKey(const std::string& name, uint32_t& key);

// What made a cover, or why there is none, for the log.
struct CoverMade {
  enum class Is : uint8_t {
    Made,      // the picture, kept in the cache
    None,      // the book names no picture: the drawn cover, kept so
    Bad,       // its picture could not be made: the drawn cover, kept so
    Failed,    // the book or its picture did not read, or no memory: tried again after a restart
    NotSaved,  // made, but the card did not take it: shown, made again next time
    Cached,    // read from the cache, made before (readOrMakeCover())
    Stopped,   // told to stop (CoverWork::cancel()): nothing kept, wanted again
  };
  Is is = Is::Failed;
  const char* source = "none";  // book::Book::coverSource()
  picture::Format format = picture::Format::Unknown;
  picture::Result result = picture::Result::Ok;
  picture::Info info;
  size_t bytes = 0;  // the picture file's
  uint32_t ms = 0;
  bool gray = false;  // readOrMakeCover(): the 2-bit picture was had too
};
const char* coverMadeName(CoverMade::Is is);  // "made", "none", "bad", "failed", "not_saved", "cached", "stopped"

// Book `key`'s cover at w x h, 1 bit, filling the size (cut to its shape),
// into `out`: read from the cache when it was made before; else, unless the
// cache says the book has none or it is bad, made from the book (`file` in
// the books folder) and kept in the cache, with the same marks the library
// leaves. Made or Cached put the picture in `out`; NotSaved too. With
// `gray`, the same in 2 bits goes there, read or made with it (one read
// of the book's picture makes both): Cached only when both were in the
// cache. A 2-bit picture that cannot be had (no memory) leaves `gray`
// empty and the 1-bit one as it is; `gray` in the result says which.
// `keepGoing` saying no (CoverWork::cancel()) ends it at its next step,
// the decoding's next row among them, with Stopped, writing nothing after.
CoverMade readOrMakeCover(book::Books& books, const std::string& file, uint32_t key, int w, int h,
                          picture::Bitmap& out, picture::Bitmap* gray = nullptr,
                          const picture::KeepGoing* keepGoing = nullptr);
// The library's cover of book `key` (`file`) made at w x h into `pic` and
// kept in the cache, or its mark (none, bad) written: what ReaderCovers::
// make() does, without ReaderCovers, so a worker can do it. `kept` is the
// name of the file written, empty when none was. `keepGoing` as for
// readOrMakeCover().
CoverMade makeCover(book::Books& books, const std::string& file, uint32_t key, int w, int h, picture::Bitmap& pic,
                    std::string& kept, const picture::KeepGoing* keepGoing = nullptr);

class ReaderCovers {
 public:
  // The size the pictures are for (the inside of a cover's frame). Another
  // size forgets what is held for the last.
  void setSize(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }

  // Reads the cache folder's names. Until it is read, no book is wanted.
  void list(book::Books& books);
  bool listed() const { return listed_; }
  // Removes the files of books whose keys are not `keys` (the card's
  // books, all of them); returns how many.
  int prune(book::Books& books, const std::vector<uint32_t>& keys);
  // Forgets the folder and everything held: the card may be another.
  void forget();

  enum class Look : uint8_t {
    Picture,  // its picture, in `out`
    Drawn,    // the drawn cover, for good (none, bad, or it failed)
    Wanted,   // the drawn cover until its picture is made (make())
  };
  // What book `key` shows. A picture in the cache is read from the card
  // the first time it is asked for.
  Look look(book::Books& books, uint32_t key, const picture::Bitmap*& out);
  // Makes book `b`'s cover: opens it, finds its picture, makes it at the
  // size set, and keeps it in the cache. Here and now: makeCover() and
  // took(), as the library's worker does them in two halves.
  CoverMade make(book::Books& books, const ReaderShelfBook& b);
  // What makeCover() made of book `key` for a w x h cover, taken in: the
  // file it kept (`kept`) is listed, and the picture held, unless the
  // folder was read again since `listing` (listing()), or the size is no
  // longer w x h (the file is listed all the same, for that size's next
  // time). Stopped changes nothing: the book is still wanted. True when a
  // picture is held for it now.
  bool took(uint32_t key, int w, int h, uint32_t listing, const CoverMade& m, picture::Bitmap&& pic,
            const std::string& kept);
  // Bumped each time the folder is read or forgotten.
  uint32_t listing() const { return listing_; }
  // Lets go of the pictures held but those of `keys` (the page shown),
  // which have just been drawn: none is new any more.
  void keepOnly(const std::vector<uint32_t>& keys);
  size_t held() const { return held_.size(); }
  // Pictures of the page shown taken (took()) and not drawn since, as the
  // App counts them (noteFresh()); takeFresh() says how many, and then none.
  void noteFresh() { ++fresh_; }
  int fresh() const { return fresh_; }
  int takeFresh() { return std::exchange(fresh_, 0); }

 private:
  int w_ = 0, h_ = 0;
  bool listed_ = false;
  uint32_t listing_ = 0;
  int fresh_ = 0;
  std::vector<std::string> names_;  // the folder's, as listed and since written
  std::set<uint32_t> made_;         // a picture at w_ x h_ is in the cache
  std::set<uint32_t> drawn_;        // the drawn cover: none, bad, or it failed
  std::map<uint32_t, picture::Bitmap> held_;
};

// One cover made off the UI's loop: the library's (makeCover()) or the
// sleep screen's (readOrMakeCover()), each 0.3 to 1.3 s on the device
// (docs/reader.md#covers), during which the UI went on serving touches.
// The same worker makes the pictures in a book's text (makeBookPicture(),
// docs/reader.md#pictures-in-the-text), a job of its own kind: one worker,
// so one picture is decoded at a time, and the card has one more reader.
//
// Who runs what, as for the web fetch (net/web_service.h): the App, on the
// UI's loop, hands out one job at a time (start()), asks it to stop
// (cancel()) and takes what it made (take()); a worker runs it (work()).
// On the device that is a FreeRTOS task on the other core
// (cover_worker_esp32.cpp), which main.cpp starts while a job waits; the
// simulator runs it in its main loop (sim/cover_worker.cpp); a host test
// calls work() itself. The worker touches nothing of the App's: it reads
// the job and writes the result, both here, and the card through
// book::Books, whose every call takes the card's lock. So a cache file is
// written whole in one call under that lock, and a sleep, Eject or Drive,
// which power the card down under the same lock, wait for that write at
// most, never for the decoding.
struct CoverJob {
  enum class Kind : uint8_t {
    Library,  // a library's cover
    Sleep,    // the sleep screen's cover
    Text,     // a picture in the text of the book open
  };
  Kind kind = Kind::Library;
  std::string file;  // the book's, in book::kBooksFolder
  uint32_t key = 0;  // the book's
  int w = 0, h = 0;
  // Library: ReaderCovers::listing() when it was asked for; Text:
  // ReaderPictures::generation().
  uint32_t listing = 0;
  // Text: the picture's file in the book's ZIP, its path's key, whether
  // the book's room in the cache holds it (ReaderPictures::hasRoom()); for
  // the log, its chapter (spine item, from 0) and number in it, whether it
  // was for the page shown or made ahead for the next, and when it was
  // handed out (the App's clock).
  book::ZipEntry entry;
  uint32_t path = 0;
  bool room = false;
  bool shown = false;
  int spine = 0;
  uint32_t n = 0;
  uint32_t queuedMs = 0;
};
struct CoverResult {
  CoverJob job;
  CoverMade made;        // Library, Sleep
  PictureMade text;      // Text
  picture::Bitmap pic, gray;  // gray: the sleep screen's 2-bit one
  std::string kept;           // Library, Text: the cache file written, if any
  // The least of the worker's stack that was ever free, in bytes, when the
  // job ended (setStackFree()); 0 where it is not known (the simulator,
  // the host tests).
  uint32_t stackFree = 0;
};
class CoverWork {
 public:
  // The UI: hands out `job`, read from `books`. False while another is
  // waiting, running, or not yet taken.
  bool start(book::Books& books, CoverJob job);
  // The UI: the job stops at its next step (the decoding's next row among
  // them) and comes back Stopped, having written nothing more; one past
  // its last step says what it made.
  void cancel() {
    if (busy()) stop_ = true;
  }
  bool cancelled() const { return stop_.load(); }
  // The UI: a job the worker finished, once.
  bool take(CoverResult& out);
  // A job handed out and not yet taken back.
  bool busy() const { return state_.load() != State::Idle; }
  // One handed out that no worker has begun.
  bool waiting() const { return state_.load() == State::Waiting; }
  // The UI: the job handed out, while busy(); null when idle.
  const CoverJob* job() const { return busy() ? &job_ : nullptr; }

  // The worker: runs the waiting job, if there is one. True when it ran one.
  bool work();
  // The device's worker, before its task starts: what lets the other tasks
  // of its core run (a tick's wait), done at the job's steps and between
  // the decoding's rows at least every kYieldEveryMs. None by default.
  void setYield(void (*yield)()) { yield_ = yield; }
  static constexpr uint32_t kYieldEveryMs = 100;
  // The device's worker: the least of its stack ever free, in bytes, asked
  // after each job for its result's stackFree. None by default.
  void setStackFree(uint32_t (*stackFree)()) { stackFree_ = stackFree; }

 private:
  enum class State : uint8_t { Idle, Waiting, Running, Done };
  // The job's KeepGoing (picture::render()): no once cancelled.
  static bool keepGoing(void* self);
  std::atomic<State> state_{State::Idle};
  std::atomic<bool> stop_{false};
  void (*yield_)() = nullptr;
  uint32_t (*stackFree_)() = nullptr;
  uint32_t yieldedMs_ = 0;  // the worker's
  // Set by start() before Waiting; read by the worker.
  book::Books* books_ = nullptr;
  CoverJob job_;
  // Written by the worker before Done; taken by the UI after.
  CoverResult result_;
};

}  // namespace ui
