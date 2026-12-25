// A card app that is a list of records (card_fields.h): the list, with its
// category picker and its script's line at the foot; a record's page, which
// shows what is in it; its form, with the keyboard docked below; and its
// note, in the memo editor (app.cpp). Nothing here knows what any one app
// is: it goes by the fields' types. docs/card-apps.md says it for people.
#include <algorithm>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

constexpr int kMargin = 16;     // a list's left edge, as Tasks'
constexpr int kListRight = 36;  // and its right, clear of the scroll bar
constexpr int kColumnGap = 16;
constexpr int kBoxW = 28;       // a yes-no's box, Tasks' check box
constexpr int kButtonW[2] = {130, 150};
constexpr const char* kPageButtons[2] = {"Done", "Edit"};
constexpr const char* kFormButtons[2] = {"Done", "Delete…"};
// A record with nothing in its title's fields.
constexpr const char* kNoTitle = "(Blank)";

// Whether a record's page has a line for a field: it holds something, which
// the page's heading (fields `used`) does not say.
bool onPage(const CardField& f, std::string_view value, int at, const std::vector<int>& used) {
  return f.type != FieldType::Note && (f.type == FieldType::YesNo || !value.empty()) &&
         std::find(used.begin(), used.end(), at) == used.end();
}

// `text` wrapped, at most `most` lines.
std::vector<std::string> wrapped(const Font& f, const std::string& text, int width, size_t most) {
  std::vector<TextLine> lines;
  wrapText(f, text, std::max(40, width), lines);
  std::vector<std::string> out;
  for (size_t i = 0; i < lines.size() && i < most; ++i)
    out.push_back(text.substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start)));
  return out;
}

}  // namespace

// --- The app ---------------------------------------------------------------------

Refresh App::openRecords(CardFields fields, const std::string& script) {
  const std::string name = store::cardRecordsName(card_->app.key);
  if (!cardRecords_) return cardAppFailed("Its records can't be kept.", "The store is not available.");
  // A file of them that does not read is not shown as an empty list.
  if (const store::Collection* c = cardRecords_->get(name); c && !c->usable())
    return cardAppFailed("Its records can't be read.", "They were left as they are.");
  card_->records = std::make_unique<CardAppRecords>(std::move(fields), *cardRecords_, name);
  CardAppRecords& r = *card_->records;
  if (r.fields.categories) {
    r.cat = cats_.join(name);
    cats_.seed(r.cat, r.fields.seeds);
  }
  screen_ = Screen::Records;
  card_->shown = true;
  log("ui: card records app=%s count=%d", card_->app.key.c_str(), static_cast<int>(r.book.all().size()));
  if (script.empty()) return Refresh::Fast;
  r.script = true;
  card_->vm.setRecords(&r.fields, &r.book, true, 0);
  if (!card_->vm.start(script, card_->state)) return recordScriptFailed();
  updateFoot();
  return Refresh::Fast;
}

// A script that goes wrong is not run again until the app is opened again;
// its records are there all the same.
Refresh App::recordScriptFailed() {
  records()->script = false;
  records()->foot.clear();
  const std::string &where = card_->vm.errorWhere(), &what = card_->vm.errorWhat();
  log("ui: card app=%s failed at=\"%s\" what=\"%s\"", card_->app.key.c_str(), where.c_str(), what.c_str());
  if (restoring_) return Refresh::Fast;  // at a wake it goes on without a word
  return openAlert(card_->app.name.c_str(), where.c_str(), what.c_str());
}

bool App::updateFoot() {
  CardAppRecords& r = *records();
  const uint32_t changes = r.book.changes();
  if (!r.script || (r.footMade && r.footChanges == changes && r.footShowing == r.showing)) return true;
  r.footMade = true;
  r.footChanges = changes;
  r.footShowing = r.showing;
  card_->vm.setClock(clockKnown_, now(nowMs_), timeFormat());
  card_->vm.setRecords(&r.fields, &r.book, r.showing == kAllCategories, r.showing);
  if (card_->vm.footer(r.foot, card_->state)) return true;
  recordScriptFailed();
  return false;
}

