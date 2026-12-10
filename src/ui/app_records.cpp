// Record apps: the screens of an app that is only a file of fields
// (record_schema.h). A list with a category picker, a record's view, its
// form with the keyboard docked below, and its note in the memo editor.
// Nothing here knows what any one app is: it goes by the fields' types.
#include <algorithm>
#include <cstdio>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

constexpr int kMargin = 16;       // a list's left edge, as Tasks'
constexpr int kListRight = 36;    // and its right, clear of the scroll bar
constexpr int kColumnGap = 16;
constexpr int kBoxW = 28;         // a toggle in the list: Tasks' check box
constexpr int kButtonW[2] = {130, 150};
constexpr const char* kViewButtons[2] = {"Done", "Edit"};
constexpr const char* kEditButtons[2] = {"Done", "Delete…"};
constexpr const char* kOptions[] = {"About"};

void drawBox(Surface& s, const Rect& r, bool ticked) {
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(4), 3, kBlack);
  if (!ticked) return;
  const float k = r.w / 28.0f;
  const float pts[] = {r.x + 6 * k, r.y + 14 * k, r.x + 12 * k, r.y + 20 * k, r.x + 22 * k, r.y + 7 * k};
  s.polyline(pts, 3, 3, kBlack);
}

}  // namespace

// --- The apps -------------------------------------------------------------------

void App::addRecordApps(const std::vector<RecordAppDef>& defs) {
  for (const RecordAppDef& d : defs) {
    if (cats_.find(d.schema.key) >= 0 || recordApps_.size() >= 4) continue;
    recordApps_.push_back(std::make_unique<RecordApp>(d));
    RecordApp& r = *recordApps_.back();
    if (!r.schema.categories) continue;
    r.cat = cats_.add(r.schema.key.c_str(), r.schema.seeds);
  }
  if (recordApps_.empty()) return;
  recordLauncherApps_ = *launcherApps_;
  for (size_t i = 0; i < recordApps_.size(); ++i) {
    const RecordSchema& sc = recordApps_[i]->schema;
    recordLauncherApps_.push_back({AppId::RecordApp, sc.name.c_str(), sc.key.c_str(), sc.name.c_str(), static_cast<int>(i)});
  }
  std::stable_sort(recordLauncherApps_.begin(), recordLauncherApps_.end(),
                   [](const LauncherApp& a, const LauncherApp& b) { return std::string(a.name) < b.name; });
  launcherApps_ = &recordLauncherApps_;
}

void App::loadRecordApps() {
  for (const auto& r : recordApps_) {
    if (r->cat >= 0) r->book.collection().setCardForm(cats_.form(r->cat));
    r->storeOk = r->book.load();
    log("ui: records app=%s loaded=%d store=%s", r->schema.key.c_str(), r->book.count(),
        !r->inStore ? "memory" : r->storeOk ? "ok" : "unavailable");
  }
}

App::RecordApp* App::recordAppOf(int cat) const {
  for (const auto& r : recordApps_)
    if (r->cat >= 0 && r->cat == cat) return r.get();
  return nullptr;
}

std::string App::recordWord() const {
  std::string w = rec_->schema.one;
  if (!w.empty() && w[0] >= 'a' && w[0] <= 'z') w[0] = static_cast<char>(w[0] - 'a' + 'A');
  return w;
}

const chrome::Menu* App::recordMenus(int& count) const {
  recMenuNames_[0] = "New " + recordWord();
  recMenuNames_[1] = "Delete " + recordWord() + "…";
  for (int i = 0; i < 2; ++i) recMenuItems_[i] = recMenuNames_[i].c_str();
  recMenus_[0] = {"Record", recMenuItems_, screen_ != Screen::Records && recDraft_.id ? 2 : 1};
  recMenus_[1] = {"Options", kOptions, 1};
  count = 2;
  return recMenus_;
}

Refresh App::openRecords(int app) {
  rec_ = recordApps_[static_cast<size_t>(app)].get();
  screen_ = Screen::Records;
  overlay_ = Overlay::None;
  rec_->page = std::min(rec_->page, pageCount() - 1);
  log("ui: open records app=%s count=%d", rec_->schema.key.c_str(), rec_->book.count());
  return Refresh::Fast;
}

// --- The list -------------------------------------------------------------------

