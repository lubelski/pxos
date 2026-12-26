// Categories in Memos, Tasks and the launcher: the title row's picker,
// filtering, Edit Categories and its name dialog, questions and alerts, a
// memo's own picker, Memo Details, and the launcher's App > Category…. The
// model is store/categories.h; the lists' filters are in memos.h and
// tasks.h, the launcher's in app.cpp. docs/memos.md, docs/tasks.md and
// docs/launcher.md say it for people; the design is page "Categories" of
// the Figma file.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"

namespace ui {

namespace {

// The value a picker's choice stands for, besides categories and All.
constexpr uint32_t kEditCategoriesChoice = 0xFFFFFFFEu;

// The dialogs here are 464 px wide, centered across the area; upright they
// end where Set Time's does (App::dialogFoot(), 8 px above the area's
// bottom), or 8 px above the keyboard's rule when it is open; turned,
// centered in the area.
// Each is laid out for the screen's line (chrome::DialogBox): Classic's
// width scaled, and `h` tall as laid out.
constexpr int kCatDialogW = 464;
// The category dialogs' buttons sit 16 px above their foot.
constexpr int kCatBelow = 16;

Rect placeDialog(Size area, bool turnedHeld, bool kbBelow, int kbRuleY, int h, const LineLayout& l) {
  const int w = l.px(kCatDialogW);
  const int x = (area.w - w) / 2;
  if (turnedHeld) return {x, std::max(4, (area.h - h) / 2), w, h};
  const int bottom = kbBelow ? kbRuleY - 8 : area.h - 8;
  return {x, std::max(4, bottom - h), w, h};
}

// Edit Categories (design row 2a): a list of the person's categories, 50 px
// lines in a framed box, and OK, New, Rename and Delete… under it, four
// buttons across the same 408 px, each as wide as its label needs: in
// equal 102 px buttons "Rename" and "Delete…" (94 and 98 px) nearly filled
// theirs (owner, 2026-12-01).
constexpr int kCatRowH = 50;
constexpr int kCatListTop = 72;  // the box, from the dialog's top
constexpr int kCatButtonW[4] = {80, 88, 120, 120}, kCatButtonGap = 8;
constexpr int kCatMinRows = 3, kCatMaxRows = 7;
// The fixed parts: title band and gap, the box's padding, the buttons.
constexpr int kCatChrome = kCatListTop + 8 + 16 + 56 + 16;
// The same at a line: the box's top and padding and the gap scaled, then
// the buttons and the room under them (LineLayout::dialogH()).
int catChrome(const LineLayout& l) { return l.dialogH(kCatChrome, kCatBelow); }
// A line of the list: 50 px at Classic's, at least the touch floor.
int catRowH(const LineLayout& l) { return l.tapH(kCatRowH); }
constexpr const char* kCatButtons[4] = {"OK", "New", "Rename", "Delete…"};

// The name dialog: a field, OK and Cancel.
constexpr int kNameH = 232;
constexpr int kNameFieldTop = 80;

// A question or an alert over Edit Categories: an icon, up to four lines,
// the action and Cancel (or OK).
constexpr int kAskH = 296;

// Memo Details: the Category row, OK, Cancel and Delete… as Task Details'.
constexpr int kMemoDetailsH = 264;
constexpr int kMemoDetailsLabelRight = 176;
constexpr int kMemoDetailsCategoryTop = 96;

// `text` cut with an ellipsis to fit `width`.
std::string fitText(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) text.pop_back();
  while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
  if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
  return text + "…";
}

}  // namespace

// --- Which app, and what the list shows -------------------------------------------------

int App::catApp() const {
  if (screen_ == Screen::Launcher) return kCatLauncher;
  if (onRecords()) return records()->cat;
  return screen_ == Screen::Tasks || screen_ == Screen::TaskNote ? kCatTasks : kCatMemos;
}

uint32_t App::showing(int app) const {
  if (app == kCatLauncher) return launcherShowing_;
  if (app > kCatLauncher) return records()->showing;
  return app == kCatTasks ? tasksShowing_ : book_.filter();
}

void App::setShowing(int app, uint32_t category) {
  // A category gone (deleted, or not restored) shows All.
  if (category != kAllCategories && category != store::kUnfiled && !cats_.list(app).holds(category))
    category = kAllCategories;
  if (app == kCatLauncher) {
    launcherShowing_ = category;
  } else if (app > kCatLauncher) {
    records()->showing = category;
  } else if (app == kCatTasks) {
    tasksShowing_ = category;
  } else {
    book_.setFilter(category);
  }
}

bool App::titlePickerTaps() const {
  if (screen_ == Screen::Records || onRecord()) return records()->fields.categories;
  // The Reader's library, with more than one book to put in order.
  if (screen_ == Screen::Reader) return readerView_ == ReaderView::Library && reader().shelf.size() > 1;
  // The Browser's lists: which one shows.
  if (screen_ == Screen::Browser) return !browser().page;
  return screen_ == Screen::Launcher || screen_ == Screen::Memos || screen_ == Screen::MemoView ||
         screen_ == Screen::Tasks || (screen_ == Screen::Prefs && !prefsIndex_);
}

std::string App::titlePickerValue() const {
  switch (screen_) {
    case Screen::Launcher:
    case Screen::Memos:
    case Screen::Records:
    case Screen::Tasks: {
      const uint32_t c = showing(catApp());
      return c == kAllCategories ? std::string(store::kAllName) : catList().nameOf(c);
    }
    case Screen::MemoView:
      // Inside a memo, the memo's own category (design row 3).
      return catList().nameOf(draftCategory_);
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return catList().nameOf(records()->draft.category);
    case Screen::Prefs:
      // A panel's name: its picker lists every panel.
      return prefsPanelName(prefsPanel_);
    case Screen::Reader: {
      int n = 0;
      return readerOrders(n)[readerOrder()];
    }
    case Screen::Browser: {
      int n = 0;
      return browserListNames(n)[static_cast<int>(browser().shown)];
    }
    default:
      return store::kAllName;
  }
}

