// The pictures in a book's text (docs/reader.md#pictures-in-the-text):
// each made from the book at the size of its box on the page, 1 bit,
// dithered, off the UI's loop by the cover's worker (reader_covers.h,
// CoverWork, makeBookPicture()), and kept in the Reader's cache on the card
// (book::kCacheFolder/pictures), per book, as its pages are shown. Not for
// use outside the App. Pure C++.
//
// A file in the cache folder is one of:
//   <key>-<path>-<w>x<h>.bmp  a picture at w x h, 1 bit (picture::writeBmp)
//   <key>-<path>-bad          it could not be made: damaged, or a part of
//                             a format not read (an interlaced PNG); not
//                             tried again
// where <key> is the book's (readerBookKey()) and <path> the picture's ZIP
// path hashed (picturePathKey()), each eight hex digits. A picture is made
// only at the size drawn, as a cover is: another font or turn makes its
// own. A book's files take at most kMaxBookPictureBytes of the card; past
// that its pictures are made each time they are shown, and not kept. The
// files of a book no longer on the card are removed when the library lists
// the card, with its covers'.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "../book/card_books.h"
#include "../book/epub.h"
#include "../picture/picture.h"

namespace ui {

// The cache's folder for pictures in books, in book::kCacheFolder.
constexpr const char* kPicturesFolder = "pictures";
// The most of the card one book's pictures take.
constexpr size_t kMaxBookPictureBytes = 16 * 1024 * 1024;

// A picture's ZIP path hashed (FNV-1a), for its files' names.
uint32_t picturePathKey(std::string_view path);
std::string pictureFileName(uint32_t book, uint32_t path, int w, int h);  // "0a1b2c3d-4e5f6a7b-432x288.bmp"
std::string badPictureFileName(uint32_t book, uint32_t path);             // "0a1b2c3d-4e5f6a7b-bad"
// The book's key a cache file's name starts with; false for a name not of
// this form (anything else in the folder is left alone).
bool pictureFileBook(const std::string& name, uint32_t& key);

// What made a picture, or why it was not, for the log.
struct PictureMade {
  enum class Is : uint8_t {
    Made,      // made and kept in the cache
    NotSaved,  // made, and shown, but not kept: the card did not take it, or the book's room is used
    Bad,       // the file could not be made into a picture: marked, never tried again
    Failed,    // the book did not read, or no memory: tried again when the book is opened again
    Stopped,   // told to stop (CoverWork::cancel()): nothing kept, wanted again
  };
  Is is = Is::Failed;
  picture::Result result = picture::Result::Ok;
  picture::Info info;
  size_t bytes = 0;  // the picture file's
  uint32_t ms = 0;        // all of it: reading, decoding, writing to the cache
  uint32_t readMs = 0;    // the book opened again and the picture's file read from it
  uint32_t decodeMs = 0;  // picture::render()
};
const char* pictureMadeName(PictureMade::Is is);  // "made", "not_saved", "bad", "failed", "stopped"

// One picture at one size: its path's key and its box.
struct PictureKey {
  uint32_t path = 0;
  int w = 0, h = 0;
  bool operator<(const PictureKey& o) const {
    return path != o.path ? path < o.path : w != o.w ? w < o.w : h < o.h;
  }
};

// Picture `path` (its key, picturePathKey()) of book `book` (`file` in
// the books folder) made at w x h into `pic`, from its file's ZIP entry
// `entry` (book::Book::fileEntry()), read through a Source of the book's
// own, opened here, so the UI's stays its own: kept in the cache when
// `room` (ReaderPictures::hasRoom()), or marked bad when it cannot be
// made. What ReaderPictures did on the UI's loop, without ReaderPictures,
// so the cover's worker can do it; ReaderPictures::took() takes it in.
// `kept` is the name of the file written, empty when none was.
// `keepGoing` saying no ends it at its next step, the decoding's next row
// among them, with Stopped, writing nothing after.
PictureMade makeBookPicture(book::Books& books, const std::string& file, const book::ZipEntry& entry, uint32_t book,
                            uint32_t path, int w, int h, bool room, picture::Bitmap& pic, std::string& kept,
                            const picture::KeepGoing* keepGoing = nullptr);

class ReaderPictures {
 public:
  // The book whose pictures these are, by its key: another forgets what
  // is held for the last, and reads the folder's names again.
  void setBook(book::Books& books, uint32_t key);
  uint32_t book() const { return book_; }

  // Bumped each time what is known is forgotten (another book, the card
  // listed again): a picture made for an earlier one is not taken in.
  uint32_t generation() const { return generation_; }

  enum class Look : uint8_t {
    Picture,  // the picture, in `out`
    Bad,      // it cannot be made (or could not, while the book is open): its frame
    Wanted,   // its frame until it is made (makeBookPicture(), took())
  };
  // What the picture at `path` shows in a w x h box. One in the cache is
  // read from the card the first time it is asked for, and held.
  Look look(book::Books& books, std::string_view path, int w, int h, const picture::Bitmap*& out);
  // Whether it needs no making ahead: in the cache, made or marked bad,
  // held, failed, or made and not kept. Reads nothing.
  bool cached(std::string_view path, int w, int h) const;
  // Whether the book's room on the card holds a picture of w x h more.
  bool hasRoom(int w, int h) const;
  // What makeBookPicture() made of picture `key` for this book, taken in:
  // the file it kept (`kept`) is listed, a failure remembered, and a
  // picture made held to draw, unless what is known was forgotten since
  // `generation` (generation()). Stopped changes nothing: it is still
  // wanted. True when the picture is held now.
  bool took(uint32_t generation, const PictureKey& key, const PictureMade& m, picture::Bitmap&& pic,
            const std::string& kept);
  // Lets go of the pictures held but `keep` (the page shown), which has
  // just been drawn: none is new any more.
  void keepOnly(const std::vector<PictureKey>& keep);
  // Pictures of the page shown taken (took()) and not drawn since, as the
  // App counts them (noteFresh()); takeFresh() says how many, and then none.
  void noteFresh() { ++fresh_; }
  int fresh() const { return fresh_; }
  int takeFresh() {
    const int n = fresh_;
    fresh_ = 0;
    return n;
  }
  size_t held() const { return held_.size(); }
  // What the book's files take of the card, by their names.
  size_t bookBytes() const { return bookBytes_; }

  // Removes the files of books whose keys are not `keys` (the card's
  // books, all of them); returns how many.
  static int prune(book::Books& books, const std::vector<uint32_t>& keys);
  // Forgets everything: the card may be another.
  void forget();

 private:
  uint32_t book_ = 0;
  uint32_t generation_ = 0;
  int fresh_ = 0;
  bool listed_ = false;
  std::set<std::string> names_;       // the book's files in the folder, as listed and since written
  size_t bookBytes_ = 0;
  std::set<PictureKey> failed_;        // failed while the book was open: not again until it is opened again
  std::set<PictureKey> notKept_;       // made but not kept: not made ahead again
  std::map<PictureKey, picture::Bitmap> held_;
};

}  // namespace ui