const std::vector<int>& App::recordList() const {
  return rec_->book.list(rec_->showing == kAllCategories, rec_->showing);
}

int App::recordRowsPerPage() const {
  const LineLayout l = layout();
  return std::max(1, (buttonsTop() - l.listTop()) / l.rowH());
}

Rect App::recordListRowAt(int i) const {
  const LineLayout l = layout();
  if (screen_ != Screen::Records || i < 0 || i >= recordRowsPerPage()) return {};
  return {8, l.listTop() + i * l.rowH(), area().w - 40, l.rowH()};
}

// Each column but the title's is as wide as the widest it holds, at most
// 40% of the list; those before the title from the left, those after it
// from the right.
std::vector<App::RecordColumn> App::recordColumns() const {
  const RecordSchema& sc = rec_->schema;
  const LineLayout l = layout();
  std::vector<RecordColumn> out;
  int left = kMargin, right = area().w - kListRight;
  bool titled = false;
  for (size_t c = 0; c < sc.columns.size(); ++c) {
    const std::vector<int>& f = sc.columns[c];
    RecordColumn col;
    col.column = static_cast<int>(c);
    if (f[0] == kSchemaTitle) {
      titled = true;
      out.push_back(col);
      continue;
    }
    col.box = sc.fields[static_cast<size_t>(f[0])].type == FieldType::YesNo;
    col.right = titled;
    if (col.box) col.w = l.px(kBoxW);
    for (int i : recordList())
      if (!col.box)
        col.w = std::max(col.w, Surface::textWidth(fonts::kStandard,
                                                   columnShown(sc, rec_->book.all()[static_cast<size_t>(i)], f, today()).c_str()));
    col.w = std::min(col.w, area().w * 2 / 5);
    if (col.w > 0) out.push_back(col);
  }
  // The title takes the room left: between the columns either side of it.
  size_t t = 0;
  while (sc.columns[static_cast<size_t>(out[t].column)][0] != kSchemaTitle) {
    out[t].x = left;
    left += out[t].w + l.px(kColumnGap);
    ++t;
  }
  for (size_t c = out.size() - 1; c > t; --c) {
    out[c].x = right - out[c].w;
    right = out[c].x - l.px(kColumnGap);
  }
  out[t].x = left;
  out[t].w = std::max(0, right - left);
  return out;
}

Rect App::recordColumnAt(int i, int c) const {
  const Rect row = recordListRowAt(i);
  if (row.h == 0) return {};
  for (const RecordColumn& col : recordColumns())
    if (col.column == c) return {col.x, row.y, col.w, row.h};
  return {};
}

void App::drawRecords(Surface& s) const {
  const RecordSchema& sc = rec_->schema;
  const LineLayout l = layout();
  const Font& f = fonts::kStandard;
  const std::vector<RecordColumn> columns = recordColumns();
  const std::vector<int>& list = recordList();
  const int rows = recordRowsPerPage();
  for (int r = 0; r < rows; ++r) {
    const size_t at = static_cast<size_t>(rec_->page * rows + r);
    if (at >= list.size()) break;
    const RecordItem& it = rec_->book.all()[static_cast<size_t>(list[at])];
    const int top = l.listTop() + r * l.rowH() + l.rowTextTop();
    for (const RecordColumn& c : columns) {
      const std::string text = columnShown(sc, it, sc.columns[static_cast<size_t>(c.column)], today());
      if (c.box) {
        drawBox(s, {c.x, top + (f.lineHeight - c.w) / 2, c.w, c.w}, text == "Yes");
      } else if (c.right) {
        s.textRight(f, c.x + c.w, top, fitted(f, text, c.w).c_str(), kBlack);
      } else {
        s.text(f, c.x, top, fitted(f, text, c.w).c_str(), kBlack);
      }
    }
  }
  chrome::commandButton(s, newButton(), "New", false, l);
}

