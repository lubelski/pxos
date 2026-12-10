// Files: the microSD card's folders, to look at (docs/files.md). A folder at
// a time: its path under the title, its folders and files, and the card's
// free space at the foot. A tap opens a folder or says what a file is.
// Nothing here can change the card (files.h), and no name or path from it is
// logged.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "fonts.h"
#include "icons.h"

namespace ui {

namespace {

// At Classic's line (LineLayout::px()).
constexpr int kStripPad = 21;   // the path's and the foot's line: the room round their text
constexpr int kStripX = 15;     // the path's left, and so in from the right
constexpr int kListGap = 9;     // from the path's rule to the first row
constexpr int kRowIconX = 18, kNameX = 72;
constexpr int kSizeGap = 24;    // between a name and its size
constexpr int kRowRight = 37;   // a size's right, clear of the scroll bar
constexpr int kRowTapRight = 28;  // the scroll bar's own

// With no card it is looked for this often while Files shows that: the slot
// has nothing to say that one went in.
constexpr uint32_t kLookMs = 5000;

// Details, at Classic's line: the rows' margins across, and the room over
// and under them, between the title and Done.
constexpr int kDetailsW = 464, kDetailsWideW = 600;
constexpr int kDetailsX = 16, kRowsTop = 21, kRowsBelow = 24;
constexpr int kDoneW[1] = {130};
constexpr const char* kDone[1] = {"Done"};

// What keeps the card from being read: as the card's check says it
// (storage::CardStatus::reason), then the words.
struct CardWords {
  const char* reason;
  const char* what;
  const char* then;
};
constexpr const char* kPutBack = "Take it out and put it back in.";
constexpr CardWords kCardWords[] = {
    {"no_card", "No card", "Put a microSD card in."},
    {"checking", "Checking the card…", ""},
    {"ejected", "Card ejected", "To use it again, tap Use card in Preferences > Storage."},
    {"exfat_unsupported", "Can't read this card", "It is exFAT. PxOS reads FAT32."},
    {"ntfs_unsupported", "Can't read this card", "It is NTFS. PxOS reads FAT32."},
    {"gpt_unsupported", "Can't read this card", "It is GPT. PxOS reads MBR."},
    {"no_filesystem", "Can't read this card", "PxOS reads FAT32 cards."},
    {"unknown_filesystem", "Can't read this card", "PxOS reads FAT32 cards."},
    {"read_failed", "Can't read this card", kPutBack},
    {"mount_failed", "Can't read this card", kPutBack},
    {"folder_move_failed", "Can't use this card", kPutBack},
    {"host_failed", "Can't read the card slot", "Restart in Preferences > Storage."},
};
constexpr int kNoCard = 0, kChecking = 1, kEjected = 2;

// The icons are drawn for Compact's line, 22 px; at another, each edge goes
// where it scales to.
int scaled(const LineLayout& l, int c) { return (c * l.line + 11) / 22; }
constexpr int kIconH = 20;

void folderIcon(Surface& s, int x, int y, const LineLayout& l) {
  const auto box = [&](int x0, int y0, int x1, int y1) {
    const int left = x + scaled(l, x0), top = y + scaled(l, y0);
    return Rect{left, top, x + scaled(l, x1) - left, y + scaled(l, y1) - top};
  };
  s.fill(box(0, 2, 10, 5), kBlack);
  s.fill(box(0, 4, 24, 19), kBlack);
  s.fill(box(2, 4, 8, 5), kWhite);
  uint8_t a, b;
  stippleTones(s, a, b);
  s.checker(box(2, 7, 22, 17), a, b);
}

// A page with its corner turned down, and lines on it when it is `text`.
void fileIcon(Surface& s, int x, int y, bool text, const LineLayout& l) {
  x += scaled(l, 4);
  const int w = scaled(l, 16), h = scaled(l, kIconH), t = scaled(l, 2), fold = scaled(l, 6), flat = w - fold;
  s.fill({x, y, w, h}, kBlack);
  s.fill({x + t, y + t, w - 2 * t, h - 2 * t}, kWhite);
  for (int i = 0; i < fold; ++i) {
    s.fill({x + flat + i, y + i, fold - i, 1}, kWhite);
    s.fill({x + flat + i - (t - 1), y + i, t, t}, kBlack);
  }
  if (!text) return;
  for (int k = 0; k < 3; ++k)
    s.fill({x + scaled(l, 4), y + scaled(l, 8 + 3 * k), scaled(l, k < 2 ? 8 : 6), scaled(l, 1)}, kBlack);
}

}  // namespace

// --- Where it is --------------------------------------------------------------

int App::filesCardWords() const {
  if (files_ && files_->at() == CardAt::Checking) return kChecking;
  if (!storage_) return kNoCard;
  if (storage_->ejected()) return kEjected;
  for (size_t i = 0; i < sizeof(kCardWords) / sizeof(kCardWords[0]); ++i)
    if (std::strcmp(storage_->card().reason, kCardWords[i].reason) == 0) return static_cast<int>(i);
  return kNoCard;
}

Refresh App::openFiles(const char* why) {
  screen_ = Screen::Files;
  filesFolder_ = false;
  filesWords_ = kChecking;
  fileList_ = FileList();
  filesPage_ = 0;
  // In the folder it was left in, since the last restart.
  filesWant_ = {.on = true, .path = filesPath_, .orRoot = true, .why = why};
  filesLookedMs_ = nowMs_ - kLookMs;
  filesTick();
  return Refresh::Fast;
}

Refresh App::filesTick() {
  if (screen_ != Screen::Files) return Refresh::None;
  const CardAt at = files_ ? files_->at() : CardAt::Out;
  if (at == CardAt::Checking) {
    filesStale_ = true;
    return Refresh::None;  // what is shown stays, until it is known
  }
  if (at == CardAt::Out) {
    const int words = filesCardWords();
    if (files_ && words != kEjected && nowMs_ - filesLookedMs_ >= kLookMs) {
      filesLookedMs_ = nowMs_;
      files_->look();
    }
    filesWant_ = {};
    filesPath_ = "/";
    if (!filesFolder_ && filesWords_ == words) return Refresh::None;
    filesFolder_ = false;
    filesWords_ = words;
    fileList_ = FileList();
    filesPage_ = 0;
    log("ui: files card=%s", kCardWords[words].reason);
    return Refresh::Fast;
  }
  if ((!filesFolder_ || filesStale_) && !filesWant_.on)
    filesWant_ = {.on = true, .path = filesPath_, .keep = true, .orRoot = true, .why = "card"};
  return filesWant_.on ? filesList() : Refresh::None;
}

Refresh App::filesGo(FilesWant want) {
  filesWant_ = std::move(want);
  filesWant_.on = true;
  // While the card is being looked at, filesTick() goes there after.
  return files_ && files_->at() == CardAt::In ? filesList() : Refresh::None;
}

Refresh App::filesList() {
  using storage::FolderRead;
  FileList got;
  FolderRead r = files_->list(filesWant_.path, filesHidden_, got);
  if (r == FolderRead::Failed && !filesWant_.again) {
    // The card may be out. If it is not, once more.
    filesWant_.again = true;
    files_->look();
    log("ui: files list ok=0 again=1 ms=%lu", static_cast<unsigned long>(got.ms));
    return Refresh::None;
  }
  if (r != FolderRead::Read && filesWant_.orRoot && filesWant_.path != "/") {
    // Gone since it was last shown.
    filesWant_.path = "/";
    filesWant_.keep = false;
    got = FileList();
    r = files_->list(filesWant_.path, filesHidden_, got);
  }
  const FilesWant want = std::move(filesWant_);
  filesWant_ = {};
  filesStale_ = false;
  log("ui: files list entries=%d folders=%d hidden=%d depth=%d more=%d ms=%lu ok=%d why=%s", got.count(),
      got.folders(), got.hidden, folderDepth(want.path), got.more ? 1 : 0, static_cast<unsigned long>(got.ms),
      r == FolderRead::Read ? 1 : 0, want.why);
  const bool here = filesFolder_ && filesPath_ == want.path;
  if (here && want.keep && r == filesRead_ && got.sameAs(fileList_)) return Refresh::None;
  // The page that shows what it is to show: the folder come up from, or what
  // was first on the page before.
  std::string show = want.select;
  if (here && want.keep && filesRowCount() > 0)
    show = filesRowName(std::min(filesPage_ * filesRowsPerPage(), filesRowCount() - 1));
  filesFolder_ = true;
  filesPath_ = want.path;
  filesRead_ = r;
  fileList_ = std::move(got);
  if (!here || !want.keep) filesPage_ = 0;
  if (const int i = show.empty() ? -1 : fileList_.find(show); i >= 0)
    filesPage_ = (i + (filesHasUp() ? 1 : 0)) / filesRowsPerPage();
  filesPage_ = std::min(filesPage_, filesPageCount() - 1);
  return Refresh::Fast;
}

Refresh App::filesShowHidden(bool on) {
  filesHidden_ = on;
  log("ui: files show_hidden=%d", on ? 1 : 0);
  if (!filesFolder_) return Refresh::None;
  return filesGo({.path = filesPath_, .keep = true, .why = "hidden"});
}

// --- The rows -----------------------------------------------------------------

int App::filesRowCount() const { return fileList_.count() + (filesHasUp() ? 1 : 0); }

const char* App::filesRowName(int row) const {
  if (filesHasUp() && row == 0) return "..";
  return fileList_.name(row - (filesHasUp() ? 1 : 0));
}

App::FilesLayout App::filesLayout() const {
  const LineLayout l = fonts::lineLayout(settings_.fontFamily);
  const int strip = l.line + l.px(kStripPad), text = l.px(kStripPad) / 2;
  FilesLayout f;
  f.pathTop = l.titleH() + text;
  f.listRule = l.titleH() + strip;
  f.listTop = f.listRule + 2 + l.px(kListGap);
  f.footRule = contentBottom() - strip - 2;
  f.footTop = f.footRule + 2 + text;
  return f;
}

int App::filesRowsPerPage() const {
  const FilesLayout f = filesLayout();
  return std::max(1, (f.bottom() - f.listTop) / fonts::lineLayout(settings_.fontFamily).rowH());
}

int App::filesPageCount() const {
  if (!filesFolder_) return 1;
  return std::max(1, (filesRowCount() + filesRowsPerPage() - 1) / filesRowsPerPage());
}

Refresh App::tapFiles(int x, int y) {
  const FilesLayout f = filesLayout();
  if (!filesFolder_ || y < f.listTop || x >= area().w - kRowTapRight) return Refresh::None;
  const int k = (y - f.listTop) / layout().rowH();
  if (k >= filesRowsPerPage()) return Refresh::None;
  return filesOpenRow(currentPage() * filesRowsPerPage() + k);
}

Refresh App::filesOpenRow(int row) {
  if (row < 0 || row >= filesRowCount()) return Refresh::None;
  if (filesHasUp() && row == 0)
    return filesGo({.path = folderAbove(filesPath_), .select = folderNameOf(filesPath_), .why = "up"});
  const int i = row - (filesHasUp() ? 1 : 0);
  if (fileList_.at(i).folder) return filesGo({.path = folderInside(filesPath_, fileList_.name(i)), .why = "open"});
  return openFileDetails(i);
}

void App::drawFiles(Surface& s) const {
  const LineLayout l = layout();
  const Font& body = fonts::kStandard;
  const int width = area().w;
  if (!filesFolder_) {
    const CardWords& w = kCardWords[filesWords_];
    chrome::emptyState(s, {0, l.titleH(), width, contentBottom() - l.titleH()}, w.what, w.then, l);
    return;
  }
  const FilesLayout f = filesLayout();
  s.text(body, kStripX, f.pathTop, fitFolderPath(body, filesPath_, width - 2 * kStripX).c_str(), kBlack);
  s.fill({0, f.listRule, width, 2}, kBlack);
  const int rows = filesRowsPerPage(), first = currentPage() * rows, right = width - kRowRight;
  for (int k = 0; k < rows && first + k < filesRowCount(); ++k) {
    const int row = first + k, top = f.listTop + k * l.rowH();
    const int i = row - (filesHasUp() ? 1 : 0);
    const bool folder = i < 0 || fileList_.at(i).folder;
    const std::string name = filesRowName(row);
    const int iconTop = top + (l.rowH() - scaled(l, kIconH)) / 2;
    int room = right - l.px(kNameX);
    if (folder) {
      folderIcon(s, l.px(kRowIconX), iconTop, l);
    } else {
      fileIcon(s, l.px(kRowIconX), iconTop, fileIsText(name), l);
      const std::string size = fileSizeText(fileList_.at(i).bytes);
      s.textRight(body, right, top + l.rowTextTop(), size.c_str(), kBlack);
      room -= Surface::textWidth(body, size.c_str()) + l.px(kSizeGap);
    }
    s.text(body, l.px(kNameX), top + l.rowTextTop(), fitFileName(body, name, room).c_str(), kBlack);
  }
  const char* nothing = filesRead_ == storage::FolderRead::Missing  ? "Folder not found"
                        : filesRead_ == storage::FolderRead::Failed ? "Can't read this folder"
                        : fileList_.count() == 0 && !fileList_.more ? "Empty folder"
                                                                    : nullptr;
  if (nothing) chrome::emptyState(s, {0, f.scrollTop(), width, f.bottom() - f.scrollTop()}, nothing, nullptr, l);
  // The space, or in a folder too large for the list that it is not all
  // there. With neither, the room stays, so that the list is where it is.
  char foot[64] = "";
  if (fileList_.more) {
    std::snprintf(foot, sizeof(foot), "First %d items shown", fileList_.count());
  } else if (storage_ && storage_->card().sizeBytes > 0) {
    char free[24], size[24];
    storage::formatBytes(storage_->card().freeBytes, free, sizeof(free));
    storage::formatBytes(storage_->card().sizeBytes, size, sizeof(size));
    std::snprintf(foot, sizeof(foot), "%s free of %s", free, size);
  }
  if (!foot[0]) return;
  s.fill({0, f.footRule, width, 2}, kBlack);
  s.textCentered(body, 0, width, f.footTop, foot, kBlack);
}

// --- Details ------------------------------------------------------------------

Refresh App::openFileDetails(int file) {
  fileDetail_ = file;
  overlay_ = Overlay::FileDetails;
  log("ui: dialog open name=file_details");
  return Refresh::Fast;
}

App::FileDetailsBox App::fileDetailsBox() const {
  const LineLayout l = layout();
  const Size a = area();
  const FileList::File& file = fileList_.at(fileDetail_);
  FileWords says = {
      {"Name:", fileList_.name(fileDetail_)}, {"Folder:", filesPath_}, {"Size:", fileSizeText(file.bytes)}};
  if (std::string changed = fileDateText(file.date, file.time); !changed.empty()) {
    changed[changed.find(", ") + 1] = '\n';  // the date, then the time
    says.emplace_back("Changed:", std::move(changed));
  }
  // Upright its foot is the alerts', the keyboard open or not; turned it is
  // in the middle.
  const bool wide = turned(orientation());
  const int rest = l.dialogTitleH() + l.px(kRowsTop) + l.px(kRowsBelow) + l.buttonH() + l.px(kRowsBelow);
  FileDetailsBox d;
  d.r.w = std::min(wide ? kDetailsWideW : kDetailsW, a.w - 16);
  d.r.x = (a.w - d.r.w) / 2;
  d.says = layoutFileDetails(says, fonts::kStandard, fonts::kBold, l, d.r.w - 2 * l.px(kDetailsX),
                             (wide ? a.h - 8 : dialogFoot() - 4) - rest);
  d.r.h = rest + d.says.height;
  d.r.y = std::max(4, wide ? (a.h - d.r.h) / 2 : dialogFoot() - d.r.h);
  d.done = chrome::DialogBox{d.r, l}.button(kDoneW, kDone, 0);
  return d;
}

Refresh App::tapFileDetails(int x, int y) {
  return fileDetailsBox().done.contains(x, y) ? closeOverlay("done") : Refresh::None;
}

void App::drawFileDetails(Surface& s) const {
  const FileDetailsBox d = fileDetailsBox();
  const LineLayout l = layout();
  chrome::dialogFrame(s, d.r, "Details", l);
  const int x = d.r.x + l.px(kDetailsX), top = d.r.y + l.dialogTitleH() + l.px(kRowsTop);
  for (const FileDetails::Row& row : d.says.rows) {
    s.textRight(*d.says.label, x + d.says.labelRight, top + row.top, row.label, kBlack);
    for (size_t k = 0; k < row.lines.size(); ++k)
      s.text(*d.says.text, x + d.says.textX, top + row.top + static_cast<int>(k) * d.says.line, row.lines[k].c_str(),
             kBlack);
  }
  chrome::commandButton(s, d.done, "Done", true, l);
}

}  // namespace ui