Refresh App::tapTitlePicker() {
  const std::string value = titlePickerValue();
  const chrome::TitleRow row = titleRow();
  const Font& bold = row.bold ? *row.bold : fonts::kBold;
  const Rect anchor = {area().w - 15 - Surface::textWidth(bold, value.c_str()), row.textTop, 0, 0};
  switch (screen_) {
    case Screen::Launcher:
    case Screen::Memos:
    case Screen::Records:
      return openPopup(PopupKind::ListCategory, 0, anchor);
    case Screen::Tasks:
      // A description being typed is saved first, as any tap elsewhere.
      if (taskEditing_ && !commitTaskEdit("picker"))
        return openAlert("Task", "Not saved", "The task store is full or not available.");
      return openPopup(PopupKind::ListCategory, 0, anchor);
    case Screen::MemoView:
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return openPopup(PopupKind::RecordCategory, 0, anchor);
    case Screen::Prefs:
      return openPopup(PopupKind::PrefsPanel, 0, anchor);
    case Screen::Reader:
      return openPopup(PopupKind::ReaderOrder, 0, anchor);
    case Screen::Browser:
      return openPopup(PopupKind::BrowserList, 0, anchor);
    default:
      return Refresh::None;
  }
}

std::string App::categoryLogName(uint32_t category) {
  return category == kAllCategories ? "all" : std::to_string(category);
}

int App::categoryChoices(bool all) const {
  catNames_.clear();
  catValues_.clear();
  const store::CategoryList& l = catList();
  if (all) {
    catNames_.push_back(store::kAllName);
    catValues_.push_back(kAllCategories);
  }
  for (int i = 0; i < l.count(); ++i) {
    catNames_.push_back(l.at(i).name);
    catValues_.push_back(l.at(i).number);
  }
  catNames_.push_back(store::kUnfiledName);
  catValues_.push_back(store::kUnfiled);
  catNames_.push_back("Edit Categories…");
  catValues_.push_back(kEditCategoriesChoice);
  catItems_.clear();
  for (const std::string& n : catNames_) catItems_.push_back(n.c_str());
  return static_cast<int>(catItems_.size());
}

Refresh App::categoryChosen(int index) {
  const int app = catApp();
  categoryChoices(popupKind_ == PopupKind::ListCategory);
  const uint32_t v = catValues_[static_cast<size_t>(index)];
  const Overlay under = popupDialog();
  if (v == kEditCategoriesChoice) return moreRefresh(closeRefresh(), openEditCategories(under));
  switch (popupKind_) {
    case PopupKind::ListCategory:
      // The list shows that category, from its first page.
      if (app == kCatLauncher) {
        showLauncherCategory(v, "picker");
        break;
      }
      setShowing(app, v);
      if (onRecords()) {
        records()->page = 0;
      } else if (app == kCatTasks) {
        tasksPage_ = 0;
      } else {
        memosPage_ = 0;
      }
      log("ui: category show app=%s category=%s", cats_.appName(app), categoryLogName(v).c_str());
      break;
    case PopupKind::RecordCategory: {
      if (onRecords()) {
        // The same of a card app's record. A new one is not kept for that
        // alone.
        records()->draft.category = v;
        if (!records()->draft.id) records()->kept.category = v;
        if (!records()->draft.id || commitRecord("category")) break;
        recordNotSaved();
        return closeRefresh();
      }
      // Moves the memo at once, as Palm's Memo Pad did. A new memo not
      // stored yet takes it when it is.
      if (draftCategory_ == v) break;
      draftCategory_ = v;
      bool stored = true;
      if (draftId_) book_.setCategory(draftId_, v, stored);
      log("ui: memo category id=%08lx category=%s stored=%d", static_cast<unsigned long>(draftId_),
          categoryLogName(v).c_str(), stored ? 1 : 0);
      if (!stored && storeOk_) {
        openAlert("Memo", "Not saved", "The memo store is full or not available.");
        return closeRefresh();
      }
      break;
    }
    case PopupKind::AppCategory:
      // Into the dialog's copy for the row's app; OK applies it.
      appCatDraft_[static_cast<size_t>(appCatRow_)] = v;
      log("ui: app category row=%d category=%s", appCatRow_, categoryLogName(v).c_str());
      overlay_ = under;
      return Refresh::Fast;
    case PopupKind::DetailsCategory:
      // Into the dialog's copy; OK applies it.
      if (app == kCatTasks) {
        detailsDraft_.category = v;
      } else {
        memoDetailsCat_ = v;
      }
      overlay_ = under;
      return Refresh::Fast;
    default:
      break;
  }
  return closeOverlay("chosen");
}

// --- Edit Categories -----------------------------------------------------------------------

Refresh App::openEditCategories(Overlay back) {
  catBack_ = back;
  catTop_ = 0;
  // The line chosen: the category showing or held, else the first.
  const store::CategoryList& l = catList();
  const uint32_t held = back == Overlay::TaskDetails   ? detailsDraft_.category
                        : back == Overlay::MemoDetails ? memoDetailsCat_
                        : back == Overlay::AppCategory ? appCatDraft_[static_cast<size_t>(appCatRow_)]
                        : screen_ == Screen::MemoView  ? draftCategory_
                        : onRecord()                   ? records()->draft.category
                                                       : showing(catApp());
  catSel_ = l.holds(held) ? held : l.count() > 0 ? l.at(0).number : 0;
  for (int i = 0; i < l.count(); ++i)
    if (l.at(i).number == catSel_ && i >= editCatsRows()) catTop_ = i - editCatsRows() + 1;
  overlay_ = Overlay::EditCategories;
  log("ui: dialog open name=edit_categories app=%s count=%d", cats_.appName(catApp()), l.count());
  return Refresh::Fast;
}