std::string App::recordWord() const {
  std::string w = records()->fields.one;
  if (!w.empty() && w[0] >= 'a' && w[0] <= 'z') w[0] = static_cast<char>(w[0] - 'a' + 'A');
  return w;
}

const chrome::Menu* App::recordMenus(int& count) const {
  const CardAppRecords& r = *records();
  r.menuNames[0] = "New " + recordWord();
  r.menuNames[1] = "Delete " + recordWord() + "…";
  if (screen_ == Screen::RecordNote) r.menuNames[0] = "Delete Note…";
  for (int i = 0; i < 2; ++i) r.menuItems[i] = r.menuNames[i].c_str();
  r.options.clear();
  if (screenAppPrefs() == kCardAppPrefs) r.options.push_back("Preferences…");
  r.options.push_back("About");
  r.menus[0] = {"Record", r.menuItems, onRecord() && r.draft.id ? 2 : 1};
  r.menus[1] = {"Options", r.options.data(), static_cast<int>(r.options.size())};
  count = 2;
  return r.menus;
}

Refresh App::recordMenuItem(int item) {
  if (screen_ == Screen::RecordNote) return memoSecondButton();
  if (item == 1) return askDeleteRecord();
  const bool ok = commitRecord("menu");
  return ok ? newRecord() : recordNotSaved();
}

// --- The list -------------------------------------------------------------------

const store::List<int>& App::recordList() const {
  return records()->book.list(records()->showing == kAllCategories, records()->showing);
}

int App::recordRowsPerPage() const {
  const LineLayout l = layout();
  return std::max(1, (actionBarTop() - l.listTop()) / l.rowH());
}

void App::showRecordList(uint32_t id) {
  CardAppRecords& r = *records();
  screen_ = Screen::Records;
  const store::List<int>& list = recordList();
  for (size_t i = 0; i < list.size(); ++i)
    if (id && r.book.all()[static_cast<size_t>(list[i])].id == id) r.page = static_cast<int>(i) / recordRowsPerPage();
  r.page = std::min(r.page, pageCount() - 1);
}

Rect App::recordListRowAt(int i) const {
  if (screen_ != Screen::Records || i < 0 || i >= recordRowsPerPage()) return {};
  const LineLayout l = layout();
  return {8, l.listTop() + i * l.rowH(), area().w - 40, l.rowH()};
}

Rect App::recordColumnAt(int i, int c) const {
  const Rect row = recordListRowAt(i);
  if (row.h > 0)
    for (const RecordColumn& col : recordColumns())
      if (col.column == c) return {col.x, row.y, col.w, row.h};
  return {};
}

// Each column but the title's is as wide as the widest in the list, at most
// 40% of it; those before the title from the left, those after it from the
// right, and the title in the room between.
const std::vector<App::RecordColumn>& App::recordColumns() const {
  const CardAppRecords& r = *records();
  const CardFields& f = r.fields;
  // Measuring every record takes a while, so once for each list drawn.
  std::string key = std::to_string(r.book.changes()) + "/" + std::to_string(r.showing) + "/" +
                    std::to_string(area().w) + "/" + std::to_string(today()) + "/" + fontFamilyName(screenFont());
  if (key == r.columnsKey) return r.columns;
  r.columnsKey = std::move(key);
  const LineLayout l = layout();
  std::vector<RecordColumn>& out = r.columns;
  out.clear();
  bool titled = false;
  size_t t = 0;
  for (size_t c = 0; c < f.columns.size(); ++c) {
    const int first = f.columns[c][0];
    RecordColumn col;
    col.column = static_cast<int>(c);
    if (first == kTitleField) {
      titled = true;
      t = out.size();
    } else {
      col.right = titled;
      col.box = f.fields[static_cast<size_t>(first)].type == FieldType::YesNo;
      if (col.box) {
        col.w = l.px(kBoxW);
      } else {
        for (int i : recordList()) {
          const std::string text = columnShown(f, r.book.all()[static_cast<size_t>(i)], f.columns[c], today());
          col.w = std::max(col.w, Surface::textWidth(fonts::kStandard, text.c_str()));
        }
        col.w = std::min(col.w, area().w * 2 / 5);
        if (col.w == 0) continue;  // nothing in it
      }
    }
    out.push_back(col);
  }
  int left = kMargin, right = area().w - kListRight;
  for (size_t c = 0; c < t; ++c) {
    out[c].x = left;
    left += out[c].w + l.px(kColumnGap);
  }
  for (size_t c = out.size() - 1; c > t; --c) {
    out[c].x = right - out[c].w;
    right = out[c].x - l.px(kColumnGap);
  }
  out[t].x = left;
  out[t].w = std::max(0, right - left);
  return out;
}