Refresh App::tapRecords(int x, int y) {
  if (newButton().contains(x, y)) return newRecord();
  const std::vector<int>& list = recordList();
  for (int r = 0; r < recordRowsPerPage(); ++r) {
    const size_t at = static_cast<size_t>(rec_->page * recordRowsPerPage() + r);
    if (at >= list.size() || !recordListRowAt(r).contains(x, y)) continue;
    const RecordItem& it = rec_->book.all()[static_cast<size_t>(list[at])];
    for (const RecordColumn& c : recordColumns()) {
      if (!c.box || x < c.x - 10 || x >= c.x + c.w + 10) continue;
      // A toggle in the list is ticked in place.
      const int field = rec_->schema.columns[static_cast<size_t>(c.column)][0];
      recDraft_ = recOpened_ = it;
      std::string& v = recDraft_.values[static_cast<size_t>(field)];
      v = fieldShown(rec_->schema.fields[static_cast<size_t>(field)], v) == "Yes" ? "no" : "yes";
      return commitRecord("tick") ? Refresh::Fast : recordNotSaved();
    }
    return openRecord(it.id);
  }
  return Refresh::None;
}

// --- A record --------------------------------------------------------------------

Refresh App::openRecord(uint32_t id) {
  if (!rec_->book.find(id, recDraft_)) return Refresh::None;
  recOpened_ = recDraft_;
  screen_ = Screen::RecordView;
  recPage_ = 0;
  log("ui: record open app=%s id=%08lx", rec_->schema.key.c_str(), static_cast<unsigned long>(id));
  // With the keyboard open it opens to be typed in, as a memo does.
  return kbOpen_ ? focusField(nextTyped(-1), kMaxTypedBytes) : Refresh::Fast;
}

Refresh App::newRecord() {
  recDraft_ = newRecordItem(rec_->schema, today(), rec_->showing == kAllCategories ? store::kUnfiled : rec_->showing);
  recOpened_ = recDraft_;
  log("ui: record new app=%s", rec_->schema.key.c_str());
  return editRecord();
}

Refresh App::editRecord() {
  screen_ = Screen::RecordEdit;
  recPage_ = 0;
  recField_ = -1;
  const int first = nextTyped(-1);
  // A new one opens to be typed in.
  if ((!recDraft_.id || kbOpen_) && first >= 0) return focusField(first, kMaxTypedBytes);
  return Refresh::Fast;
}

bool App::commitRecord(const char* why) {
  if (recDraft_ == recOpened_) return true;
  bool ok = true;
  if (recordItemEmpty(rec_->schema, recDraft_)) {
    if (recDraft_.id) ok = rec_->book.remove(recDraft_.id);
    log("ui: record discarded app=%s id=%08lx reason=empty why=%s", rec_->schema.key.c_str(),
        static_cast<unsigned long>(recDraft_.id), why);
    recDraft_.id = 0;
  } else {
    ok = rec_->book.save(recDraft_);
    log("ui: record saved app=%s id=%08lx ok=%d why=%s", rec_->schema.key.c_str(),
        static_cast<unsigned long>(recDraft_.id), ok ? 1 : 0, why);
  }
  recOpened_ = recDraft_;
  return ok || !rec_->storeOk;
}

Refresh App::recordNotSaved() {
  return openAlert(rec_->schema.name.c_str(), "Not saved", "The store is full or not available.");
}

Refresh App::closeRecord(const char* why) {
  setKeyboardOpen(false);
  const bool ok = commitRecord(why);
  screen_ = Screen::Records;
  const std::vector<int>& list = recordList();
  for (size_t i = 0; i < list.size(); ++i)
    if (recDraft_.id && rec_->book.all()[static_cast<size_t>(list[i])].id == recDraft_.id)
      rec_->page = static_cast<int>(i) / recordRowsPerPage();
  rec_->page = std::min(rec_->page, pageCount() - 1);
  return ok ? Refresh::Fast : recordNotSaved();
}

Refresh App::askDeleteRecord() {
  deleting_ = Deleting::Record;
  deleteId_ = recDraft_.id;
  deleteReturn_ = Overlay::None;
  overlay_ = Overlay::ConfirmDelete;
  log("ui: alert open title=\"Delete %s\"", recordWord().c_str());
  return Refresh::Fast;
}

Rect App::recordButton(int i) const {
  return lowerLeftRow(i, kButtonW, screen_ == Screen::RecordEdit ? kEditButtons : kViewButtons);
}

// --- The view's and the form's rows -------------------------------------------------

int App::recordTextX() const { return recordStacked_ ? formValueX() : recordValueX(); }

int App::recordFormBottom() const { return buttonsTop() - layout().px(8); }

