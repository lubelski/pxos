// The Reader: a barebones EPUB reader (docs/reader.md). The library lists
// the .epub files in /pxos/books/ on the card, the most recently opened
// first; a book opens where it was left, a page at a time in the fonts the
// organizer has (book/epub.h reads it, reader_layout.h sets it); Contents
// jumps to a chapter. Up and Down (the bar's slots, the side buttons as
// Page up and Page down) and a tap on the page turn it. It writes nothing
// to the card: where each book was left is kept in its state (as-reader).
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "text.h"

namespace ui {

namespace {

// Full screen with the bars hidden, a tap this near the page's foot shows them.
constexpr int kReaderFootReach = 80;

enum ReaderPref : int {
  kReaderPrefFont = 0,
  kReaderPrefFullScreen = 1,
  kReaderPrefLines = 2,
  kReaderPrefMargins = 3,
  kReaderPrefParagraphs = 4,
  kReaderPrefSideKeys = 5,
  kReaderPrefShowKeys = 6,  // retired
  kReaderPrefPage = 7,
  kReaderPrefTitles = 8,
  kReaderPrefTurned = 9,
};
constexpr const char* kOffOn[] = {"Off", "On"};
constexpr const char* kLineSpacings[] = {"Normal", "Open"};
constexpr const char* kMargins[] = {"Normal", "Wide"};
constexpr const char* kParagraphs[] = {"Spaced", "Indented"};
constexpr const char* kPages[] = {"Light", "Dark"};
constexpr const char* kTitles[] = {"Doubled", "Smoothed"};
constexpr const char* kSideKeys[] = {"On", "Off"};
constexpr const char* kTurned[] = {"1 column", "2 columns"};
// How the side keys looked, before they were never drawn (2026-12-12): both
// are On now.
constexpr AppPrefAlias kSideKeysLooks[] = {{"Edge", 0}, {"Outline", 0}};
constexpr const char* kShowKeys[] = {"With bars", "Always"};
constexpr AppPref kReaderPrefList[] = {
    {"font", "Font:", fonts::kAppFontChoices, fonts::kAppFontChoiceCount, fonts::kAppFontSystem},
    // Full screen while reading, on by default (owner's direction,
    // 2026-12-05). Added at the end, so a record saved before it loads
    // with it On, and needs no new version.
    {"full-screen", "Full screen:", kOffOn, 2, 1},
    // At the end too (2026-12-11), each but the side keys' two at what the
    // page was before it.
    {"line-spacing", "Line spacing:", kLineSpacings, 2, 0},
    {"margins", "Margins:", kMargins, 2, 0},
    {"paragraphs", "Paragraphs:", kParagraphs, 2, 0},
    // Version 2 (2026-12-12): On and Off, where version 1 had Edge,
    // Outline and Off (readerPrefsUpgrade()).
    {"side-keys", "Side keys:", kSideKeys, 2, 0, kSideKeysLooks, 2},
    // When the keys were drawn, until they never were (2026-12-12).
    {"show-keys", "Show keys:", kShowKeys, 2, 0, nullptr, 0, true},
    // A book's page light on dark (2026-12-13). At the end, so a record
    // saved before it loads with Light.
    {"page", "Page:", kPages, 2, 0},
    // A chapter's title at twice its pixels, as blocks or smoothed
    // (2026-12-14, a trial).
    {"titles", "Titles:", kTitles, 2, 0},
    // A page turned sideways: its whole width in one column, or two
    // columns as a book's facing pages, the default (2026-12-14). At the
    // end, so a record saved before it loads with 2 columns.
    {"turned", "Turned:", kTurned, 2, 1},
};
// The Browser's (docs/browser.md): the same list, so that the page code
// reads either by the same numbers, but its page is never full screen and
// has no side keys, since a tap on a link follows it and one elsewhere
// turns the page.
constexpr AppPref kBrowserPrefList[] = {
    kReaderPrefList[kReaderPrefFont],    {"full-screen", "Full screen:", kOffOn, 2, 0},
    kReaderPrefList[kReaderPrefLines],   kReaderPrefList[kReaderPrefMargins],
    kReaderPrefList[kReaderPrefParagraphs], {"side-keys", "Side keys:", kSideKeys, 2, 1},
    kReaderPrefList[kReaderPrefShowKeys], kReaderPrefList[kReaderPrefPage],
    kReaderPrefList[kReaderPrefTitles],  kReaderPrefList[kReaderPrefTurned],
};
// Preferences… shows these; Font… is a dialog of its own.
constexpr uint8_t kReaderPrefRows[] = {kReaderPrefLines,    kReaderPrefMargins,    kReaderPrefParagraphs,
                                       kReaderPrefTurned,   kReaderPrefSideKeys,   kReaderPrefFullScreen,
                                       kReaderPrefPage,     kReaderPrefTitles};
constexpr int kReaderPrefCount = sizeof(kReaderPrefList) / sizeof(kReaderPrefList[0]);
static_assert(sizeof(kBrowserPrefList) == sizeof(kReaderPrefList), "the same preferences, by the same numbers");
constexpr uint8_t kBrowserPrefRows[] = {kReaderPrefLines, kReaderPrefMargins, kReaderPrefParagraphs,
                                        kReaderPrefTurned, kReaderPrefPage, kReaderPrefTitles};

// Version 1's Side keys, Edge 0, Outline 1 and Off 2, as version 2's On 0
// and Off 1.
bool readerPrefsUpgrade(uint8_t fromVersion, uint32_t* values, int count) {
  if (fromVersion != 1 || count <= kReaderPrefSideKeys) return false;
  values[kReaderPrefSideKeys] = values[kReaderPrefSideKeys] == 2 ? 1 : 0;
  return true;
}

// The state: the view, then kReaderPlaces books, the most recent first,
// each its key (readerBookKey) and its place (readerPlace), 0 for none;
// and the library's order (2026-12-11).
constexpr int kReaderStateView = 0, kReaderStateOrder = 1 + 2 * kReaderPlaces;
constexpr int stateBook(int k) { return 1 + 2 * k; }
constexpr int statePlace(int k) { return 2 + 2 * k; }
constexpr AppPref kReaderStateList[] = {
    {"view", nullptr, nullptr, 0, 0},    {"book-1", nullptr, nullptr, 0, 0}, {"place-1", nullptr, nullptr, 0, 0},
    {"book-2", nullptr, nullptr, 0, 0},  {"place-2", nullptr, nullptr, 0, 0}, {"book-3", nullptr, nullptr, 0, 0},
    {"place-3", nullptr, nullptr, 0, 0}, {"book-4", nullptr, nullptr, 0, 0}, {"place-4", nullptr, nullptr, 0, 0},
    {"book-5", nullptr, nullptr, 0, 0},  {"place-5", nullptr, nullptr, 0, 0}, {"book-6", nullptr, nullptr, 0, 0},
    {"place-6", nullptr, nullptr, 0, 0}, {"book-7", nullptr, nullptr, 0, 0}, {"place-7", nullptr, nullptr, 0, 0},
    {"order", nullptr, nullptr, 0, 0},
};
constexpr int kReaderStateWords = sizeof(kReaderStateList) / sizeof(kReaderStateList[0]);
static_assert(kReaderStateWords == kReaderStateOrder + 1, "a key and a place for each book");
static_assert(kReaderStateWords <= kMaxAppPrefs, "the state fits one record");

// The page's side margins, from the screen's edges; the margin over and
// under the text full screen, inside the black border, which is Contents'
// rows' too; and the gaps above and below the text under the title row, at
// Classic's line (LineLayout::px()).
constexpr int kTextMargin = 20, kWideMargin = 36;
constexpr int kMargin = 16;
constexpr int kTextGap = 12;
// Between the book's title and the page's place in the title row.
constexpr int kTitleCountGap = 24;
// At least this much of the row, in hundredths, is for what is at its right.
constexpr int kTitleRight = 35;
// Options > Font…, at Classic's line: the boxes' top in the dialog, their
// height and what is under them; and in pixels, how far in from its sides
// they are, the room between them, and their border.
constexpr int kFontTop = 84, kFontH = 90, kFontUnder = 45;
constexpr int kFontSide = 22, kFontGap = 4, kFontBorder = 2;
// Contents' Done.
constexpr int kDoneW[1] = {150};
constexpr const char* kDoneLabel[1] = {"Done"};
// A Contents row's indent a level, at Classic's line; deeper levels keep
// the third's.
constexpr int kContentsIndent = 24;
constexpr int kContentsMaxDepth = 3;
// Its rows' lines, in pixels: they end this far in from the area's right,
// clear of the scroll bar; the longest's width and the shortest's, how
// thick they are, the ball on one, and the least room between a line and
// the name before it.
constexpr int kSizeRight = 32, kSizeW = 160, kSizeMinW = 2, kSizeH = 3, kSizeBall = 13, kSizeGap = 16;

constexpr const char* kViewNames[] = {"library", "page", "contents"};

// `text` cut with an ellipsis to fit `width` in `f`.
std::string fitLine(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) {
    size_t n = text.size() - 1;
    while (n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
    text.resize(n);
  }
  while (!text.empty() && text.back() == ' ') text.pop_back();
  return text + "…";
}

// Sentences wrapped to `width` and drawn from `top`, a line apart.
void drawWrapped(Surface& s, const Font& f, int x, int top, int width, int pitch, const std::string& text,
                 uint8_t ink) {
  std::vector<TextLine> lines;
  wrapText(f, text, width, lines);
  for (size_t i = 0; i < lines.size(); ++i) {
    std::string line = text.substr(static_cast<size_t>(lines[i].start),
                                   static_cast<size_t>(lines[i].end - lines[i].start));
    while (!line.empty() && (line.back() == ' ' || line.back() == '\n')) line.pop_back();
    s.text(f, x, top + static_cast<int>(i) * pitch, line.c_str(), ink);
  }
}

}  // namespace

const AppPrefsSpec kReaderPrefs = {"reader",
                                   "Preferences",
                                   2,
                                   kReaderPrefList,
                                   kReaderPrefCount,
                                   AppPrefsKind::Saved,
                                   readerPrefsUpgrade,
                                   kReaderPrefRows,
                                   sizeof(kReaderPrefRows),
                                   true};
const AppPrefsSpec kReaderState = {"reader", nullptr, 1, kReaderStateList, kReaderStateWords, AppPrefsKind::Unsaved};
const AppPrefsSpec kBrowserPrefs = {"browser",
                                    "Preferences",
                                    1,
                                    kBrowserPrefList,
                                    kReaderPrefCount,
                                    AppPrefsKind::Saved,
                                    nullptr,
                                    kBrowserPrefRows,
                                    sizeof(kBrowserPrefRows),
                                    true};

uint32_t readerBookKey(const std::string& file, uint64_t size) {
  uint32_t h = 2166136261u;
  for (char c : file) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
  for (int i = 0; i < 8; ++i) h = (h ^ static_cast<uint8_t>(size >> (8 * i))) * 16777619u;
  return h ? h : 1;
}

// --- The state ------------------------------------------------------------------

int App::readerOrder() const {
  return readerState_ < 0 ? 0 : static_cast<int>(std::min<uint32_t>(appPrefs_.get(readerState_, kReaderStateOrder), 2));
}

void App::setReaderOrder(int order) {
  if (readerState_ < 0) return;
  uint32_t v[kReaderStateWords];
  for (int i = 0; i < kReaderStateWords; ++i) v[i] = appPrefs_.get(readerState_, i);
  v[kReaderStateOrder] = static_cast<uint32_t>(order);
  setAppState(readerState_, v);
}

int App::readerPrefsGroup() const { return screen_ == Screen::Browser ? browserPrefs_ : readerPrefs_; }

uint32_t App::readerPref(int pref) const {
  const int group = readerPrefsGroup();
  if (group >= 0) return appPrefs_.get(group, pref);
  return screen_ == Screen::Browser ? kBrowserPrefList[pref].initial : kReaderPrefList[pref].initial;
}

FontFamily App::readerFont() const { return fonts::appFont(readerPref(kReaderPrefFont), settings_.fontFamily); }

bool App::readerDarkPage() const { return readerPref(kReaderPrefPage) != 0; }

bool App::readerSideKeys() const { return readerPref(kReaderPrefSideKeys) == 0; }

int App::readerMargin() const { return readerPref(kReaderPrefMargins) ? kWideMargin : kTextMargin; }

int App::readerColumns() const {
  // Two only where the text is wider than the upright page's: not with the
  // keyboard's strip beside it, where it is narrower.
  return turned(orientation()) && readerPref(kReaderPrefTurned) != 0 && readerTextRect().w > kScreenW - 2 * readerMargin()
             ? 2
             : 1;
}

// As wide as both margins: each column has the page's margin at each side,
// as a book's facing pages have.
int App::readerGutter() const { return readerColumns() > 1 ? 2 * readerMargin() : 0; }

int App::readerPitch() const {
  const int line = fonts::family(readerFont()).layoutLine;
  return readerPref(kReaderPrefLines) ? line + (line + 2) / 4 : line;  // Open: a quarter more
}

bool App::readerFullScreen() const {
  if (screen_ != Screen::Reader || readerView_ != ReaderView::Page || !rd_ || !rd_->open) return false;
  return readerPref(kReaderPrefFullScreen) != 0;
}

Refresh App::readerShowBars(bool shown, const char* why) {
  if (fullScreenBars_ == shown) return Refresh::None;
  fullScreenBars_ = shown;
  readerRing_.on = false;
  log("ui: reader bars=%s why=%s", shown ? "shown" : "hidden", why);
  return Refresh::Fast;
}

ReaderData& App::reader() const {
  // The Browser's page is read by the same code, from its own.
  if (screen_ == Screen::Browser) return webPage();
  if (!rd_) rd_ = std::make_unique<ReaderData>();
  return *rd_;
}

bool App::readerOnPage() const {
  if (screen_ == Screen::Browser) return browser_ && browser_->page;
  return screen_ == Screen::Reader && readerView_ == ReaderView::Page;
}

void App::readReaderFiles() {
  ReaderData& r = reader();
  if (r.filesRead) return;
  r.filesRead = true;
  std::vector<uint8_t> bytes;
  const char* said[2] = {"none", "none"};
  if (readerFiles_ && readerFiles_->read(kReaderPlacesFile, bytes))
    said[0] = r.places.decode(bytes) ? "loaded" : "damaged";
  if (readerFiles_ && readerFiles_->read(kReaderTitlesFile, bytes))
    said[1] = decodeReaderTitles(bytes, r.titles) ? "loaded" : "damaged";
  // The state's seven lead: all there were before the file, and what there
  // is without it.
  for (int k = kReaderPlaces - 1; k >= 0 && readerState_ >= 0; --k) {
    ReaderKept b = {appPrefs_.get(readerState_, stateBook(k)), appPrefs_.get(readerState_, statePlace(k)),
                    kReaderUnknown};
    const ReaderKept* was = r.places.find(b.key);
    if (was && was->place == b.place) b.far = was->far;
    r.places.put(b);
  }
  log("ui: reader files places=%d result=%s titles=%d result=%s", r.places.count(), said[0],
      static_cast<int>(r.titles.size()), said[1]);
}

void App::writeReaderFile(const char* name, const std::vector<uint8_t>& bytes, int count) {
  if (!readerFiles_) return;
  const bool ok = readerFiles_->replace(name, bytes.data(), bytes.size());
  log("ui: reader file=%s count=%d bytes=%u ok=%d", name, count, static_cast<unsigned>(bytes.size()), ok ? 1 : 0);
}

uint16_t App::readerFar() const {
  const ReaderData& r = reader();
  // Its last page is all of it.
  if (r.spine == readerSpines() - 1 && r.pagesSpine == r.spine && r.pages.pageOf(r.offset) == r.pages.pages() - 1)
    return kReaderWhole;
  return static_cast<uint16_t>(readerPosition(false) * kReaderWhole / std::max<uint64_t>(readerMap().total(), 1));
}

void App::saveReaderState(const char* why) {
  if (readerState_ < 0) return;
  ReaderData& r = reader();
  uint32_t v[kReaderStateWords];
  for (int i = 0; i < kReaderStateWords; ++i) v[i] = appPrefs_.get(readerState_, i);
  const ReaderView view = r.open ? readerView_ : ReaderView::Library;
  v[kReaderStateView] = static_cast<uint32_t>(view);
  uint32_t place = 0;
  if (r.open && !r.web) {
    // The book open first; the others after it as they were, without it.
    place = readerPlace(r.spine, r.offset);
    int n = 1;
    uint32_t books[kReaderPlaces] = {r.current.key}, places[kReaderPlaces] = {place};
    for (int k = 0; k < kReaderPlaces && n < kReaderPlaces; ++k) {
      const uint32_t key = appPrefs_.get(readerState_, stateBook(k));
      if (key == 0 || key == r.current.key) continue;
      books[n] = key;
      places[n++] = appPrefs_.get(readerState_, statePlace(k));
    }
    for (int k = 0; k < kReaderPlaces; ++k) {
      v[stateBook(k)] = k < n ? books[k] : 0;
      v[statePlace(k)] = k < n ? places[k] : 0;
    }
    // How far is not known again without its chapter, and has not changed.
    const ReaderKept* was = r.places.find(r.current.key);
    const uint16_t far = was && was->place == place && r.chapterSpine != r.spine ? was->far : readerFar();
    if (r.places.put({r.current.key, place, far}))
      writeReaderFile(kReaderPlacesFile, r.places.encode(), r.places.count());
  }
  const bool changed = setAppState(readerState_, v);
  log("ui: app state save app=reader view=%s book=%08lx place=%d:%lu changed=%d why=%s",
      kViewNames[static_cast<int>(view)], static_cast<unsigned long>(r.open ? r.current.key : 0),
      r.open && !r.web ? r.spine : 0, static_cast<unsigned long>(r.open && !r.web ? r.offset : 0), changed ? 1 : 0, why);
}

void App::leaveReader() {
  if (!rd_) return;
  // The chapter and its pages go; the book stays open, small, for coming
  // back from Preferences or the launcher.
  closeReaderPicture("leave");
  letGoOfPage(*rd_);
  if (heapProbe_) heapProbe_("reader_leave");
}

void App::letGoOfPage(ReaderData& r) {
  r.pictures.keepOnly({});
  r.chapter.clear();
  r.chapter.text.shrink_to_fit();
  r.chapter.blocks.shrink_to_fit();
  r.links.clear();
  r.links.urls.shrink_to_fit();
  r.links.list.shrink_to_fit();
  r.pages.lines.clear();
  r.pages.lines.shrink_to_fit();
  r.pages.firstLine.clear();
  r.chapterSpine = -1;
  r.pagesSpine = -1;
}

// --- Opening --------------------------------------------------------------------

Refresh App::openReader(const char* why) {
  screen_ = Screen::Reader;
  ReaderData& r = reader();
  readReaderFiles();
  const uint32_t view = readerState_ < 0 ? 0 : appPrefs_.get(readerState_, kReaderStateView);
  const uint32_t key = readerState_ < 0 ? 0 : appPrefs_.get(readerState_, stateBook(0));
  const uint32_t place = readerState_ < 0 ? 0 : appPrefs_.get(readerState_, statePlace(0));
  readerListPage_ = 0;
  readerContentsPage_ = 0;
  fullScreenBars_ = false;
  log("ui: app state load app=reader view=%s book=%08lx place=%d:%lu why=%s",
      kViewNames[std::min<uint32_t>(view, 2)], static_cast<unsigned long>(key), readerPlaceSpine(place),
      static_cast<unsigned long>(readerPlaceOffset(place)), why);
  // The book still open (back from Preferences, or a wake), as it was.
  if (view != 0 && r.open && r.current.key == key) {
    readerView_ = view == 2 ? ReaderView::Contents : ReaderView::Page;
    readerWaiting_ = false;
    readerReopen_ = false;
    return Refresh::Fast;
  }
  r.open = false;
  r.source.reset();
  readerView_ = ReaderView::Library;
  readerReopen_ = view != 0 && key != 0;
  readerReopenKey_ = key;
  readerReopenPlace_ = place;
  // The card may not be ready yet (just after a wake): the library says
  // so, and readerTick() reopens the book, or lists them, once it is.
  readerWaiting_ = true;
  readerCard_ = &cardWords();
  if (!readerListKept()) {
    r.listed = false;
    r.cardReady = false;
    r.shelf.clear();
  }
  readerTick();
  return Refresh::Fast;
}

Refresh App::readerTick() {
  if (screen_ != Screen::Reader || !readerWaiting_) return Refresh::None;
  if (!books_ || !books_->ready()) {
    // Not while the card is being looked at, after a first look: what it
    // finds may be what is said already.
    const CardWords* const words = &cardWords();
    if (words == readerCard_ || (files_ && files_->at() == CardAt::Checking)) return Refresh::None;
    readerCard_ = words;
    return Refresh::Fast;
  }
  readerWaiting_ = false;
  // Back in its book, with no list of the others until the library shows.
  if (readerReopen_) {
    readerReopen_ = false;
    if (readerReopenBook()) return Refresh::Fast;
  }
  readerList();
  return Refresh::Fast;
}

uint32_t App::readerLastBook() const {
  if (rd_ && rd_->open) return rd_->current.key;
  return readerState_ < 0 ? 0 : appPrefs_.get(readerState_, stateBook(0));
}

bool App::readerFindBook(uint32_t key, ReaderShelfBook& b) {
  ReaderData& r = reader();
  b = {};
  b.key = key;
  if (!books_) return false;
  // Its file's name is kept with its title, if the library ever listed it;
  // if not, the names on the card are gone through.
  const auto known = r.titles.find(key);
  if (known != r.titles.end() && !known->second.file.empty()) {
    const std::unique_ptr<book::Source> src = books_->open(known->second.file);
    if (src && readerBookKey(known->second.file, src->size()) == key) {
      b.file = known->second.file;
      b.size = src->size();
    }
  }
  if (b.file.empty()) {
    std::vector<book::BookFile> files;
    books_->list(files);
    for (const book::BookFile& f : files)
      if (readerBookKey(f.name, f.size) == key) {
        b.file = f.name;
        b.size = f.size;
        break;
      }
  }
  return !b.file.empty();
}

bool App::readerReopenBook() {
  ReaderData& r = reader();
  ReaderShelfBook b;
  if (!readerFindBook(readerReopenKey_, b)) {
    log("ui: reader reopen book=%08lx missing", static_cast<unsigned long>(readerReopenKey_));
    return false;
  }
  const auto known = r.titles.find(b.key);
  if (known != r.titles.end()) {
    b.title = known->second.title;
    b.author = known->second.author;
  }
  if (b.title.empty()) b.title = b.file.substr(0, b.file.size() - 5);  // the name without ".epub"
  if (!readerOpenBook(b, readerReopenPlace_, "reopen")) return false;
  if (known == r.titles.end()) {
    // Kept now, for the next time.
    if (!r.book.title().empty()) r.current.title = r.book.title();
    r.current.author = r.book.author();
    r.titles[b.key] = {r.book.title(), r.book.author(), b.file, true};
    writeReaderFile(kReaderTitlesFile, encodeReaderTitles(r.titles, {b.key}), static_cast<int>(r.titles.size()));
  }
  return true;
}

bool App::readerListKept() const {
  const ReaderData& r = reader();
  return r.listed && books_ && books_->ready() && books_->cardLooks() == r.looks;
}

void App::readerList() {
  ReaderData& r = reader();
  readerCard_ = nullptr;
  if (readerListKept()) {
    // The book read last is first now.
    readerSort();
    log("ui: reader list books=%d kept=1", static_cast<int>(r.shelf.size()));
    return;
  }
  r.shelf.clear();
  r.listed = false;
  r.cardReady = false;
  r.looks = books_ ? books_->cardLooks() : 0;
  std::vector<book::BookFile> files;
  const uint32_t began = books_ ? books_->nowMs() : 0;
  r.covers.forget();
  r.pictures.forget();
  if (!books_ || !books_->list(files)) {
    log("ui: reader list card=not_ready");
    return;
  }
  r.listed = r.cardReady = true;
  int read = 0, kept = 0;
  for (const book::BookFile& f : files) {
    ReaderShelfBook b;
    b.file = f.name;
    b.size = f.size;
    b.key = readerBookKey(f.name, f.size);
    auto known = r.titles.find(b.key);
    if (known == r.titles.end()) {
      // Opened once for its title: the directory, the container and the
      // package, not a chapter. One that does not open is tried again
      // after a restart.
      ReaderTitle t;
      std::unique_ptr<book::Source> src = books_->open(f.name);
      book::Book bk;
      if (src && bk.open(*src)) t = {bk.title(), bk.author(), f.name, true};
      if (t.read) ++kept;
      known = r.titles.emplace(b.key, t).first;
      ++read;
    }
    b.title = known->second.title;
    b.author = known->second.author;
    if (b.title.empty()) b.title = f.name.substr(0, f.name.size() - 5);  // the name without ".epub"
    r.shelf.push_back(b);
  }
  readerSort();
  log("ui: reader list books=%d read=%d ms=%lu", static_cast<int>(r.shelf.size()), read,
      static_cast<unsigned long>(books_->nowMs() - began));
  // The covers made before, and those of books gone removed (not when the
  // list is cut at its most, since the books past it are still there).
  r.covers.list(*books_);
  if (static_cast<int>(files.size()) < book::kMaxBooks) {
    std::vector<uint32_t> keys;
    for (const ReaderShelfBook& b : r.shelf) keys.push_back(b.key);
    if (const int pruned = r.covers.prune(*books_, keys)) log("ui: reader covers removed=%d", pruned);
    if (const int pruned = ReaderPictures::prune(*books_, keys)) log("ui: reader pictures removed=%d", pruned);
  }
  if (kept == 0 || !readerFiles_) return;
  std::vector<uint32_t> keys;
  for (const ReaderShelfBook& b : r.shelf) keys.push_back(b.key);
  writeReaderFile(kReaderTitlesFile, encodeReaderTitles(r.titles, keys), static_cast<int>(keys.size()));
}

bool App::readerOpenBook(const ReaderShelfBook& b, uint32_t place, const char* why) {
  ReaderData& r = reader();
  const ReaderShelfBook book = b;  // `b` may be an element of the shelf
  // The library's cover in hand stops: the book's reading comes first.
  static constexpr CoverJob::Kind kLibrary = CoverJob::Kind::Library;
  cancelCover("open", &kLibrary);
  r.open = false;
  r.web = false;
  r.pictures.forget();  // tried again, what failed while it was open last
  r.links.clear();
  r.chapter.clear();
  r.chapterSpine = -1;
  r.pagesSpine = -1;
  r.source = books_ ? books_->open(book.file) : nullptr;
  if (!r.source || !r.book.open(*r.source)) {
    const std::string why2 = r.source ? r.book.error() : "The card could not be read.";
    log("ui: reader open book=%08lx result=%s why=%s", static_cast<unsigned long>(book.key),
        r.source ? r.book.errorCode() : "no_file", why);
    if (!r.source) r.listed = false;  // the card is not what it was
    r.source.reset();
    openAlert(appTitle(AppId::Reader), fitLine(fonts::kBold, book.title, 360).c_str(), why2.c_str());
    return false;
  }
  r.open = true;
  r.mapped = r.contentsMapped = false;
  r.current = book;
  r.spine = std::min(readerPlaceSpine(place), readerSpines() - 1);
  r.offset = readerPlaceOffset(place);
  readerView_ = ReaderView::Page;
  readerContentsPage_ = 0;
  fullScreenBars_ = false;
  log("ui: reader open book=%08lx spine=%d/%d place=%lu why=%s", static_cast<unsigned long>(book.key), r.spine + 1,
      readerSpines(), static_cast<unsigned long>(r.offset), why);
  if (heapProbe_) heapProbe_("reader_open");
  return true;
}

// --- The page -------------------------------------------------------------------

void App::readerLoadChapter() const {
  ReaderData& r = reader();
  if (!r.open || r.chapterSpine == r.spine) return;
  r.chapterError.clear();
  if (r.web) return readerLoadWebPage();
  if (!r.book.loadChapter(r.spine, r.chapter)) {
    r.chapterError = r.book.error();
    r.chapter.clear();
  }
  r.chapterSpine = r.spine;
  r.pagesSpine = -1;
  log("ui: reader chapter spine=%d/%d bytes=%u blocks=%u result=%s", r.spine + 1, readerSpines(),
      static_cast<unsigned>(r.chapter.text.size()), static_cast<unsigned>(r.chapter.blocks.size()),
      r.chapterError.empty() ? "ok" : r.book.errorCode());
  if (heapProbe_) heapProbe_("reader_chapter");
}

Rect App::readerTextRect() const {
  const LineLayout l = layout();
  const int margin = readerMargin();
  if (fullScreen()) {
    // The whole screen, a margin on every side. The bars, shown, cover its
    // top and bottom, and so does the keyboard; it does not move for them. Turned, that is the whole
    // width too, in one column or two (readerColumns()).
    const Rect f = fullScreenRect();
    const int w = f.w - 2 * margin;
    return {f.x + (f.w - w) / 2, f.y + kMargin, w, std::max(l.line, f.h - 2 * kMargin)};
  }
  const int top = l.titleH() + l.px(kTextGap);
  const int bottom = contentBottom() - l.px(kTextGap);
  return {margin, top, area().w - 2 * margin, std::max(l.line, bottom - top)};
}

std::string App::readerPageText() const {
  ReaderData& r = reader();
  if (!r.open || !readerOnPage()) return {};
  const ReaderPages& p = readerPages();
  char n[32];
  std::snprintf(n, sizeof(n), "%d of %d", p.pageOf(r.offset) + 1, p.pages());
  return n;
}

std::string App::readerTitleValue(int tabRight) const {
  const bool dragged = readerLineShown();
  if (readerView_ != ReaderView::Contents && !dragged) return readerPageText();
  const chrome::TitleRow row = titleRow();
  const Font& bold = row.bold ? *row.bold : fonts::kBold;
  return fitLine(bold, dragged ? readerLineChapter(scroll_.target()) : reader().current.title,
                 area().w - tabRight - kTitleCountGap - chrome::kTitleValueInset);
}

const ReaderPages& App::readerPages() const {
  ReaderData& r = reader();
  readerLoadChapter();
  const fonts::Family& f = fonts::family(readerFont());
  const Rect tr = readerTextRect();
  const int line = readerPitch();
  const int indent = readerPref(kReaderPrefParagraphs) ? line : 0;
  const int columns = readerColumns(), gutter = readerGutter();
  if (r.pagesSpine != r.spine || r.pagesIndent != indent || r.pagesGlyphs != f.standard->glyphs || r.pagesW != tr.w || r.pagesH != tr.h ||
      r.pagesLine != line || r.pagesColumns != columns || r.pagesGutter != gutter) {
    // A page turned is short: less room above a chapter's heading.
    layoutChapter(r.chapter, ReaderType{f.standard, f.bold, line, turned(orientation()) ? 1 : 3, indent}, tr.w, tr.h,
                  r.pages, columns, gutter);
    r.pagesColumns = columns;
    r.pagesGutter = gutter;
    r.pagesIndent = indent;
    r.pagesSpine = r.spine;
    r.pagesGlyphs = f.standard->glyphs;
    r.pagesW = tr.w;
    r.pagesH = tr.h;
    r.pagesLine = line;
    if (columns > 1)
      log("ui: reader layout spine=%d pages=%d lines=%u w=%d h=%d line=%d columns=%d column=%d gutter=%d", r.spine + 1,
          r.pages.pages(), static_cast<unsigned>(r.pages.lines.size()), tr.w, tr.h, line, columns, r.pages.columnW,
          gutter);
    else
      log("ui: reader layout spine=%d pages=%d lines=%u w=%d h=%d line=%d", r.spine + 1, r.pages.pages(),
          static_cast<unsigned>(r.pages.lines.size()), tr.w, tr.h, line);
  }
  return r.pages;
}

Refresh App::readerTurn(int delta, const char* from) {
  ReaderData& r = reader();
  if (!r.open) return Refresh::None;
  // A page turned, by a key or the bar's Up or Down, hides full screen's
  // bars; at the book's ends that is all it changes.
  const Refresh hid = readerShowBars(false, from);
  const ReaderPages& p = readerPages();
  const int page = p.pageOf(r.offset);
  const int next = page + delta;
  if (next >= 0 && next < p.pages()) {
    r.offset = p.pageStart(next);
    log("ui: reader page to=%d/%d spine=%d/%d from=%s", next + 1, p.pages(), r.spine + 1, readerSpines(), from);
    return Refresh::Fast;
  }
  const int spine = r.spine + (delta > 0 ? 1 : -1);
  if (spine < 0 || spine >= readerSpines()) {
    log("ui: reader page unchanged at=%d/%d spine=%d/%d from=%s", page + 1, p.pages(), r.spine + 1,
        readerSpines(), from);
    return hid;
  }
  // Into the next chapter at its start, or back into the last page of the
  // one before.
  r.spine = spine;
  r.offset = 0;
  const ReaderPages& q = readerPages();
  if (delta < 0) r.offset = q.pageStart(q.pages() - 1);
  log("ui: reader page to=%d/%d spine=%d/%d from=%s", q.pageOf(r.offset) + 1, q.pages(), r.spine + 1,
      readerSpines(), from);
  return Refresh::Fast;
}

Refresh App::readerGoTo(int spine, const char* why) {
  ReaderData& r = reader();
  if (!r.open || spine < 0 || spine >= readerSpines()) return Refresh::None;
  r.spine = spine;
  r.offset = 0;
  readerView_ = ReaderView::Page;
  fullScreenBars_ = false;
  log("ui: reader goto spine=%d/%d why=%s", spine + 1, readerSpines(), why);
  return Refresh::Fast;
}

Refresh App::readerShowView(ReaderView v, const char* why) {
  ReaderData& r = reader();
  if (v != ReaderView::Library && !r.open) return Refresh::None;
  // A page comes back full screen, its bars hidden.
  fullScreenBars_ = false;
  if (v == ReaderView::Library) {
    // The place kept first, so the book heads the list.
    saveReaderState("library");
    readerView_ = v;
    readerListPage_ = 0;
    readerList();
    if (heapProbe_) heapProbe_("reader_library");
  } else if (v == ReaderView::Contents) {
    readerView_ = v;
    // The page with the entry for where the reader is.
    readerContentsPage_ = std::max(0, contentsRowOf(readerContents(), r.spine)) / readerRowsPerPage();
  } else {
    readerView_ = v;
  }
  log("ui: reader view=%s why=%s", kViewNames[static_cast<int>(v)], why);
  return Refresh::Fast;
}

// --- Lists ------------------------------------------------------------------------

int App::readerListTop() const { return layout().listTop(); }
int App::readerRowsPerPage() const {
  if (readerView_ == ReaderView::Library) return readerGrid().perPage();
  return std::max(1, (actionBarTop() - layout().px(8) - readerListTop()) / layout().rowH());
}

const ReaderMap& App::readerMap() const {
  ReaderData& r = reader();
  if (r.mapped) return r.map;
  r.mapped = r.open;
  r.map = ReaderMap();
  if (r.web) {
    readerLoadChapter();
    r.map.add(r.chapter.text.size());
    return r.map;
  }
  for (int i = 0; r.open && i < readerSpines(); ++i) r.map.add(r.book.chapterBytes(i));
  return r.map;
}

const std::vector<ReaderContentsRow>& App::readerContents() const {
  ReaderData& r = reader();
  readerMap();
  if (r.contentsMapped) return r.contents;
  r.contentsMapped = r.open;
  r.contents.clear();
  if (!r.open) return r.contents;
  if (r.web) {
    r.contents.push_back({0, 0});
    sizeContents(r.contents, r.map);
    return r.contents;
  }
  for (const book::ContentsEntry& e : r.book.contents()) r.contents.push_back({e.spine, e.depth});
  if (r.contents.empty())
    for (int i = 0; i < readerSpines(); ++i) r.contents.push_back({i, 0});
  sizeContents(r.contents, r.map);
  return r.contents;
}

std::string App::readerContentsTitle(size_t row) const {
  if (reader().web) return reader().current.title;
  const std::vector<book::ContentsEntry>& entries = reader().book.contents();
  return row < entries.size() ? entries[row].title : "Section " + std::to_string(row + 1);
}

uint64_t App::readerPosition(bool load) const {
  ReaderData& r = reader();
  if (load) readerLoadChapter();
  return readerMap().at(r.spine, r.offset, r.chapterSpine == r.spine ? r.chapter.text.size() : 0);
}

int App::readerRows() const {
  if (readerView_ == ReaderView::Library) return static_cast<int>(reader().shelf.size());
  return static_cast<int>(readerContents().size());
}

Rect App::readerDoneButton() const { return lowerLeftRow(0, kDoneW, kDoneLabel); }

int App::readerPageCount() const {
  if (readerView_ == ReaderView::Page) {
    if (!reader().open) return 1;
    return readerPages().pages();
  }
  return std::max(1, (readerRows() + readerRowsPerPage() - 1) / readerRowsPerPage());
}

int App::readerCurrentPage() const {
  switch (readerView_) {
    case ReaderView::Page:
      return reader().open ? readerPages().pageOf(reader().offset) : 0;
    case ReaderView::Library:
      return std::min(readerListPage_, readerPageCount() - 1);
    case ReaderView::Contents:
      return std::min(readerContentsPage_, readerPageCount() - 1);
  }
  return 0;
}

const char* App::readerTitle() const {
  ReaderData& r = reader();
  if (readerView_ == ReaderView::Contents) return "Contents";
  if (readerView_ == ReaderView::Library || !r.open) return appTitle(AppId::Reader);
  // The book's title, cut to leave the tab's ends, and the page's place
  // at the row's right with a gap before it, or a chapter's name in its
  // place (readerTitleValue()).
  const chrome::TitleRow row = titleRow();
  const Font& bold = row.bold ? *row.bold : fonts::kBold;
  const int count = Surface::textWidth(bold, readerPageText().c_str()) + chrome::kTitleValueInset;
  const int right = std::max(count, area().w * kTitleRight / 100);
  const std::string t = fitLine(bold, r.current.title, area().w - 36 - right - kTitleCountGap);
  std::snprintf(readerTitle_, sizeof(readerTitle_), "%s", t.c_str());
  return readerTitle_;
}

// --- Taps -------------------------------------------------------------------------

Refresh App::tapReader(int x, int y) {
  switch (readerView_) {
    case ReaderView::Page: {
      if (readerStripShown()) {
        // The strip with the bars, whose line takes its own touches.
        const ReaderStrip st = readerStrip();
        if (st.library.contains(x, y)) return readerShowView(ReaderView::Library, "strip");
        if (st.contents.contains(x, y)) return readerShowView(ReaderView::Contents, "strip");
        if (st.all.contains(x, y)) return Refresh::None;
      }
      if (const int turn = readerKeyAt(x, y)) return readerTurn(turn, "side_key");
      // A picture opens on the whole screen; with full screen's bars
      // shown, a tap hides them first, as anywhere on the page.
      if (!(fullScreen() && fullScreenBars_))
        if (const int pic = readerPictureAt(x, y); pic >= 0) return openReaderPicture(pic, "tap");
      if (readerSideKeys()) {
        // Anywhere else shows the bars, or hides them, and turns nothing.
        // Full screen Off, the title row always shows.
        if ((!fullScreen() || fullScreenBars_) && y < layout().titleH()) return Refresh::None;
        return readerShowBars(!fullScreenBars_, "tap");
      }
      if (fullScreen()) {
        // Full screen (docs/reader.md#full-screen): with the bars shown, a
        // tap on the page hides them and turns nothing (the title row took
        // its taps before here). Hidden, a tap near the top or the bottom
        // shows them; elsewhere the left third goes back and the rest on,
        // as without.
        const Rect f = fullScreenRect();
        if (fullScreenBars_) return y < layout().titleH() ? Refresh::None : readerShowBars(false, "tap");
        // Near the bottom: within 80 px of it, the device bar's thickness
        // when it was there.
        if (y < layout().titleH() || y >= f.bottom() - kReaderFootReach) return readerShowBars(true, "tap");
        return readerTurn(x < area().w / 3 ? -1 : +1, "tap");
      }
      // The left third of the page goes back; the rest goes on.
      if (y < layout().titleH()) return Refresh::None;
      return readerTurn(x < area().w / 3 ? -1 : +1, "tap");
    }
    case ReaderView::Library:
      return tapReaderLibrary(x, y);
    case ReaderView::Contents: {
      if (readerDoneButton().contains(x, y)) return readerShowView(ReaderView::Page, "done");
      if (y < readerListTop()) return Refresh::None;
      const int row = (y - readerListTop()) / layout().rowH();
      if (row >= readerRowsPerPage()) return Refresh::None;
      const std::vector<ReaderContentsRow>& rows = readerContents();
      const int i = readerCurrentPage() * readerRowsPerPage() + row;
      if (i >= static_cast<int>(rows.size())) return Refresh::None;
      return readerGoTo(rows[static_cast<size_t>(i)].spine, "contents");
    }
  }
  return Refresh::None;
}

// --- Options > Font… --------------------------------------------------------------

Refresh App::openReaderFont() {
  if (readerPrefsGroup() < 0) return Refresh::None;
  prefsDraft_.assign(1, readerPref(kReaderPrefFont));
  overlay_ = Overlay::ReaderFont;
  log("ui: dialog open name=reader_font");
  return Refresh::Fast;
}

Rect App::readerFontRect() const {
  const LineLayout l = layout();
  return footDialogRect(l.px(kFontTop) + l.px(kFontH) + l.px(kFontUnder) + l.buttonH() + l.px(24));
}

// System's box is as wide as its name needs, and the rest share what is left.
Rect App::readerFontBox(int choice) const {
  const LineLayout l = layout();
  const Rect r = readerFontRect();
  const int n = fonts::kAppFontChoiceCount, room = r.w - 2 * kFontSide - kFontGap * (n - 1);
  const Font& system = *fonts::family(settings_.fontFamily).standard;
  const int first = std::max(room / n, Surface::textWidth(system, fonts::kAppFontChoices[0]) + 2 * l.px(8));
  const int w = (room - first) / (n - 1);
  const int x = r.x + kFontSide + (choice > 0 ? first + kFontGap + (choice - 1) * (w + kFontGap) : 0);
  return {x, r.y + l.px(kFontTop), choice > 0 ? w : first, l.px(kFontH)};
}

Refresh App::tapReaderFont(int x, int y) {
  if (readerFontButton(0).contains(x, y)) {
    AppPrefs next = appPrefs_;
    next.set(readerPrefsGroup(), kReaderPrefFont, prefsDraft_[0]);
    const bool changed = changeAppPrefs(next, "ok");
    log("ui: dialog ok name=reader_font changed=%d", changed ? 1 : 0);
    return closeOverlay("ok");
  }
  if (readerFontButton(1).contains(x, y)) {
    log("ui: dialog cancel name=reader_font");
    return closeOverlay("cancel");
  }
  for (int i = 0; i < fonts::kAppFontChoiceCount; ++i) {
    if (!readerFontBox(i).contains(x, y)) continue;
    if (prefsDraft_[0] == static_cast<uint32_t>(i)) return Refresh::None;
    prefsDraft_[0] = static_cast<uint32_t>(i);
    return Refresh::Fast;
  }
  return Refresh::None;  // modal
}

void App::drawReaderFont(Surface& s) const {
  drawFootDialog(s, readerFontRect(), "Font");
  for (int i = 0; i < fonts::kAppFontChoiceCount; ++i) {
    const Rect b = readerFontBox(i);
    const bool chosen = prefsDraft_[0] == static_cast<uint32_t>(i);
    s.fill(b, kBlack);
    if (!chosen) s.fill({b.x + kFontBorder, b.y + kFontBorder, b.w - 2 * kFontBorder, b.h - 2 * kFontBorder}, kWhite);
    // System in the font it is now, each of the others in itself.
    const Font& f = *fonts::family(fonts::appFont(static_cast<uint32_t>(i), settings_.fontFamily)).standard;
    s.textCentered(f, b.x, b.w, b.y + (b.h - f.lineHeight) / 2, i == 0 ? fonts::kAppFontChoices[0] : "Abc",
                   chosen ? kWhite : kBlack);
  }
}

// --- Drawing ----------------------------------------------------------------------

void App::drawReader(Surface& s) const {
  ReaderData& r = reader();
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(readerFont());
  const Font& body = *fam.standard;
  const Font& bold = *fam.bold;
  const int rowH = l.rowH();
  const int textInset = (rowH - body.lineHeight) / 2 - 1;  // a row's text, a pixel above its middle
  if (readerView_ == ReaderView::Library) return drawReaderLibrary(s);
  if (readerView_ == ReaderView::Contents) {
    // Each with a line at its right as long as its part of the book, and on
    // the one where the reader is, a ball where that is.
    const std::vector<ReaderContentsRow>& rows = readerContents();
    const int current = contentsRowOf(rows, r.spine);
    uint64_t longest = 1;
    for (const ReaderContentsRow& row : rows) longest = std::max(longest, row.to - row.from);
    const int per = readerRowsPerPage();
    const int first = readerCurrentPage() * per;
    const int right = area().w - kSizeRight;
    for (int k = 0; k < per && first + k < static_cast<int>(rows.size()); ++k) {
      const ReaderContentsRow& row = rows[static_cast<size_t>(first + k)];
      const bool here = first + k == current;
      const int top = readerListTop() + k * rowH, middle = top + rowH / 2 - 1;
      const uint64_t size = row.to - row.from;
      const int w = size == 0 ? 0 : std::max<int>(kSizeMinW, static_cast<int>(size * kSizeW / longest));
      s.fill({right - w, middle - kSizeH / 2, w, kSizeH}, kBlack);
      if (here) {
        const uint64_t at = std::clamp(readerPosition(), row.from, row.to) - row.from;
        const int x = right - w + static_cast<int>(at * static_cast<uint64_t>(w) / std::max<uint64_t>(size, 1));
        constexpr int d = kSizeBall, ring = 2;
        s.fillEllipse(x - d / 2 - ring, middle - d / 2 - ring, d + 2 * ring, d + 2 * ring, kWhite);
        s.fillEllipse(x - d / 2, middle - d / 2, d, d, kBlack);
      }
      // Where the reader is, in Bold.
      const Font& f = here ? bold : body;
      const int x = kMargin + l.px(kContentsIndent) * std::min(row.depth, kContentsMaxDepth);
      const int room = right - w - x - (w > 0 ? kSizeGap : 0);
      s.text(f, x, top + textInset, fitLine(f, readerContentsTitle(static_cast<size_t>(first + k)), room).c_str(), kBlack);
    }
    chrome::actionButton(s, readerDoneButton(), "Done");
    return;
  }
  drawReaderPage(s);
}

void App::drawReaderPage(Surface& s) const {
  ReaderData& r = reader();
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(readerFont());
  const Font& body = *fam.standard;
  const Font& bold = *fam.bold;
  // A page. Dark, it is drawn light on black by the Reader itself, not
  // inverted after: what is over it (the bars, the strip, a menu or a
  // dialog, and their shadows) draws as it always does. With the system's
  // Dark appearance every page is dark, whatever Page says: the page is
  // drawn light here and turned over with the rest of the screen
  // (App::draw()), so it is never turned over twice.
  if (!r.open) return;
  const bool dark = readerDarkPage() && !chrome::dark();
  const uint8_t ink = dark ? kWhite : kBlack;
  if (dark) s.fill(readerPageRect(), kBlack);
  const Rect tr = readerTextRect();
  const ReaderPages& p = readerPages();
  if (!r.chapterError.empty()) {
    drawWrapped(s, body, tr.x, tr.y, tr.w, l.line, r.chapterError, ink);
  } else {
    const int page = p.pageOf(r.offset);
    const int indent = r.pagesIndent;
    std::string line;
    std::vector<PictureKey> held;
    for (uint32_t i = p.begin(page); i < p.end(page); ++i) {
      const ReaderLine& ln = p.lines[i];
      line.assign(r.chapter.text.data() + ln.start, ln.end - ln.start);
      const int y = tr.y + ln.y;
      // Its column's left and width: the text's, in one column.
      const int cx = tr.x + ln.column * p.columnStep, cw = p.columns > 1 ? p.columnW : tr.w;
      switch (ln.kind) {
        case ReaderLineKind::Text:
          s.text(body, cx + ln.x, y, line.c_str(), ink);
          break;
        case ReaderLineKind::Indented:
          s.text(body, cx + ln.x + indent, y, line.c_str(), ink);
          break;
        case ReaderLineKind::Heading:
          s.text(bold, cx + ln.x, y, line.c_str(), ink);
          break;
        case ReaderLineKind::Title:
          s.textTwice(bold, cx + cw / 2 - Surface::textWidth(bold, line.c_str()), y, line.c_str(), ink,
                      readerPref(kReaderPrefTitles) != 0);
          break;
        case ReaderLineKind::LongTitle:
          s.textCentered(bold, cx, cw, y, line.c_str(), ink);
          break;
        case ReaderLineKind::Subtitle:
          s.textCentered(body, cx, cw, y, line.c_str(), ink);
          break;
        case ReaderLineKind::Rule:
          s.fill({cx + (cw - kReaderRuleW) / 2, y, kReaderRuleW, kReaderRuleH}, ink);
          break;
        case ReaderLineKind::Picture:
          if (const ReaderPicture* box = p.pictureOf(i)) {
            drawReaderPicture(s, ln, *box, cx + ln.x, y, ink);
            held.push_back({picturePathKey(r.chapter.source(box->picture)), box->w, box->h});
          }
          break;
      }
    }
    // Only the page's pictures stay held.
    r.pictures.keepOnly(held);
    // A web page's links underlined: a solid line a pixel deep, two under
    // the baseline (docs/web.md).
    if (r.web) {
      std::vector<ReaderLinkBox> boxes;
      readerLinkBoxesShown(boxes);
      for (const ReaderLinkBox& b : boxes) s.fill({b.box.x, b.underline, b.box.w, 1}, ink);
    }
  }
  // The page's number in its chapter is in the title row (drawScreen()).
}

}  // namespace ui