Refresh App::closeEditCategories() {
  log("ui: dialog ok name=edit_categories app=%s count=%d", cats_.appName(catApp()), catList().count());
  if (catBack_ == Overlay::None) return closeOverlay("ok");
  // Back to the Details it was opened from.
  overlay_ = catBack_;
  catBack_ = Overlay::None;
  return Refresh::Fast;
}

int App::editCatsRows() const {
  const int room = turned(orientation()) ? area().h - 8 : (kbBelow() ? kbRuleY() - 8 : dialogFoot()) - 4;
  const LineLayout l = layout();
  return std::max(kCatMinRows, std::min(kCatMaxRows, (room - catChrome(l)) / catRowH(l)));
}

Rect App::editCatsRect() const {
  const LineLayout l = layout();
  return placeDialog(area(), turned(orientation()), kbBelow(), kbRuleY(), catChrome(l) + editCatsRows() * catRowH(l), l);
}

Rect App::editCatsListRect() const {
  const chrome::DialogBox d = {editCatsRect(), layout()};
  return {d.x(16), d.y(kCatListTop), d.r.w - 2 * d.type.px(16), editCatsRows() * catRowH(d.type) + 8};
}

Rect App::editCatsButton(int i) const {
  return chrome::DialogBox{editCatsRect(), layout()}.button(kCatButtonW, kCatButtons, i, 16, kCatBelow, kCatButtonGap);
}

Refresh App::tapEditCategories(int x, int y) {
  const int app = catApp();
  const store::CategoryList& l = cats_.list(app);
  const Rect box = editCatsListRect();
  const int rows = editCatsRows();
  // The list's arrows, when it holds more than it shows.
  if (l.count() > rows && x >= box.right() - 48 && box.contains(x, y)) {
    if (y < box.y + 48 && catTop_ > 0) return page(-1);
    if (y >= box.bottom() - 48 && catTop_ + rows < l.count()) return page(+1);
  }
  if (box.contains(x, y)) {
    const int i = catTop_ + (y - box.y - 4) / catRowH(layout());
    if (i < 0 || i >= l.count() || i >= catTop_ + rows) return Refresh::None;
    if (l.at(i).number == catSel_) return Refresh::None;
    catSel_ = l.at(i).number;
    log("ui: categories choose number=%u", static_cast<unsigned>(catSel_));
    return Refresh::Fast;
  }
  if (editCatsButton(0).contains(x, y)) return closeEditCategories();
  if (editCatsButton(1).contains(x, y)) {
    // New at the limit says why; New is never greyed.
    if (l.full()) return askCategory(CatAsk::Limit);
    return openNameCategory(0, "");
  }
  const bool chosen = l.holds(catSel_);
  if (editCatsButton(2).contains(x, y)) {
    if (!chosen) return Refresh::None;
    return openNameCategory(catSel_, l.nameOf(catSel_));
  }
  if (editCatsButton(3).contains(x, y)) {
    if (!chosen) return Refresh::None;
    catFrom_ = catSel_;
    return askCategory(CatAsk::Delete);
  }
  return Refresh::None;  // modal
}

void App::drawEditCategories(Surface& s) const {
  const Rect r = editCatsRect();
  const LineLayout L = layout();
  const int rowH = catRowH(L);
  chrome::dialogFrame(s, r, "Edit Categories", L);
  const Rect box = editCatsListRect();
  s.strokeRoundRect(box.x, box.y, box.w, box.h, Corners::all(0), 2, kBlack);
  const store::CategoryList& l = catList();
  if (l.count() == 0) chrome::emptyState(s, box, "No categories", "Tap New to add one.", L);
  const int rows = editCatsRows();
  const bool arrows = l.count() > rows;
  const int textW = box.w - 32 - (arrows ? 40 : 0);
  for (int k = 0; k < rows; ++k) {
    const int i = catTop_ + k;
    if (i >= l.count()) break;
    const Rect row = {box.x + 4, box.y + 4 + k * rowH, box.w - 8 - (arrows ? 44 : 0), rowH};
    const bool sel = l.at(i).number == catSel_;
    if (sel) s.fill(row, kBlack);
    const std::string name = fitText(fonts::kStandard, l.at(i).name, textW);
    s.text(fonts::kStandard, row.x + 12, row.y + (rowH - fonts::kStandard.lineHeight) / 2, name.c_str(),
           sel ? kWhite : kBlack);
  }
  if (arrows) {
    // Up and down at the box's right: solid when there is more that way.
    const float ax = static_cast<float>(box.right() - 30);
    const uint8_t up = catTop_ > 0 ? kBlack : (s.gray() ? kLight : kWhite);
    const uint8_t down = catTop_ + rows < l.count() ? kBlack : (s.gray() ? kLight : kWhite);
    s.fillTriangle(ax, box.y + 30.0f, ax + 18, box.y + 30.0f, ax + 9, box.y + 16.0f, up);
    s.fillTriangle(ax, box.bottom() - 30.0f, ax + 18, box.bottom() - 30.0f, ax + 9, box.bottom() - 16.0f, down);
    if (up != kBlack) {
      const float pts[] = {ax, box.y + 30.0f, ax + 18, box.y + 30.0f, ax + 9, box.y + 16.0f, ax, box.y + 30.0f};
      s.polyline(pts, 4, 2, kBlack);
    }
    if (down != kBlack) {
      const float pts[] = {ax, box.bottom() - 30.0f, ax + 18, box.bottom() - 30.0f, ax + 9, box.bottom() - 16.0f,
                           ax, box.bottom() - 30.0f};
      s.polyline(pts, 4, 2, kBlack);
    }
  }
  for (int i = 0; i < 4; ++i) chrome::commandButton(s, editCatsButton(i), kCatButtons[i], i == 0, L);
}

// --- The name dialog -----------------------------------------------------------------------