int App::recordValueX() const {
  int w = 0;
  for (const SchemaField& f : rec_->schema.fields)
    if (f.type != FieldType::Note) w = std::max(w, Surface::textWidth(fonts::kBold, (f.label + ":").c_str()));
  return formControlX() + std::min(w, formW() * 2 / 5) + layout().px(16);
}

std::vector<App::RecordRow> App::recordRows() const {
  using Kind = RecordRow::Kind;
  const RecordSchema& sc = rec_->schema;
  const LineLayout l = layout();
  const int right = formBox(0).right(), line = fonts::kStandard.lineHeight;
  const int first = l.titleH() + l.px(8), bottom = recordFormBottom();
  std::vector<RecordRow> rows;
  int y = first, page = 0;
  // `gap`: how much of the row's height is room after it, which may fall
  // past a page's foot.
  const auto add = [&](Kind k, int field, int h, std::vector<std::string> text = {}, int gap = 0) {
    if (y + h - gap > bottom && y > first) ++page, y = first;
    rows.push_back({k, field, page, y, h, std::move(text)});
    y += h;
  };
  const auto wrapped = [](const Font& f, const std::string& text, int width, size_t most) {
    std::vector<TextLine> lines;
    wrapText(f, text, std::max(40, width), lines);
    std::vector<std::string> out;
    for (size_t i = 0; i < lines.size() && i < most; ++i)
      out.push_back(text.substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start)));
    return out;
  };
  if (screen_ == Screen::RecordEdit) {
    for (size_t i = 0; i < sc.fields.size(); ++i) {
      const SchemaField& f = sc.fields[i];
      const bool box = f.typed() ? recordStacked_ : f.type != FieldType::YesNo;
      add(f.typed() ? Kind::Typed : box ? Kind::Box : Kind::Toggle, static_cast<int>(i), box ? formPitch() : formValueH(), {},
          box ? formPitch() - formLabelH() - l.tapH(56) : 0);
    }
    return rows;
  }
  // The view: the title large, then every field that holds something, then
  // the note.
  int titled = -1;
  for (int i : sc.title)
    if (titled < 0 && !recDraft_.values[static_cast<size_t>(i)].empty()) titled = i;
  std::vector<std::string> title = wrapped(fonts::kBold, recordItemTitle(sc, recDraft_), right - formControlX(), 2);
  const int titleH = l.px(8) + static_cast<int>(title.size()) * fonts::kBold.lineHeight + l.px(4) + 2 + l.px(6);
  add(Kind::Title, titled, titleH, std::move(title));
  for (size_t i = 0; i < sc.fields.size(); ++i) {
    if (static_cast<int>(i) == titled || static_cast<int>(i) == sc.note) continue;
    const std::string shown = fieldShown(sc.fields[i], recDraft_.values[i]);
    if (shown.empty()) continue;
    std::vector<std::string> text = wrapped(fonts::kStandard, shown, right - recordValueX(), 4);
    const int h = formValueH() + (static_cast<int>(text.size()) - 1) * line;
    add(Kind::Value, static_cast<int>(i), h, std::move(text));
  }
  if (sc.note >= 0 && !recDraft_.values[static_cast<size_t>(sc.note)].empty()) {
    add(Kind::Value, sc.note, formValueH());
    for (const std::string& t : wrapped(fonts::kStandard, recDraft_.values[static_cast<size_t>(sc.note)], right - formControlX(), 400))
      add(Kind::Line, sc.note, line, {t});
  }
  return rows;
}

int App::recordPages() const { return recordRows().back().page + 1; }

App::ToggleRow App::recordToggle(const RecordRow& r) const {
  ToggleRow t{};
  const Font& f = fonts::kBold;
  const Size c = chrome::toggleSize(layout());
  t.top = r.top + (r.h - f.lineHeight) / 2;
  t.label = rec_->schema.fields[static_cast<size_t>(r.field)].label.c_str();
  const Glyph* cap = findGlyph(f, 'H');
  const int middle = t.top + (cap ? f.ascent + cap->top + cap->h / 2 : f.lineHeight / 2);
  t.control = {formBox(0).right() - c.w, middle - c.h / 2, c.w, c.h};
  t.band = {0, r.top, formW(), r.h};
  return t;
}

