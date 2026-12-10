// Card apps: the card's apps on the launcher, opening one and leaving it
// (card_apps.h). An app's own screens are app_script.cpp's and
// app_records.cpp's.
#include "app.h"

#if X4_UI_CARD_APPS

#include <algorithm>
#include <cstdio>
#include <memory>

#include "app_layout.h"
#include "fonts.h"

namespace ui {

namespace {

// `x` as it was made, with nothing held: assigning it an empty one would
// keep what it has allocated.
template <class T>
void renew(T& x) {
  std::destroy_at(&x);
  std::construct_at(&x);
}

}  // namespace

Refresh App::scanCardApps(uint32_t nowMs) {
  nowMs_ = nowMs;
  const uint32_t t0 = cardHost_.micros ? cardHost_.micros() : 0;
  std::vector<std::string> keys;
  if (cardHost_.source) keys = cardHost_.source->list();
  cost_.findUs = cardHost_.micros ? cardHost_.micros() - t0 : 0;
  const size_t before = cardApps_.size();
  cardApps_.clear();
  for (const std::string& k : keys) cardApps_.push_back({k, cardAppLabel(k)});
  if (!cardApps_.empty() || before)
    log("ui: card apps found=%d us=%lu", cardAppCount(), static_cast<unsigned long>(cost_.findUs));
  if (screen_ != Screen::Launcher || (cardApps_.empty() && !before)) return Refresh::None;
  const int pages = std::max(1, (static_cast<int>(launcherShown().size()) + launcherPerPage() - 1) / launcherPerPage());
  launcherPage_ = std::min(launcherPage_, pages - 1);
  return overlay_ == Overlay::None && !asleep_ ? noteRefresh(Refresh::Fast) : Refresh::None;
}

const char* App::launcherName(int i) const {
  const size_t n = launcherApps_->size(), at = static_cast<size_t>(i);
  return at < n ? (*launcherApps_)[at].name : cardApps_[at - n].label.c_str();
}

Refresh App::openLauncherApp(int i) {
  pressedCell_ = -1;
  if (isCardApp(i)) return openCardApp(i - static_cast<int>(launcherApps_->size()));
  return openApp((*launcherApps_)[static_cast<size_t>(i)].id);
}

Refresh App::openCardAppNow(int i, uint32_t nowMs) {
  nowMs_ = nowMs;
  if (asleep_ || i < 0 || i >= cardAppCount()) return Refresh::None;
  const UseFont use(*this, screenFont());
  const Refresh home = screen_ != Screen::Launcher || overlay_ != Overlay::None ? goHome() : Refresh::None;
  return noteRefresh(moreRefresh(home, openCardApp(i)));
}

Refresh App::openCardApp(int i) {
  closeCardApp("open");
  const auto us = [this] { return cardHost_.micros ? cardHost_.micros() : 0; };
  const uint32_t t0 = us();
  card_ = cardApps_[static_cast<size_t>(i)];
  overlay_ = Overlay::None;
  pressedCell_ = -1;
  scriptView_ = {};
  luaSeen_ = luaCallsSeen_ = 0;
  const uint32_t find = cost_.findUs;
  cost_ = {};
  cost_.key = card_.key;
  cost_.findUs = find;
  log("ui: open card_app=%s", card_.key.c_str());

  std::string schema, script;
  const bool list = cardHost_.source->read(card_.key, kCardAppSchema, schema);
  const bool code = cardHost_.source->read(card_.key, kCardAppScript, script);
  cost_.readUs = us() - t0;
  if (!list && !code) return cardAppFailed("It cannot be opened.", "The card has no app in its folder.");

  if (list) {
    RecordSchema s;
    std::vector<std::string> problems;
    const bool ok = parseRecordSchema(schema, s, &problems);
    for (size_t k = 0; k < problems.size() && k < 5; ++k)
      log("ui: card app=%s file=app.txt %s", card_.key.c_str(), problems[k].c_str());
    if (!ok) return cardAppFailed((card_.key + "/app.txt").c_str(), problems.empty() ? "It is not an app." : problems.back());
    const uint32_t t = us();
    rec_ = std::make_unique<RecordApp>(s, card_.key, cardHost_);
    for (const std::string& n : rec_->schema.seeds) rec_->cats.add(n);
    rec_->storeOk = rec_->book.load();
    cost_.storeUs = us() - t;
    log("ui: records app=%s loaded=%d store=%s", card_.key.c_str(), rec_->book.count(),
        rec_->storeOk ? "ok" : "unavailable");
  }
  cardState_.clear();
  if (code) {
    std::vector<uint8_t> state;
    if (cardHost_.files && cardHost_.files->exists(card_.key + ".state") &&
        cardHost_.files->read(card_.key + ".state", state))
      cardState_.assign(state.begin(), state.end());
    vm_ = std::make_unique<ScriptVm>(card_.key, cardHost_.micros);
    screen_ = rec_ ? Screen::Records : Screen::Script;
    vm_->setClock(clockKnown_, now(nowMs_));
    const bool ok = vm_->start(script, cardState_);
    cost_.startUs = vm_->startUs();
    cost_.compileUs = vm_->compileUs();
    if (!ok) return scriptFailed();
  }
  screen_ = rec_ ? Screen::Records : Screen::Script;
  const uint32_t t = us();
  if (!rec_) {
    updateScript();
  } else if (!updateFoot()) {
    scriptFailed();
  }
  if (!onCardApp()) return fullRefresh();
  cost_.firstUs = us() - t;
  cost_.openUs = us() - t0;
  noteLua();
  log("ui: card app=%s kind=%s read_us=%lu store_us=%lu start_us=%lu compile_us=%lu first_us=%lu open_us=%lu",
      card_.key.c_str(), rec_ ? (vm_ ? "list+script" : "list") : "script", static_cast<unsigned long>(cost_.readUs),
      static_cast<unsigned long>(cost_.storeUs), static_cast<unsigned long>(cost_.startUs),
      static_cast<unsigned long>(cost_.compileUs), static_cast<unsigned long>(cost_.firstUs),
      static_cast<unsigned long>(cost_.openUs));
  return Refresh::Fast;
}

Refresh App::cardAppFailed(const char* headline, const std::string& body) {
  const std::string name = card_.label;
  log("ui: card app=%s error at=\"%s\" what=\"%s\"", card_.key.c_str(), headline, body.c_str());
  const std::string title = headline, text = body;
  // Nothing of a script that failed is asked for again.
  noteLua();
  vm_.reset();
  screen_ = Screen::Launcher;
  closeCardApp("failed");
  if (kbOpen_) setKeyboardOpen(false);
  openAlert(name.c_str(), title.c_str(), text.c_str());
  return fullRefresh();
}

void App::closeCardApp(const char* why) {
  if (card_.key.empty()) return;
  if (rec_) {
    commitRecord(why);
    rec_->records.compactIfDue("leave");
  } else if (vm_) {
    saveScriptState(why);
  }
  noteLua();
  log("ui: card app=%s closed why=%s", card_.key.c_str(), why);
  vm_.reset();
  rec_.reset();
  renew(card_);
  renew(cardState_);
  renew(scriptView_);
  renew(scriptItems_);
  renew(scriptMenus_);
  renew(recDraft_);
  renew(recOpened_);
  renew(recItems_);
  renew(recTitle_);
  for (std::string& n : recMenuNames_) renew(n);
  recField_ = -1;
  scriptMinute_ = -1;
  scriptFresh_ = false;
}

void App::noteLua() {
  if (!vm_) return;
  cost_.luaUs += vm_->us() - luaSeen_;
  cost_.luaCalls += vm_->calls() - luaCallsSeen_;
  luaSeen_ = vm_->us();
  luaCallsSeen_ = vm_->calls();
  cost_.luaBytes = static_cast<uint32_t>(vm_->bytes());
  cost_.luaPeak = static_cast<uint32_t>(vm_->peakBytes());
  if (const uint32_t f = vm_->stackFree()) cost_.luaStackFree = f;
}

CardAppCost App::takeCardAppCost() {
  noteLua();
  const CardAppCost c = cost_;
  cost_.luaUs = cost_.luaCalls = 0;
  return c;
}

bool App::cardAppTap(Point& portrait) const {
  Rect r = {};
  if (overlay_ != Overlay::None) return false;
  if (screen_ == Screen::Script) {
    r = scriptButton(static_cast<int>(scriptView_.buttons.size()) - 1);
  } else if (screen_ == Screen::Records && !recordList().empty()) {
    for (const RecordColumn& c : recordColumns())
      if (c.box) r = recordColumnAt(0, c.column);
  }
  if (r.w == 0) return false;
  const Rect a = areaRect();
  portrait = screenToPortrait(orientation(), a.x + r.x + r.w / 2, a.y + r.y + r.h / 2);
  return true;
}

int App::fillCardApp(int n) {
  if (!rec_ || !rec_->storeOk) return 0;
  const RecordSchema& s = rec_->schema;
  int added = 0;
  for (int i = 0; i < n; ++i) {
    RecordItem it = newRecordItem(s, today() - i / 2, static_cast<uint32_t>(i % (rec_->cats.count() + 1)));
    for (size_t k = 0; k < s.fields.size(); ++k) {
      const SchemaField& f = s.fields[k];
      char text[32];
      switch (f.type) {
        case FieldType::Text:
        case FieldType::Phone:
          std::snprintf(text, sizeof(text), "Sample %d", i + 1);
          break;
        case FieldType::Number:
          std::snprintf(text, sizeof(text), "%d.%02d", 3 + i * 37 % 90, i * 25 % 100);
          break;
        case FieldType::Date:
          std::snprintf(text, sizeof(text), "%s", isoDay(today() - i / 2).c_str());
          break;
        case FieldType::Choice:
          std::snprintf(text, sizeof(text), "%s", f.choices[static_cast<size_t>(i) % f.choices.size()].c_str());
          break;
        case FieldType::YesNo:
          std::snprintf(text, sizeof(text), "%s", i % 3 == 0 ? "yes" : "no");
          break;
      }
      it.values[k] = std::string_view(text);
    }
    if (!rec_->book.save(it)) break;
    ++added;
  }
  if (!updateFoot()) scriptFailed();
  return added;
}

}  // namespace ui

#endif  // X4_UI_CARD_APPS