void App::drawRecords(Surface& s) const {
  const CardAppRecords& r = *records();
  const LineLayout l = layout();
  const Font& f = fonts::kStandard;
  const store::List<int>& list = recordList();
  const std::vector<RecordColumn>& columns = recordColumns();
  const int rows = recordRowsPerPage();
  if (list.empty()) {
    // An app says what one of its records is called, and not several.
    const bool filtered = !r.book.all().empty() && r.showing != kAllCategories;
    drawEmptyList(s, actionBarTop(), "Nothing in " + (filtered ? catList().nameOf(r.showing) : card_->app.name),
                  "Tap New to add one.");
  }
  for (int k = 0; k < rows; ++k) {
    const size_t at = static_cast<size_t>(r.page * rows + k);
    if (at >= list.size()) break;
    const RecordItem& it = r.book.all()[static_cast<size_t>(list[at])];
    const int top = l.listTop() + k * l.rowH() + l.rowTextTop();
    for (const RecordColumn& c : columns) {
      const std::vector<int>& column = r.fields.columns[static_cast<size_t>(c.column)];
      std::string text = columnShown(r.fields, it, column, today());
      if (column[0] == kTitleField && text.empty()) text = kNoTitle;
      if (c.box) {
        chrome::checkBox(s, {c.x, top + (f.lineHeight - c.w) / 2, c.w, c.w}, text == "Yes");
      } else if (c.right) {
        s.textRight(f, c.x + c.w, top, fitted(f, text, c.w).c_str(), kBlack);
      } else {
        s.text(f, c.x, top, fitted(f, text, c.w).c_str(), kBlack);
      }
    }
  }
  const Rect b = newButton();
  chrome::commandButton(s, b, "New", false, l);
  if (r.foot.empty()) return;
  // The script's line, at the right of the buttons' row.
  const Font& bold = fonts::kBold;
  const int right = area().w - kListRight;
  s.textRight(bold, right, b.y + (b.h - bold.lineHeight) / 2, fitted(bold, r.foot, right - b.right() - kColumnGap).c_str(),
              kBlack);
}

Refresh App::tapRecords(int x, int y) {
  CardAppRecords& r = *records();
  if (newButton().contains(x, y)) return newRecord();
  const store::List<int>& list = recordList();
  for (int k = 0; k < recordRowsPerPage(); ++k) {
    const size_t at = static_cast<size_t>(r.page * recordRowsPerPage() + k);
    if (at >= list.size() || !recordListRowAt(k).contains(x, y)) continue;
    const RecordItem& it = r.book.all()[static_cast<size_t>(list[at])];
    for (const RecordColumn& c : recordColumns()) {
      if (!c.box || x < c.x - 10 || x >= c.x + c.w + 10) continue;
      // A yes-no in the list is ticked in place.
      const int field = r.fields.columns[static_cast<size_t>(c.column)][0];
      r.draft = r.kept = it;
      store::Text& v = r.draft.values[static_cast<size_t>(field)];
      v = isYes(v) ? "no" : "yes";
      return commitRecord("tick") ? Refresh::Fast : recordNotSaved();
    }
    return openRecord(it);
  }
  return Refresh::None;
}

// --- A record --------------------------------------------------------------------