Refresh App::openNameCategory(uint32_t renaming, const std::string& text) {
  catRenaming_ = renaming;
  catName_ = text;
  if (!kbOpen_) {
    // Typing a name opens the keyboard below the dialog; it closes again
    // with the dialog.
    setKeyboardOpen(true);
    catKbOpened_ = true;
  }
  kbLayout_ = lettersLayout();
  kbShift_ = renaming ? keyboard::Shift::Off : keyboard::Shift::Once;  // a name starts with a capital
  overlay_ = Overlay::NameCategory;
  log("ui: dialog open name=name_category mode=%s number=%u", renaming ? "rename" : "new",
      static_cast<unsigned>(renaming));
  return Refresh::Fast;
}

Rect App::nameCatRect() const {
  const LineLayout l = layout();
  return placeDialog(area(), turned(orientation()), kbBelow(), kbRuleY(), l.dialogH(kNameH, kCatBelow), l);
}

// The field: 56 px tall at Classic's line, at least the touch floor.
Rect App::nameCatField() const {
  const chrome::DialogBox d = {nameCatRect(), layout()};
  return {d.x(16), d.y(kNameFieldTop), d.r.w - 2 * d.type.px(16), d.type.tapH(56)};
}

Rect App::nameCatButton(int i) const {
  static constexpr int kW[2] = {124, 140};
  static constexpr const char* kLabels[2] = {"OK", "Cancel"};
  return chrome::DialogBox{nameCatRect(), layout()}.button(kW, kLabels, i, 16, kCatBelow);
}

Refresh App::tapNameCategory(int x, int y) {
  if (kbBelow() && y >= kbRuleY()) {
    const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY(), false);  // no Hide
    return k ? nameCategoryKey(*k) : Refresh::None;
  }
  if (nameCatButton(0).contains(x, y)) return nameCategoryOk();
  if (nameCatButton(1).contains(x, y)) {
    log("ui: dialog cancel name=name_category");
    return backToEditCategories();
  }
  return Refresh::None;  // modal
}

Refresh App::nameCategoryKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  using keyboard::Shift;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // the dialog's keyboard has none (App::kbHasHide())
      return modeKey(k);
    case KeyKind::Return:
      log("ui: kb key=return");
      return nameCategoryOk();
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (catName_.empty()) return Refresh::None;
      // A whole character, though the keyboard types one byte each.
      while (!catName_.empty() && (static_cast<unsigned char>(catName_.back()) & 0xC0) == 0x80) catName_.pop_back();
      if (!catName_.empty()) catName_.pop_back();
      return Refresh::Fast;
    case KeyKind::Tab:
      return Refresh::None;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      if (c == ' ') {
        log("ui: kb key=space");
      } else {
        log("ui: kb key=*");
      }
      // A name holds at most 15 characters, as Palm's did.
      if (store::nameLength(catName_) >= store::kMaxCategoryName) {
        log("ui: kb full name_chars=%u", static_cast<unsigned>(store::nameLength(catName_)));
        return Refresh::None;
      }
      catName_.push_back(c);
      if (kbShift_ == Shift::Once && k.kind == KeyKind::Char && c >= 'A' && c <= 'Z') kbShift_ = Shift::Off;
      return Refresh::Fast;
    }
  }
  return Refresh::None;
}

Refresh App::nameCategoryOk() {
  const int app = catApp();
  const std::string name = store::trimName(catName_);
  // An empty name, or only spaces, does nothing (decided: no odd states).
  if (name.empty()) {
    log("ui: dialog ok name=name_category result=empty");
    return Refresh::None;
  }
  const store::CategoryList& l = cats_.list(app);
  if (store::builtInName(name)) return askCategory(CatAsk::Taken);
  const store::Category* other = l.findName(name);
  if (catRenaming_ == 0) {
    if (other) return askCategory(CatAsk::Taken);
    if (l.full()) return askCategory(CatAsk::Limit);
    bool stored = true;
    const uint32_t n = cats_.add(app, name, stored);
    log("ui: dialog ok name=name_category mode=new number=%u", static_cast<unsigned>(n));
    if (n) catSel_ = n;
    backToEditCategories();
    return stored ? Refresh::Fast : askCategory(CatAsk::NotSaved);
  }
  if (other && other->number != catRenaming_) {
    // Onto a name that exists: the two merge, after asking.
    catFrom_ = catRenaming_;
    catTo_ = other->number;
    return askCategory(CatAsk::Merge);
  }
  bool stored = true;
  const bool ok = cats_.rename(app, catRenaming_, name, stored);
  log("ui: dialog ok name=name_category mode=rename number=%u renamed=%d", static_cast<unsigned>(catRenaming_),
      ok ? 1 : 0);
  // The records are not touched: their card files are written again.
  if (ok) recopyCategory(app, catRenaming_);
  catSel_ = catRenaming_;
  backToEditCategories();
  return stored ? Refresh::Fast : askCategory(CatAsk::NotSaved);
}

void App::drawNameCategory(Surface& s) const {
  const Rect r = nameCatRect();
  chrome::dialogFrame(s, r, catRenaming_ ? "Rename Category" : "New Category", layout());
  const Rect f = nameCatField();
  s.strokeRoundRect(f.x, f.y, f.w, f.h, Corners::all(6), 3, s.gray() ? kDark : kBlack);
  const std::string shown = fitText(fonts::kStandard, catName_, f.w - 32);
  const int top = f.y + (f.h - fonts::kStandard.lineHeight) / 2;
  const int end = s.text(fonts::kStandard, f.x + 16, top, shown.c_str(), kBlack);
  // The cursor, after the text.
  s.fill({end + 2, top + 2, 2, fonts::kStandard.lineHeight - 4}, kBlack);
  chrome::commandButton(s, nameCatButton(0), "OK", true, layout());
  chrome::commandButton(s, nameCatButton(1), "Cancel", false, layout());
}

