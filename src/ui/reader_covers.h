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

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../book/card_books.h"
#include "../picture/picture.h"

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
const char* coverMadeName(CoverMade::Is is);  // "made", "none", "bad", "failed", "not_saved", "cached"

// Book `key`'s cover at w x h, 1 bit, filling the size (cut to its shape),
// into `out`: read from the cache when it was made before; else, unless the
// cache says the book has none or it is bad, made from the book (`file` in
// the books folder) and kept in the cache, with the same marks the library
// leaves. Made or Cached put the picture in `out`; NotSaved too. With
// `gray`, the same in 2 bits goes there, read or made with it (one read
// of the book's picture makes both): Cached only when both were in the
// cache. A 2-bit picture that cannot be had (no memory) leaves `gray`
// empty and the 1-bit one as it is; `gray` in the result says which.
CoverMade readOrMakeCover(book::Books& books, const std::string& file, uint32_t key, int w, int h,
                          picture::Bitmap& out, picture::Bitmap* gray = nullptr);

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
  // size set, and keeps it in the cache.
  CoverMade make(book::Books& books, const ReaderShelfBook& b);
  // Lets go of the pictures held but those of `keys` (the page shown).
  void keepOnly(const std::vector<uint32_t>& keys);
  size_t held() const { return held_.size(); }

 private:
  int w_ = 0, h_ = 0;
  bool listed_ = false;
  std::vector<std::string> names_;  // the folder's, as listed and since written
  std::set<uint32_t> made_;         // a picture at w_ x h_ is in the cache
  std::set<uint32_t> drawn_;        // the drawn cover: none, bad, or it failed
  std::map<uint32_t, picture::Bitmap> held_;
};

}  // namespace ui