Refresh App::openRecord(const RecordItem& it) {
  CardAppRecords& r = *records();
  r.draft = r.kept = it;
  r.rowsPage = 0;
  // Its page is to be read: the keyboard that found it closes.
  setKeyboardOpen(false);
  screen_ = Screen::RecordPage;
  log("ui: record open app=%s id=%08lx", card_->app.key.c_str(), static_cast<unsigned long>(it.id));
  return Refresh::Fast;
}

Refresh App::newRecord() {
  CardAppRecords& r = *records();
  const bool all = r.showing == kAllCategories;
  r.draft = r.kept = newRecordItem(r.fields, today(), all ? store::kUnfiled : r.showing);
  log("ui: record new app=%s", card_->app.key.c_str());
  return editRecord(nextTyped(-1), 0);
}

Refresh App::editRecord(int field, int cursor) {
  CardAppRecords& r = *records();
  if (screen_ != Screen::RecordEdit) r.rowsPage = 0;
  screen_ = Screen::RecordEdit;
  r.field = field;
  if (field < 0) return Refresh::Fast;
  if (!kbOpen_) setKeyboardOpen(true);
  r.field = field;
  kbShift_ = keyboard::Shift::Off;
  kbLayout_ = r.fields.fields[static_cast<size_t>(field)].type == FieldType::Text ? lettersLayout() : keyboard::Layout::Numbers;
  r.cursor = std::clamp(cursor, 0, static_cast<int>(r.draft.values[static_cast<size_t>(field)].size()));
  keepFieldInView();
  return Refresh::Fast;
}

bool App::commitRecord(const char* why) {
  CardAppRecords& r = *records();
  // A new one as it began is not kept; one emptied is, until it is deleted.
  if (r.draft == r.kept) return true;
  const bool ok = r.book.save(r.draft);
  log("ui: record saved app=%s id=%08lx ok=%d why=%s", card_->app.key.c_str(), static_cast<unsigned long>(r.draft.id),
      ok ? 1 : 0, why);
  r.kept = r.draft;
  return ok;
}

Refresh App::recordNotSaved() {
  return openAlert(card_->app.name.c_str(), "Not saved", "The store is full or not available.");
}

Refresh App::closeRecord(const char* why) {
  setKeyboardOpen(false);
  const bool ok = commitRecord(why);
  showRecordList(records()->draft.id);
  return ok ? Refresh::Fast : recordNotSaved();
}

Refresh App::askDeleteRecord() {
  deleting_ = Deleting::Record;
  deleteReturn_ = Overlay::None;
  overlay_ = Overlay::ConfirmDelete;
  log("ui: alert open title=\"Delete %s\"", recordWord().c_str());
  return Refresh::Fast;
}

Refresh App::deleteRecord() {
  CardAppRecords& r = *records();
  const bool ok = r.book.remove(r.draft.id);
  log("ui: record deleted app=%s id=%08lx stored=%d count=%d", card_->app.key.c_str(),
      static_cast<unsigned long>(r.draft.id), ok ? 1 : 0, static_cast<int>(r.book.all().size()));
  r.draft = r.kept = RecordItem();
  setKeyboardOpen(false);
  showRecordList(0);
  return closeOverlay("delete");
}

Rect App::recordButton(int i) const {
  return lowerLeftRow(i, kButtonW, screen_ == Screen::RecordPage ? kPageButtons : kFormButtons);
}

// --- Its note -------------------------------------------------------------------------

Refresh App::openRecordNote() {
  CardAppRecords& r = *records();
  r.noteFrom = screen_;
  r.field = -1;
  screen_ = Screen::RecordNote;
  draft_ = r.draft.body;
  draftChanged_ = false;
  wrapValid_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = editTop_ = 0;
  log("ui: record note app=%s bytes=%u", card_->app.key.c_str(), static_cast<unsigned>(draft_.size()));
  // An empty note opens to be typed in, as Tasks' does.
  if (kbOpen_) startEditing(cursor_);
  return !kbOpen_ && draft_.empty() ? openKeyboard(0) : Refresh::Fast;
}