Refresh App::backToEditCategories() {
  if (catKbOpened_) {
    catKbOpened_ = false;
    setKeyboardOpen(false);
  }
  // The line chosen stays in view.
  const store::CategoryList& l = catList();
  const int rows = editCatsRows();
  catTop_ = std::min(catTop_, std::max(0, l.count() - rows));
  for (int i = 0; i < l.count(); ++i) {
    if (l.at(i).number != catSel_) continue;
    if (i < catTop_) catTop_ = i;
    if (i >= catTop_ + rows) catTop_ = i - rows + 1;
  }
  if (!l.holds(catSel_)) catSel_ = l.count() > 0 ? l.at(0).number : 0;
  overlay_ = Overlay::EditCategories;
  return Refresh::Fast;
}

// --- Questions and alerts ------------------------------------------------------------------

Refresh App::askCategory(CatAsk what) {
  catAsk_ = what;
  // A name taken goes back to the name dialog, to change it; everything
  // else back to Edit Categories.
  catAskBack_ = what == CatAsk::Taken ? Overlay::NameCategory : Overlay::EditCategories;
  // The keyboard the name dialog opened stays only for a name to change.
  if (catAskBack_ == Overlay::EditCategories && catKbOpened_) {
    catKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::CategoryQuestion;
  static const char* const kNames[] = {"delete", "merge", "limit", "taken", "not_saved"};
  log("ui: alert open name=category_%s from=%u to=%u", kNames[static_cast<int>(what)], static_cast<unsigned>(catFrom_),
      static_cast<unsigned>(catTo_));
  return Refresh::Fast;
}

int App::recordsIn(int app, uint32_t n) const {
  if (app == kCatLauncher) return launcherAppsIn(n);
  if (app > kCatLauncher) return records()->book.countIn(n);
  return app == kCatTasks ? tasks_.countIn(n) : book_.countIn(n);
}

std::string App::recordsText(int app, int n) const {
  const char* one = app > kCatLauncher ? "record" : app == kCatLauncher ? "app" : app == kCatTasks ? "task" : "memo";
  const char* many = app > kCatLauncher ? "records" : app == kCatLauncher ? "apps" : app == kCatTasks ? "tasks" : "memos";
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

std::string App::catAskText() const {
  const int app = catApp();
  const store::CategoryList& l = cats_.list(app);
  switch (catAsk_) {
    case CatAsk::Delete: {
      const std::string name = l.nameOf(catFrom_);
      const int n = recordsIn(app, catFrom_);
      if (n == 0)
        return "Delete " + name + "? It holds no " +
               (app > kCatLauncher ? "records." : app == kCatLauncher ? "apps." : app == kCatTasks ? "tasks." : "memos.");
      return "Delete " + name + "? Its " + recordsText(app, n) + (n == 1 ? " moves" : " move") + " to Unfiled.";
    }
    case CatAsk::Merge: {
      const std::string from = l.nameOf(catFrom_), to = l.nameOf(catTo_);
      const int n = recordsIn(app, catFrom_);
      if (n == 0) return to + " exists. Merge " + from + " into it?";
      // "Travel's", and "Trips'" for a name that ends in s.
      const std::string whose = from + (!from.empty() && (from.back() == 's' || from.back() == 'S') ? "'" : "'s");
      return to + " exists. Move " + whose + " " + recordsText(app, n) + " into " + to + "?";
    }
    case CatAsk::Limit:
      return std::to_string(store::kMaxCategories) + " categories is the most. Delete one to make room.";
    case CatAsk::Taken: {
      const std::string name = store::trimName(catName_);
      if (store::builtInName(name)) return (store::sameName(name, store::kAllName) ? std::string(store::kAllName)
                                                                                   : std::string(store::kUnfiledName)) +
                                           " is built in. Choose another name.";
      const store::Category* c = l.findName(name);
      return (c ? c->name : name) + " exists. Choose another name.";
    }
    case CatAsk::NotSaved:
      return "Not saved. The store is full or not available.";
  }
  return "";
}

Rect App::catAskRect() const {
  const LineLayout l = layout();
  return placeDialog(area(), turned(orientation()), kbBelow(), kbRuleY(), l.dialogH(kAskH, kCatBelow), l);
}

Rect App::catAskButton(int i) const {
  static constexpr int kW[2] = {140, 140};
  const bool question = catAsk_ == CatAsk::Delete || catAsk_ == CatAsk::Merge;
  const char* const labels[2] = {question ? (catAsk_ == CatAsk::Delete ? "Delete" : "Merge") : "OK", "Cancel"};
  return chrome::DialogBox{catAskRect(), layout()}.button(kW, labels, i, 16, kCatBelow);
}

Refresh App::tapCategoryQuestion(int x, int y) {
  const bool question = catAsk_ == CatAsk::Delete || catAsk_ == CatAsk::Merge;
  const int app = catApp();
  if (question && catAskButton(1).contains(x, y)) {
    log("ui: alert cancel name=category");
    return backToEditCategories();
  }
  if (!catAskButton(0).contains(x, y)) return Refresh::None;  // modal
  if (!question) {
    log("ui: alert ok name=category");
    if (catAskBack_ == Overlay::NameCategory) {
      overlay_ = Overlay::NameCategory;
      return Refresh::Fast;
    }
    return backToEditCategories();
  }
  const uint32_t to = catAsk_ == CatAsk::Delete ? store::kUnfiled : catTo_;
  log("ui: alert %s name=category from=%u to=%u", catAsk_ == CatAsk::Delete ? "delete" : "merge",
      static_cast<unsigned>(catFrom_), static_cast<unsigned>(to));
  const bool saved = moveAndDrop(app, catFrom_, to);
  catSel_ = to;
  backToEditCategories();
  return saved ? Refresh::Fast : askCategory(CatAsk::NotSaved);
}

void App::drawCategoryQuestion(Surface& s) const {
  const Rect r = catAskRect();
  const bool question = catAsk_ == CatAsk::Delete || catAsk_ == CatAsk::Merge;
  const char* title = catAsk_ == CatAsk::Delete  ? "Delete Category"
                      : catAsk_ == CatAsk::Merge ? "Merge Categories"
                      : catAsk_ == CatAsk::Taken ? (catRenaming_ ? "Rename Category" : "New Category")
                      : catAsk_ == CatAsk::Limit ? "New Category"
                                                 : "Categories";
  const chrome::DialogBox d = {r, layout()};
  chrome::dialogFrame(s, r, title, d.type);
  // A question mark for a question, an exclamation mark for an alert, in a
  // circle as the Delete alert's, the same size in every font.
  const int ix = d.x(24), iy = d.y(80);
  chrome::alertMark(s, ix, iy, 56, question);
  const std::string msg = catAskText();
  std::vector<TextLine> lines;
  const int textX = ix + 56 + d.type.px(20), textW = r.right() - d.type.px(20) - textX;
  wrapText(fonts::kStandard, msg, textW, lines);
  const int lh = fonts::kStandard.lineHeight;
  for (size_t i = 0; i < lines.size() && i < 4; ++i) {
    std::string l = msg.substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start));
    while (!l.empty() && l.back() == ' ') l.pop_back();
    s.text(fonts::kStandard, textX, iy + 4 + static_cast<int>(i) * lh, l.c_str(), kBlack);
  }
  if (question) {
    chrome::commandButton(s, catAskButton(0), catAsk_ == CatAsk::Delete ? "Delete" : "Merge", true, d.type);
    chrome::commandButton(s, catAskButton(1), "Cancel", false, d.type);
  } else {
    chrome::commandButton(s, catAskButton(0), "OK", true, d.type);
  }
}