Rect App::recordFieldAt(int i) const {
  for (const RecordRow& r : recordRows())
    if (r.field == i && r.page == recordPage())
      return r.kind == RecordRow::Kind::Box ? formBox(recordBoxTop(r)) : Rect{0, r.top, formW() - 36, r.h};
  return {};
}

Rect App::recordToggleWordAt(int i, int w) const {
  for (const RecordRow& r : recordRows())
    if (r.field == i && r.page == recordPage() && r.kind == RecordRow::Kind::Toggle) return recordToggle(r).word(w);
  return {};
}

int App::fieldStart(int field) const {
  if (field != recField_) return 0;
  const std::string& v = recDraft_.values[static_cast<size_t>(field)];
  const int room = formBox(0).right() - recordTextX() - 4;
  int start = 0;
  while (start < recCursor_ && textSpanWidth(fonts::kStandard, v, start, recCursor_) > room) {
    ++start;
    while (start < recCursor_ && (static_cast<unsigned char>(v[static_cast<size_t>(start)]) & 0xC0) == 0x80) ++start;
  }
  return start;
}

void App::drawRecord(Surface& s) const {
  using Kind = RecordRow::Kind;
  const RecordSchema& sc = rec_->schema;
  const LineLayout l = layout();
  const Font &f = fonts::kStandard, &bold = fonts::kBold;
  const int x = formControlX(), valueX = recordValueX(), right = formBox(0).right(), page = recordPage();
  for (const RecordRow& r : recordRows()) {
    if (r.page != page) continue;
    const int top = r.top + (formValueH() - f.lineHeight) / 2;  // a one-line row's text
    const SchemaField* field = r.field >= 0 ? &sc.fields[static_cast<size_t>(r.field)] : nullptr;
    const std::string value = r.field >= 0 ? recDraft_.values[static_cast<size_t>(r.field)] : std::string();
    const auto label = [&] { s.text(bold, x, top, fitted(bold, field->label + ":", valueX - x - 4).c_str(), kBlack); };
    switch (r.kind) {
      case Kind::Title: {
        for (size_t i = 0; i < r.text.size(); ++i)
          s.text(bold, x, r.top + l.px(8) + static_cast<int>(i) * bold.lineHeight, r.text[i].c_str(), kBlack);
        s.fill({x, r.top + r.h - l.px(6) - 2, right - x, 2}, kBlack);
        break;
      }
      case Kind::Value:
        label();
        for (size_t i = 0; i < r.text.size(); ++i)
          s.text(f, valueX, top + static_cast<int>(i) * f.lineHeight, r.text[i].c_str(), kBlack);
        break;
      case Kind::Line:
        s.text(f, x, r.top, r.text[0].c_str(), kBlack);
        break;
      case Kind::Typed: {
        const int valueX = recordTextX(), top = recordStacked_ ? recordBoxTop(r) : r.top + (r.h - f.lineHeight) / 2;
        if (recordStacked_) {
          formRowLabel(s, top, (field->label + ":").c_str());
          chrome::buttonBorder(s, formBox(top));
        } else {
          label();
          chrome::dottedRule(s, valueX, top + f.lineHeight + 2, right - valueX);
        }
        const bool typing = r.field == recField_;
        const int start = fieldStart(r.field);
        const std::string shown = typing ? value.substr(static_cast<size_t>(start)) : fieldShown(*field, value);
        const Rect clip = s.clip();
        if (typing) s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), right - clip.x, clip.h});
        s.text(f, valueX, top, typing ? shown.c_str() : fitted(f, shown, right - valueX).c_str(), kBlack);
        if (typing) {
          s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), clip.w, clip.h});
          s.fill({valueX + textSpanWidth(f, value, start, recCursor_), top + 2, 2, f.lineHeight - 4}, kBlack);
        }
        break;
      }
      case Kind::Box: {
        const int boxTop = recordBoxTop(r);
        const Rect box = formBox(boxTop);
        formRowLabel(s, boxTop, (field->label + ":").c_str());
        const std::string shown = fieldShown(*field, value.substr(0, value.find('\n')));
        if (field->type == FieldType::Note) {
          chrome::fieldRow(s, 0, boxTop, "", box, fitted(f, shown, box.w - 32).c_str());
        } else {
          const std::string text = shown.empty() && field->type == FieldType::Date ? "No date" : shown;
          chrome::formPickerRow(s, boxTop, box, fitted(f, text, box.w - 72).c_str(), l);
        }
        break;
      }
      case Kind::Toggle: {
        const ToggleRow t = recordToggle(r);
        s.text(bold, x, t.top, t.label, kBlack);
        chrome::toggle(s, t.control, fieldShown(*field, value) == "Yes" ? 1 : 0);
        break;
      }
    }
  }
  const bool edit = screen_ == Screen::RecordEdit;
  chrome::commandButton(s, recordButton(0), "Done", true, l);
  if (!edit || recDraft_.id) chrome::commandButton(s, recordButton(1), edit ? kEditButtons[1] : kViewButtons[1], false, l);
}

