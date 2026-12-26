// The Reader app's state (app_reader.cpp, docs/reader.md): the library as
// last listed, and the book open, its chapter in hand and that chapter's
// pages. The App holds one, made the first time the Reader opens. Not for
// use outside the App. Pure C++.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../book/card_books.h"
#include "../book/epub.h"
#include "../web/html_page.h"
#include "app_prefs.h"
#include "font.h"
#include "reader_files.h"
#include "reader_layout.h"
#include "reader_covers.h"
#include "reader_pictures.h"
#include "reader_map.h"

namespace ui {

// The Reader's preferences and its state: the view,
// and where each book was left.
extern const AppPrefsSpec kReaderPrefs;
extern const AppPrefsSpec kReaderState;

// The places in the Reader's state (as-reader), the books opened last, the
// last of them first: the one it is left in reopens by it. Every book's is
// in reader_files.h's file.
constexpr int kReaderPlaces = 7;

// A book in the library.
struct ReaderShelfBook {
  std::string file;    // its name in /pxos/books
  uint64_t size = 0;
  uint32_t key = 0;    // readerBookKey(): how its place is found
  std::string title;   // the book's, or the file's name when it has none
  std::string author;
  std::string error;   // why it does not open, or empty
};

// A book's key: its file's name and size, hashed (FNV-1a), never 0. A
// book renamed or replaced is a new book to the Reader.
uint32_t readerBookKey(const std::string& file, uint64_t size);

// A place in a book: the spine item, and a byte offset in that chapter's
// text (book::Chapter::text), in one number: the spine in the top 10
// bits, the offset in the low 22 (chapters are at most 1 MB of XHTML, so
// of text).
constexpr uint32_t readerPlace(int spine, uint32_t offset) {
  return (static_cast<uint32_t>(spine) << 22) | (offset & 0x3FFFFF);
}
constexpr int readerPlaceSpine(uint32_t place) { return static_cast<int>(place >> 22); }
constexpr uint32_t readerPlaceOffset(uint32_t place) { return place & 0x3FFFFF; }

struct ReaderData {
  // The library, as last listed: recently opened first, then A to Z.
  std::vector<ReaderShelfBook> shelf;
  bool listed = false;     // it is the books of the card, when Books::cardLooks()
  uint32_t looks = 0;      // was this: until it is another, the list is kept
  bool cardReady = false;  // the card could be read when it was
  // Titles read before, by key, so the library opens a book once.
  ReaderTitles titles;
  // Every book's place, and whether what is in flash has been read.
  ReaderPlaces places;
  bool filesRead = false;
  // The covers' pictures (reader_covers.h).
  ReaderCovers covers;

  // The book open, or none.
  bool open = false;
  ReaderShelfBook current;
  std::unique_ptr<book::Source> source;
  book::Book book;
  // The pictures in its text (reader_pictures.h).
  ReaderPictures pictures;
  // Its chapters' sizes and its contents, once something needs them.
  bool mapped = false, contentsMapped = false;
  ReaderMap map;
  std::vector<ReaderContentsRow> contents;
  // The place: the spine item, and where its page starts in its text.
  int spine = 0;
  uint32_t offset = 0;
  // The chapter in hand (-1: none) and why it did not load.
  int chapterSpine = -1;
  book::Chapter chapter;
  std::string chapterError;
  // Or a web page fetched to the card (docs/web.md), open in place of a
  // book: its file in /pxos/web/, its sidecar's URL and type, and its
  // links. One chapter, read from the page whenever it is wanted.
  bool web = false;
  std::string webName, webUrl, webType;
  uint64_t webBytes = 0;
  web::PageLinks links;
  web::PageInfo webInfo;
  // Its pages, and what they were set for.
  ReaderPages pages;
  const Glyph* pagesGlyphs = nullptr;
  int pagesSpine = -1, pagesW = 0, pagesH = 0, pagesLine = 0, pagesIndent = 0, pagesColumns = 1, pagesGutter = 0;
};

}  // namespace ui