// --- Moving records ----------------------------------------------------------------------------

bool App::moveAndDrop(int app, uint32_t from, uint32_t to) {
  bool moved = true, dropped = true;
  const int n = app == kCatLauncher ? cats_.moveMembers(app, from, to, moved)
                : onRecords()       ? records()->book.moveCategory(from, to, moved)
                : app == kCatTasks  ? tasks_.moveCategory(from, to, moved)
                                    : book_.moveCategory(from, to, moved);
  cats_.remove(app, from, dropped);
  log("ui: category moved app=%s from=%u to=%u records=%d stored=%d", cats_.appName(app),
      static_cast<unsigned>(from), static_cast<unsigned>(to), n, moved ? 1 : 0);
  // Whatever showed or held `from` follows it: the list, the memo on
  // screen, a description being typed, Details' copies.
  const bool followed = showing(app) == from;
  if (followed) setShowing(app, to);
  if (app == kCatLauncher) {
    // The category shown is kept (as-launcher); App > Category…'s copy
    // follows too.
    if (followed) showLauncherCategory(to, "moved");
    for (uint32_t& c : appCatDraft_)
      if (c == from) c = to;
  } else if (onRecords()) {
    CardAppRecords& r = *records();
    for (RecordItem* it : {&r.draft, &r.kept})
      if (it->category == from) it->category = to;
    if (screen_ == Screen::Records) r.page = std::min(r.page, pageCount() - 1);
  } else if (app == kCatTasks) {
    if (taskEdit_.category == from) taskEdit_.category = to;
    if (detailsDraft_.category == from) detailsDraft_.category = to;
    tasksPage_ = std::min(tasksPage_, taskPages() - 1);
  } else {
    if (draftCategory_ == from) draftCategory_ = to;
    if (memoDetailsCat_ == from) memoDetailsCat_ = to;
    memosPage_ = std::min(memosPage_, std::max(1, (book_.count() + listRowsPerPage() - 1) / listRowsPerPage()) - 1);
  }
  return moved && dropped;
}

void App::recopyCategory(int app, uint32_t n) {
  // The launcher's apps are not records: categories.txt, written again at
  // any change, names their categories.
  if (app == kCatLauncher) return;
  if (onRecords()) {
    records()->book.recopyCategory(n);
  } else if (app == kCatTasks) {
    tasks_.recopyCategory(n);
  } else {
    book_.recopyCategory(n);
  }
}

// --- App > Category… --------------------------------------------------------------------------
//
// Design page "Categories", rows 6c and R2-6c (Proposal A): a dialog titled
// Category listing every app A to Z, each with its own picker of the
// launcher's categories (Unfiled, then Edit Categories…, no All), and OK
// and Cancel. Rows 64 px apart, the first 68 px down; the name at 24 px in,
// the picker's chevron at 242. The dialog grows a row per app, its bottom
// at y 694 upright (8 px above the keyboard's rule when it is open), and
// stops growing when it would reach y 22: then it pages, eight apps a page
// upright and five turned, with the launcher's scroll bar inside its right
// edge showing where the page is. Up, Down, the side buttons and the
// scroll bar's arrows turn a page. Choices are kept across pages; OK
// applies them all, Cancel drops them all.

namespace {
constexpr int kAppCatFirstRow = 68, kAppCatPitch = 64;
constexpr int kAppCatNameX = 24, kAppCatChevronX = 242, kAppCatValueX = 272;
constexpr int kAppCatBottom = 694, kAppCatTop = 22;
// Under the rows: a gap, the buttons and the space below them; turned,
// where the screen is short, 4 px and 8 px (R2-6c's turned frame).
constexpr int kAppCatChrome = kAppCatFirstRow + 12 + 56 + 24;
constexpr int kAppCatCompactChrome = kAppCatFirstRow + 4 + 56 + 8;
// The scroll bar's middle, from the dialog's right edge.
constexpr int kAppCatBarInset = 20;
}  // namespace

// Laid out for the screen's line: Classic's places scaled, each row at
// least the touch floor (64 px at Classic's line).
namespace {
int appCatPitch(const LineLayout& l) { return l.tapH(kAppCatPitch); }
int appCatChrome(const LineLayout& l) { return l.dialogH(kAppCatChrome, 24); }
int appCatCompactChrome(const LineLayout& l) { return l.dialogH(kAppCatCompactChrome, 8); }
}  // namespace