Refresh App::tapRecord(int x, int y) {
  using Kind = RecordRow::Kind;
  const bool edit = screen_ == Screen::RecordEdit;
  if (recordButton(0).contains(x, y)) {
    // A record changed goes back to its view; a new one to the list.
    if (!edit || !recDraft_.id) return closeRecord("done");
    setKeyboardOpen(false);
    const bool ok = commitRecord("done");
    if (!recDraft_.id) return closeRecord("done");
    screen_ = Screen::RecordView;
    recPage_ = 0;
    return ok ? Refresh::Fast : recordNotSaved();
  }
  if (recordButton(1).contains(x, y)) {
    if (!edit) return editRecord();
    return recDraft_.id ? askDeleteRecord() : Refresh::None;
  }
  for (const RecordRow& r : recordRows()) {
    if (r.page != recordPage() || y < r.top || y >= r.top + r.h || r.field < 0) continue;
    const SchemaField& f = rec_->schema.fields[static_cast<size_t>(r.field)];
    std::string& v = recDraft_.values[static_cast<size_t>(r.field)];
    if (f.type == FieldType::Note) return openRecordNote();
    if (!edit) {
      // The view: to the form, at the field tapped.
      screen_ = Screen::RecordEdit;
      recPage_ = 0;
      if (f.typed()) return focusField(r.field, kMaxTypedBytes);
      for (const RecordRow& e : recordRows())
        if (e.field == r.field) recPage_ = e.page;
      return Refresh::Fast;
    }
    if (r.kind == Kind::Typed) {
      const int start = fieldStart(r.field);
      const TextLine line = {start, static_cast<int>(v.size())};
      return focusField(r.field, offsetAtX(fonts::kStandard, v, line, x - recordTextX()));
    }
    if (r.kind == Kind::Toggle) {
      const int word = recordToggle(r).wordAt(x);
      const bool was = fieldShown(f, v) == "Yes", on = word < 0 ? !was : word == 1;
      if (on == was) return Refresh::None;
      v = on ? "yes" : "no";
      return Refresh::Fast;
    }
    const int top = recordBoxTop(r);
    if (formBox(top).contains(x, y)) return openPopup(PopupKind::RecordField, r.field, {formValueX(), top, 0, 0});
  }
  return Refresh::None;
}

// --- Choices and dates --------------------------------------------------------------

Refresh App::recordChosen(int index) {
  const SchemaField& f = rec_->schema.fields[static_cast<size_t>(popupControl_)];
  std::string& v = recDraft_.values[static_cast<size_t>(popupControl_)];
  if (f.type == FieldType::Choice) {
    v = f.choices[static_cast<size_t>(index)];
  } else if (index == 1) {
    int32_t day;
    if (!parseIsoDay(v, day)) day = today();
    const DateTime t = fromSeconds(static_cast<int64_t>(day) * 86400);
    editDay_ = t.day;
    editMonth_ = t.month;
    editYear_ = t.year;
    editField_ = 0;
    dateFor_ = DateFor::Record;
    overlay_ = Overlay::SetDate;
    log("ui: dialog open name=record_date");
    return Refresh::Fast;
  } else {
    v = index == 0 ? isoDay(today()) : "";
  }
  return closeOverlay("chosen");
}

Refresh App::tapRecordDate(int x, int y) {
  if (kCancel.contains(x, y)) return closeOverlay("cancel");
  if (!kOk.contains(x, y)) return Refresh::None;
  recDraft_.values[static_cast<size_t>(popupControl_)] =
      isoDay(static_cast<int32_t>(daysFromCivil(editYear_, editMonth_, editDay_)));
  return closeOverlay("ok");
}