Refresh App::closeRecordNote() {
  CardAppRecords& r = *records();
  setKeyboardOpen(false);
  const Commit c = commitDraft();
  screen_ = r.noteFrom;
  for (const RecordRow& row : recordRows())
    if (row.field == r.fields.note) r.rowsPage = row.page;
  return c == Commit::NotSaved ? recordNotSaved() : Refresh::Fast;
}

// --- The page's and the form's rows -------------------------------------------------

int App::recordValueX() const {
  const CardAppRecords& r = *records();
  const bool page = screen_ == Screen::RecordPage;
  std::vector<int> used;
  if (page) recordItemTitle(r.fields, r.draft, &used);
  int w = 0;
  for (size_t i = 0; i < r.fields.fields.size(); ++i) {
    const CardField& f = r.fields.fields[i];
    const bool shown = page ? onPage(f, r.draft.values[i], static_cast<int>(i), used) : f.typed();
    if (shown) w = std::max(w, Surface::textWidth(fonts::kBold, (f.label + ":").c_str()));
  }
  return formControlX() + std::min(w, formW() * 2 / 5) + layout().px(16);
}

std::vector<App::RecordRow> App::recordRows() const {
  using Kind = RecordRow::Kind;
  const CardAppRecords& r = *records();
  const std::vector<CardField>& fields = r.fields.fields;
  const LineLayout l = layout();
  const int right = formBox(0).right(), valueX = recordValueX(), line = fonts::kStandard.lineHeight;
  const int first = l.titleH() + l.px(8), bottom = actionBarTop() - l.px(8);
  std::vector<RecordRow> rows;
  int y = first, page = 0;
  // `gap`: how much of it is room after it, which may fall past a page's
  // foot.
  const auto add = [&](Kind k, int field, int h, std::vector<std::string> text = {}, int gap = 0) {
    if (y + h - gap > bottom && y > first) ++page, y = first;
    rows.push_back({k, field, page, y, h, std::move(text)});
    y += h;
  };
  if (screen_ == Screen::RecordEdit) {
    for (size_t i = 0; i < fields.size(); ++i) {
      const bool typed = fields[i].typed(), box = !typed && fields[i].type != FieldType::YesNo;
      add(typed ? Kind::Typed : box ? Kind::Box : Kind::Toggle, static_cast<int>(i), box ? formPitch() : formValueH(), {},
          box ? formPitch() - formLabelH() - l.tapH(56) : 0);
    }
    return rows;
  }
  // The page: the title, then every field with something in it that the
  // title does not say, then the note.
  std::vector<int> used;
  std::string title = recordItemTitle(r.fields, r.draft, &used);
  if (title.empty()) title = kNoTitle;
  std::vector<std::string> lines = wrapped(fonts::kBold, title, right - formControlX(), 3);
  const int titleH = l.px(8) + static_cast<int>(lines.size()) * fonts::kBold.lineHeight + l.px(4) + 2 + l.px(6);
  add(Kind::Title, used.empty() ? -1 : used[0], titleH, std::move(lines));
  for (size_t i = 0; i < fields.size(); ++i) {
    const int at = static_cast<int>(i);
    if (!onPage(fields[i], r.draft.values[i], at, used)) continue;
    const std::string shown = fieldShown(fields[i], r.draft.values[i]);
    std::vector<std::string> text = wrapped(fonts::kStandard, shown, right - valueX, 8);
    const int h = formValueH() + (static_cast<int>(text.size()) - 1) * line;
    add(Kind::Value, at, h, std::move(text));
  }
  if (r.fields.note >= 0 && !r.draft.body.empty()) {
    // Its label and its first line on the same page.
    add(Kind::Value, r.fields.note, formValueH() + line);
    rows.back().h -= line;
    y -= line;
    for (std::string& t : wrapped(fonts::kStandard, std::string(r.draft.body), right - formControlX(), 4000))
      add(Kind::Line, r.fields.note, line, {std::move(t)});
  }
  return rows;
}