// The height the dialog may take, and whether its parts are compact.
int App::appCatRows() const {
  const LineLayout l = layout();
  const int n = static_cast<int>(launcherApps_->size());
  const int room = turned(orientation()) ? area().h - 16 : (kbBelow() ? kbRuleY() - 8 : kAppCatBottom) - kAppCatTop;
  const int full = (room - appCatChrome(l)) / appCatPitch(l);
  if (n <= full) return std::max(1, n);
  const int compact = (room - appCatCompactChrome(l)) / appCatPitch(l);
  return std::max(1, std::max(full, compact));
}

int App::appCatPages() const {
  const int n = static_cast<int>(launcherApps_->size()), rows = appCatRows();
  return std::max(1, (n + rows - 1) / rows);
}

Rect App::appCatRect() const {
  const LineLayout l = layout();
  const int rows = appCatRows();
  const int room = turned(orientation()) ? area().h - 16 : (kbBelow() ? kbRuleY() - 8 : kAppCatBottom) - kAppCatTop;
  const int full = appCatChrome(l) + rows * appCatPitch(l);
  const int h = full <= room ? full : appCatCompactChrome(l) + rows * appCatPitch(l);
  const int w = l.px(kCatDialogW);
  const int x = (area().w - w) / 2;
  if (turned(orientation())) return {x, 8 + (room - h) / 2, w, h};
  const int bottom = kbBelow() ? kbRuleY() - 8 : kAppCatBottom;
  return {x, bottom - h, w, h};
}

Rect App::appCatRow(int k) const {
  const chrome::DialogBox d = {appCatRect(), layout()};
  const LineLayout& l = d.type;
  const int right = appCatPages() > 1 ? d.r.right() - l.px(kAppCatBarInset + 16) : d.r.right() - l.px(8);
  const int left = d.x(8);
  return {left, d.y(kAppCatFirstRow - 16) + k * appCatPitch(l), right - left, appCatPitch(l)};
}

Rect App::appCatPicker(int k) const {
  const Rect row = appCatRow(k);
  const int x = chrome::DialogBox{appCatRect(), layout()}.x(kAppCatChevronX - 12);
  return {x, row.y, row.right() - x, row.h};
}

Rect App::appCatButton(int i) const {
  static constexpr int kW[2] = {140, 140};
  static constexpr const char* kLabels[2] = {"OK", "Cancel"};
  const chrome::DialogBox d = {appCatRect(), layout()};
  const LineLayout& l = d.type;
  const int rowsH = appCatRows() * appCatPitch(l);
  const bool compact = d.r.h < appCatChrome(l) + rowsH;
  const int top = d.y(kAppCatFirstRow) + rowsH + l.px(compact ? 4 : 12);
  return chrome::rowButton(l, d.x(16), top, l.buttonH(), kW, kLabels, i);
}

// The scroll bar's span: from the first row's top to the last row's bottom.
Rect App::appCatArrow(bool up) const {
  const chrome::DialogBox d = {appCatRect(), layout()};
  const int top = d.y(kAppCatFirstRow - 18);
  const int bottom = d.y(kAppCatFirstRow) + appCatRows() * appCatPitch(d.type) - d.type.px(6);
  return chrome::scrollArrowIn(up, top, bottom, d.r.right() - d.type.px(kAppCatBarInset));
}

Refresh App::openAppCategory() {
  const int n = static_cast<int>(launcherApps_->size());
  appCatDraft_.assign(static_cast<size_t>(n), store::kUnfiled);
  for (int i = 0; i < n; ++i) appCatDraft_[static_cast<size_t>(i)] = launcherAppCategory(i);
  appCatPage_ = 0;
  appCatRow_ = 0;
  overlay_ = Overlay::AppCategory;
  log("ui: dialog open name=app_category apps=%d rows=%d pages=%d", n, appCatRows(), appCatPages());
  return Refresh::Fast;
}

Refresh App::appCatPage(int delta) {
  const int next = std::max(0, std::min(appCatPages() - 1, appCatPage_ + delta));
  if (next == appCatPage_) return Refresh::None;
  appCatPage_ = next;
  log("ui: app category page=%d/%d", appCatPage_ + 1, appCatPages());
  return Refresh::Fast;
}

Refresh App::tapAppCategory(int x, int y) {
  const int n = static_cast<int>(launcherApps_->size()), rows = appCatRows();
  if (appCatPages() > 1) {
    if (appCatArrow(true).contains(x, y)) return appCatPage(-1);
    if (appCatArrow(false).contains(x, y)) return appCatPage(+1);
  }
  for (int k = 0; k < rows; ++k) {
    const int i = appCatPage_ * rows + k;
    if (i >= n) break;
    if (!appCatRow(k).contains(x, y)) continue;
    appCatRow_ = i;
    const Rect row = appCatRow(k);
    const LineLayout l = layout();
    return openPopup(PopupKind::AppCategory, i,
                     {appCatRect().x + l.px(kAppCatValueX), row.y + (row.h - l.line + 1) / 2, 0, 0});
  }
  if (appCatButton(0).contains(x, y)) {
    std::vector<std::pair<std::string, uint32_t>> members;
    int changed = 0;
    for (int i = 0; i < n; ++i) {
      const uint32_t c = appCatDraft_[static_cast<size_t>(i)];
      changed += c != launcherAppCategory(i) ? 1 : 0;
      members.push_back({(*launcherApps_)[static_cast<size_t>(i)].key, c});
    }
    bool stored = true;
    cats_.setMembers(kCatLauncher, members, stored);
    log("ui: dialog ok name=app_category changed=%d stored=%d", changed, stored ? 1 : 0);
    // The launcher stays on the category it showed, from its first page
    // when what it shows changed.
    if (changed) launcherPage_ = 0;
    if (!stored && catsStoreOk_) {
      openAlert("Category", "Not saved", "The store is full or not available.");
      return closeRefresh();
    }
    return closeOverlay("ok");
  }
  if (appCatButton(1).contains(x, y)) {
    log("ui: dialog cancel name=app_category");
    return closeOverlay("cancel");
  }
  return Refresh::None;  // modal
}