// --- Typing --------------------------------------------------------------------------

int App::nextTyped(int after) const {
  const std::vector<SchemaField>& f = rec_->schema.fields;
  for (size_t i = static_cast<size_t>(after + 1); i < f.size(); ++i)
    if (f[i].typed()) return static_cast<int>(i);
  return -1;
}

void App::keepFieldInView() {
  if (screen_ != Screen::RecordEdit || recField_ < 0) return;
  for (const RecordRow& r : recordRows())
    if (r.field == recField_) recPage_ = r.page;
}

Refresh App::focusField(int field, int cursor) {
  screen_ = Screen::RecordEdit;
  if (!kbOpen_) setKeyboardOpen(true);
  kbShift_ = keyboard::Shift::Off;
  kbLayout_ = lettersLayout();
  recField_ = field;
  if (field < 0) return Refresh::Fast;
  if (rec_->schema.fields[static_cast<size_t>(field)].type != FieldType::Text) kbLayout_ = keyboard::Layout::Numbers;
  recCursor_ = std::max(0, std::min(cursor, static_cast<int>(recDraft_.values[static_cast<size_t>(field)].size())));
  keepFieldInView();
  return Refresh::Fast;
}

Refresh App::recordKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  if (modeKey(k) != Refresh::None) return Refresh::Fast;
  if (screen_ == Screen::Records) {
    // A letter on the list goes to the first record that starts with it,
    // as Palm's Look Up did.
    if (k.kind != KeyKind::Char || k.ch < 'a' || k.ch > 'z') return Refresh::None;
    const std::vector<int>& list = recordList();
    for (size_t i = 0; i < list.size(); ++i) {
      const std::string t = recordItemTitle(rec_->schema, rec_->book.all()[static_cast<size_t>(list[i])]);
      if (t.empty() || (t[0] | 0x20) != k.ch) continue;
      rec_->page = static_cast<int>(i) / recordRowsPerPage();
      return Refresh::Fast;
    }
    return Refresh::None;
  }
  if (recField_ < 0) return Refresh::None;
  std::string& v = recDraft_.values[static_cast<size_t>(recField_)];
  switch (k.kind) {
    case KeyKind::Return:
    case KeyKind::Tab: {
      // To the next field typed in; after the last, the keyboard closes.
      const int next = nextTyped(recField_);
      return next >= 0 ? focusField(next, kMaxTypedBytes) : closeKeyboard("return");
    }
    case KeyKind::Delete: {
      if (recCursor_ == 0) return Refresh::None;
      const int start = charStartBefore(v, recCursor_);
      v.erase(static_cast<size_t>(start), static_cast<size_t>(recCursor_ - start));
      recCursor_ = start;
      return Refresh::Fast;
    }
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      const bool number = rec_->schema.fields[static_cast<size_t>(recField_)].type == FieldType::Number;
      if (v.size() >= kMaxTypedBytes || (number && !((c >= '0' && c <= '9') || c == '.' || c == '-'))) return Refresh::None;
      v.insert(static_cast<size_t>(recCursor_), 1, c);
      ++recCursor_;
      if (c >= 'A' && c <= 'Z') kbShift_ = keyboard::Shift::Off;
      return Refresh::Fast;
    }
    default:
      return Refresh::None;
  }
}

// --- The note -------------------------------------------------------------------------

Refresh App::openRecordNote() {
  recNoteBack_ = screen_;
  screen_ = Screen::RecordNote;
  draft_ = recDraft_.values[static_cast<size_t>(rec_->schema.note)];
  draftChanged_ = false;
  wrapValid_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = editTop_ = 0;
  if (kbOpen_) {
    recField_ = -1;
    startEditing(cursor_);
    return Refresh::Fast;
  }
  return draft_.empty() ? openKeyboard(0) : Refresh::Fast;
}

Refresh App::closeRecordNote() {
  setKeyboardOpen(false);
  commitDraft();
  screen_ = recNoteBack_;
  if (screen_ == Screen::RecordView && !commitRecord("note")) return recordNotSaved();
  for (const RecordRow& r : recordRows())
    if (r.field == rec_->schema.note) recPage_ = r.page;
  return Refresh::Fast;
}

}  // namespace ui