App::ToggleRow App::recordToggle(const RecordRow& r) const {
  ToggleRow t{};
  const Font& f = fonts::kBold;
  const Size c = chrome::toggleSize(layout());
  t.top = r.top + (r.h - f.lineHeight) / 2;
  t.label = records()->fields.fields[static_cast<size_t>(r.field)].label.c_str();
  const Glyph* cap = findGlyph(f, 'H');
  const int middle = t.top + (cap ? f.ascent + cap->top + cap->h / 2 : f.lineHeight / 2);
  t.control = {formBox(0).right() - c.w, middle - c.h / 2, c.w, c.h};
  t.band = {0, r.top, formW(), r.h};
  return t;
}

Rect App::recordFieldAt(int i) const {
  const int page = onRecord() ? currentPage() : -1;
  if (page >= 0)
    for (const RecordRow& r : recordRows())
      if (r.field == i && r.page == page)
        return r.kind == RecordRow::Kind::Box ? formBox(formBoxTop(r.top)) : Rect{0, r.top, formW() - 36, r.h};
  return {};
}

Rect App::recordToggleWordAt(int i, int word) const {
  const int page = screen_ == Screen::RecordEdit ? currentPage() : -1;
  if (page >= 0)
    for (const RecordRow& r : recordRows())
      if (r.field == i && r.page == page && r.kind == RecordRow::Kind::Toggle) return recordToggle(r).word(word);
  return {};
}

int App::fieldStart(int field) const {
  const CardAppRecords& r = *records();
  if (field != r.field) return 0;
  const std::string v(r.draft.values[static_cast<size_t>(field)]);
  const int room = formBox(0).right() - recordValueX() - 4;
  int start = 0;
  while (start < r.cursor && textSpanWidth(fonts::kStandard, v, start, r.cursor) > room) {
    ++start;
    while (start < r.cursor && (static_cast<unsigned char>(v[static_cast<size_t>(start)]) & 0xC0) == 0x80) ++start;
  }
  return start;
}

void App::drawRecord(Surface& s) const {
  using Kind = RecordRow::Kind;
  const CardAppRecords& r = *records();
  const LineLayout l = layout();
  const Font &f = fonts::kStandard, &bold = fonts::kBold;
  const int x = formControlX(), valueX = recordValueX(), right = formBox(0).right(), page = currentPage();
  for (const RecordRow& row : recordRows()) {
    if (row.page != page) continue;
    if (row.kind == Kind::Title) {
      for (size_t i = 0; i < row.text.size(); ++i)
        s.text(bold, x, row.top + l.px(8) + static_cast<int>(i) * bold.lineHeight, row.text[i].c_str(), kBlack);
      s.fill({x, row.top + row.h - l.px(6) - 2, right - x, 2}, kBlack);
      continue;
    }
    const int top = row.top + (formValueH() - f.lineHeight) / 2;  // a one-line row's text
    const CardField& field = r.fields.fields[static_cast<size_t>(row.field)];
    const std::string value(r.draft.values[static_cast<size_t>(row.field)]);
    const auto label = [&] { s.text(bold, x, top, fitted(bold, field.label + ":", valueX - x - 4).c_str(), kBlack); };
    switch (row.kind) {
      case Kind::Title:
        break;
      case Kind::Value:
        label();
        for (size_t i = 0; i < row.text.size(); ++i)
          s.text(f, valueX, top + static_cast<int>(i) * f.lineHeight, row.text[i].c_str(), kBlack);
        break;
      case Kind::Line:
        s.text(f, x, row.top, row.text[0].c_str(), kBlack);
        break;
      case Kind::Typed: {
        label();
        chrome::dottedRule(s, valueX, top + f.lineHeight + 2, right - valueX);
        if (row.field != r.field) {
          s.text(f, valueX, top, fitted(f, fieldShown(field, value), right - valueX).c_str(), kBlack);
          break;
        }
        const int start = fieldStart(row.field);
        const Rect clip = s.clip();
        s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), right - clip.x, clip.h});
        s.text(f, valueX, top, value.c_str() + start, kBlack);
        s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), clip.w, clip.h});
        s.fill({valueX + textSpanWidth(f, value, start, r.cursor), top + 2, 2, f.lineHeight - 4}, kBlack);
        break;
      }
      case Kind::Box: {
        const int boxTop = formBoxTop(row.top);
        const Rect box = formBox(boxTop);
        formRowLabel(s, boxTop, (field.label + ":").c_str());
        if (field.type == FieldType::Note) {
          const std::string body(r.draft.body);
          chrome::fieldRow(s, 0, boxTop, "", box, fitted(f, body.substr(0, body.find('\n')), box.w - 32).c_str());
        } else {
          const std::string shown = fieldShown(field, value);
          const std::string text = shown.empty() && field.type == FieldType::Date ? "No date" : shown;
          chrome::formPickerRow(s, boxTop, box, fitted(f, text, box.w - 72).c_str(), l);
        }
        break;
      }
      case Kind::Toggle: {
        const ToggleRow t = recordToggle(row);
        s.text(bold, x, t.top, fitted(bold, t.label, t.control.x - x - 8).c_str(), kBlack);
        chrome::toggle(s, t.control, isYes(value) ? 1 : 0);
        break;
      }
    }
  }
  const char* const* labels = screen_ == Screen::RecordPage ? kPageButtons : kFormButtons;
  chrome::commandButton(s, recordButton(0), labels[0], true, l);
  if (r.draft.id) chrome::commandButton(s, recordButton(1), labels[1], false, l);
}