void App::drawAppCategory(Surface& s) const {
  const Rect r = appCatRect();
  const chrome::DialogBox d = {r, layout()};
  const LineLayout& L = d.type;
  chrome::dialogFrame(s, r, "Category", L);
  const int n = static_cast<int>(launcherApps_->size()), rows = appCatRows();
  const store::CategoryList& l = cats_.list(kCatLauncher);
  const bool arrows = appCatPages() > 1;
  for (int k = 0; k < rows; ++k) {
    const int i = appCatPage_ * rows + k;
    if (i >= n) break;
    const Rect row = appCatRow(k);
    // The text in the row's middle: 16 px down at Classic's line.
    const int top = row.y + (row.h - L.line + 1) / 2;
    const LauncherApp& a = (*launcherApps_)[static_cast<size_t>(i)];
    const std::string name = fitText(fonts::kStandard, a.title, L.px(kAppCatChevronX - kAppCatNameX - 16));
    s.text(fonts::kStandard, d.x(kAppCatNameX), top, name.c_str(), kBlack);
    chrome::chevronDown(s, d.x(kAppCatChevronX), top + L.px(13));
    const std::string value = fitText(fonts::kStandard, l.nameOf(appCatDraft_[static_cast<size_t>(i)]),
                                      row.right() - d.x(kAppCatValueX) - L.px(8));
    s.text(fonts::kStandard, d.x(kAppCatValueX), top, value.c_str(), kBlack);
  }
  if (arrows) {
    // The launcher's scroll bar, inside the dialog's right edge.
    const int top = d.y(kAppCatFirstRow - 18);
    const int bottom = d.y(kAppCatFirstRow) + rows * appCatPitch(L) - L.px(6);
    chrome::scrollBarIn(s, appCatPage_, appCatPages(), top, bottom, r.right() - L.px(kAppCatBarInset));
  }
  chrome::commandButton(s, appCatButton(0), "OK", true, L);
  chrome::commandButton(s, appCatButton(1), "Cancel", false, L);
}

// --- Memo Details ---------------------------------------------------------------------------

Refresh App::openMemoDetails() {
  memoDetailsCat_ = draftCategory_;
  overlay_ = Overlay::MemoDetails;
  log("ui: dialog open name=memo_details id=%08lx", static_cast<unsigned long>(draftId_));
  return Refresh::Fast;
}

Rect App::memoDetailsRect() const {
  const LineLayout l = layout();
  return placeDialog(area(), turned(orientation()), kbBelow(), kbRuleY(), l.dialogH(kMemoDetailsH), l);
}

Rect App::memoDetailsCategory() const {
  const chrome::DialogBox d = {memoDetailsRect(), layout()};
  const std::string value = cats_.list(kCatMemos).nameOf(memoDetailsCat_);
  return chrome::pickerRowRect(d.x(kMemoDetailsLabelRight), d.y(kMemoDetailsCategoryTop), value.c_str(), d.type);
}

// OK, Cancel and Delete…, as Task Details'.
Rect App::memoDetailsButton(int i) const {
  static constexpr int kW[3] = {124, 140, 136};
  static constexpr const char* kLabels[3] = {"OK", "Cancel", "Delete…"};
  return chrome::DialogBox{memoDetailsRect(), layout()}.button(kW, kLabels, i);
}

Refresh App::tapMemoDetails(int x, int y) {
  if (memoDetailsCategory().contains(x, y)) {
    const chrome::DialogBox d = {memoDetailsRect(), layout()};
    return openPopup(PopupKind::DetailsCategory, 0,
                     {d.x(kMemoDetailsLabelRight) + 48, d.y(kMemoDetailsCategoryTop), 0, 0});
  }
  if (memoDetailsButton(0).contains(x, y)) {
    const bool changed = memoDetailsCat_ != draftCategory_;
    log("ui: dialog ok name=memo_details id=%08lx changed=%d", static_cast<unsigned long>(draftId_), changed ? 1 : 0);
    if (changed) {
      draftCategory_ = memoDetailsCat_;
      bool stored = true;
      if (draftId_) book_.setCategory(draftId_, draftCategory_, stored);
      log("ui: memo category id=%08lx category=%s stored=%d", static_cast<unsigned long>(draftId_),
          categoryLogName(draftCategory_).c_str(), stored ? 1 : 0);
      if (!stored && storeOk_) {
        openAlert("Memo", "Not saved", "The memo store is full or not available.");
        return closeRefresh();
      }
    }
    return closeOverlay("ok");
  }
  if (memoDetailsButton(1).contains(x, y)) {
    log("ui: dialog cancel name=memo_details");
    return closeOverlay("cancel");
  }
  if (memoDetailsButton(2).contains(x, y)) {
    deleting_ = Deleting::Memo;
    deleteReturn_ = Overlay::MemoDetails;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Memo\"");
    return Refresh::Fast;
  }
  return Refresh::None;  // modal
}

void App::drawMemoDetails(Surface& s) const {
  const chrome::DialogBox d = {memoDetailsRect(), layout()};
  chrome::dialogFrame(s, d.r, "Memo Details", d.type);
  chrome::pickerRow(s, d.x(kMemoDetailsLabelRight), d.y(kMemoDetailsCategoryTop), "Category:",
                    cats_.list(kCatMemos).nameOf(memoDetailsCat_).c_str(), d.type);
  chrome::commandButton(s, memoDetailsButton(0), "OK", true, d.type);
  chrome::commandButton(s, memoDetailsButton(1), "Cancel", false, d.type);
  chrome::commandButton(s, memoDetailsButton(2), "Delete…", false, d.type);
}

}  // namespace ui