Refresh App::tapRecord(int x, int y) {
  using Kind = RecordRow::Kind;
  CardAppRecords& r = *records();
  const bool reading = screen_ == Screen::RecordPage;
  if (recordButton(0).contains(x, y)) return closeRecord("done");
  if (r.draft.id && recordButton(1).contains(x, y)) return reading ? editRecord(-1, 0) : askDeleteRecord();
  const int page = currentPage();
  for (const RecordRow& row : recordRows()) {
    if (row.page != page || y < row.top || y >= row.top + row.h || row.field < 0) continue;
    const CardField& f = r.fields.fields[static_cast<size_t>(row.field)];
    if (f.type == FieldType::Note) return openRecordNote();
    store::Text& v = r.draft.values[static_cast<size_t>(row.field)];
    if (reading) {
      // What is tapped on the page is changed on the form.
      if (f.typed()) return editRecord(row.field, kMaxTypedBytes);
      editRecord(-1, 0);
      for (const RecordRow& to : recordRows())
        if (to.field == row.field) r.rowsPage = to.page;
      return f.type == FieldType::YesNo ? Refresh::Fast : openFieldPopup(row.field);
    }
    switch (row.kind) {
      case Kind::Typed: {
        const int start = fieldStart(row.field);
        const TextLine line = {start, static_cast<int>(v.size())};
        return editRecord(row.field, offsetAtX(fonts::kStandard, std::string(v), line, x - recordValueX()));
      }
      case Kind::Toggle: {
        const int word = recordToggle(row).wordAt(x);
        const bool was = isYes(v), on = word < 0 ? !was : word == 1;
        if (on == was) return Refresh::None;
        v = on ? "yes" : "no";
        return Refresh::Fast;
      }
      default:
        return formBox(formBoxTop(row.top)).contains(x, y) ? openFieldPopup(row.field) : Refresh::None;
    }
  }
  return Refresh::None;
}

// --- Choices and dates --------------------------------------------------------------

Refresh App::openFieldPopup(int field) {
  for (const RecordRow& row : recordRows())
    if (row.field == field) return openPopup(PopupKind::RecordField, field, {formValueX(), formBoxTop(row.top), 0, 0});
  return Refresh::Fast;
}

Refresh App::fieldChosen(int index) {
  CardAppRecords& r = *records();
  const CardField& f = r.fields.fields[static_cast<size_t>(popupControl_)];
  store::Text& v = r.draft.values[static_cast<size_t>(popupControl_)];
  if (f.type == FieldType::Choice) {
    // Past the last is what it has, which is no longer a choice.
    if (static_cast<size_t>(index) < f.choices.size()) v = f.choices[static_cast<size_t>(index)];
  } else if (index == 1) {
    int32_t day;
    if (!parseIsoDay(v, day)) day = today();
    const DateTime t = fromSeconds(static_cast<int64_t>(day) * 86400);
    editDay_ = t.day;
    editMonth_ = t.month;
    editYear_ = std::clamp(t.year, kMinYear, kMaxYear);
    editField_ = 0;
    dateFor_ = DateFor::RecordField;
    overlay_ = Overlay::SetDate;
    log("ui: dialog open name=record_date");
    return Refresh::Fast;
  } else {
    v = index == 0 ? isoDay(today()) : std::string();
  }
  return closeOverlay("chosen");
}

Refresh App::tapFieldDate(int x, int y) {
  if (kCancel.contains(x, y)) return closeOverlay("cancel");
  if (!kOk.contains(x, y)) return Refresh::None;
  records()->draft.values[static_cast<size_t>(popupControl_)] =
      isoDay(static_cast<int32_t>(daysFromCivil(editYear_, editMonth_, editDay_)));
  return closeOverlay("ok");
}

// --- Typing --------------------------------------------------------------------------

int App::nextTyped(int after) const {
  const std::vector<CardField>& f = records()->fields.fields;
  for (size_t i = static_cast<size_t>(after + 1); i < f.size(); ++i)
    if (f[i].typed()) return static_cast<int>(i);
  return -1;
}

void App::keepFieldInView() {
  if (screen_ != Screen::RecordEdit || records()->field < 0) return;
  for (const RecordRow& r : recordRows())
    if (r.field == records()->field) records()->rowsPage = r.page;
}

Refresh App::recordKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  CardAppRecords& r = *records();
  if (modeKey(k) != Refresh::None) return Refresh::Fast;
  if (screen_ == Screen::Records) {
    // A letter goes to the first record that starts with it, as Palm's
    // Look Up did.
    if (k.kind != KeyKind::Char || k.ch < 'a' || k.ch > 'z') return Refresh::None;
    for (size_t i = 0; i < recordList().size(); ++i) {
      const std::string t = recordItemTitle(r.fields, r.book.all()[static_cast<size_t>(recordList()[i])]);
      if (t.empty() || (t[0] | 0x20) != k.ch) continue;
      const int page = static_cast<int>(i) / recordRowsPerPage();
      if (page == r.page) return Refresh::None;
      r.page = page;
      return Refresh::Fast;
    }
    return Refresh::None;
  }
  if (screen_ != Screen::RecordEdit || r.field < 0) return Refresh::None;
  keepFieldInView();  // Up and Down may have turned from it
  const CardField& f = r.fields.fields[static_cast<size_t>(r.field)];
  store::Text& v = r.draft.values[static_cast<size_t>(r.field)];
  switch (k.kind) {
    case KeyKind::Return:
    case KeyKind::Tab: {
      // To the next field typed in; after the last, the keyboard closes.
      const int next = nextTyped(r.field);
      return next >= 0 ? editRecord(next, kMaxTypedBytes) : closeKeyboard("return");
    }
    case KeyKind::Delete: {
      if (r.cursor == 0) return Refresh::None;
      const int start = charStartBefore(std::string(v), r.cursor);
      v.erase(static_cast<size_t>(start), static_cast<size_t>(r.cursor - start));
      r.cursor = start;
      return Refresh::Fast;
    }
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      const bool number = f.type == FieldType::Number;
      if (v.size() >= kMaxTypedBytes || (number && !((c >= '0' && c <= '9') || c == '.' || c == '-'))) return Refresh::None;
      v.insert(static_cast<size_t>(r.cursor), 1, c);
      ++r.cursor;
      if (c >= 'A' && c <= 'Z') kbShift_ = keyboard::Shift::Off;
      return Refresh::Fast;
    }
    default:
      return Refresh::None;
  }
}

}  // namespace ui
