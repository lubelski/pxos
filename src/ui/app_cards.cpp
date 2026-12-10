// Card apps (card_apps.h): the card's apps on the launcher, opening one,
// what it keeps, and leaving it. What one shows is app_script.cpp's.
#include <algorithm>
#include <cstring>

#include "app.h"

namespace ui {

namespace {

// Before, in the launcher's order: by name, capitals and small letters
// alike.
bool nameBefore(const char* a, const char* b) {
  const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
  for (; *a && lower(*a) == lower(*b); ++a, ++b) {
  }
  return static_cast<unsigned char>(lower(*a)) < static_cast<unsigned char>(lower(*b));
}

// Where in an app's icon.txt something is wrong: "counter/icon.txt:12".
std::string iconPlace(const std::string& key, const IconText& i) {
  return key + "/" + kCardAppIcon + (i.errorLine ? ":" + std::to_string(i.errorLine) : "");
}

}  // namespace

// --- On the launcher ------------------------------------------------------------

void App::setCardApps(CardAppSource* source, const std::string& known, const std::vector<uint8_t>& icons) {
  cards_ = source;
  cardAt_ = CardAt::Checking;  // not looked at yet
  if (cards_->at() != CardAt::Out) {
    std::vector<CardApp> apps = parseCardAppsText(known);
    giveCardIcons(apps, icons);
    showCardApps(std::move(apps));
  }
  cardAppsChanged_ = cardAppsKnown() != known;
}

void App::startCardListing() {
  listing_ = std::make_unique<CardListing>();
  if (cardAt_ == CardAt::In) listing_->keys = cards_->list();
}

void App::relistCardApps() {
  if (cards_ && cardAt_ == CardAt::In) startCardListing();
}

Refresh App::cardAppsTick() {
  if (!cards_) return Refresh::None;
  // While the card is being checked the list stays as it is; after, it is
  // read again, since the card may be another, or may have been changed.
  if (const CardAt at = cards_->at(); at != cardAt_) {
    cardAt_ = at;
    listing_.reset();
    if (at != CardAt::Checking) startCardListing();
  }
  if (!listing_) return Refresh::None;
  if (listing_->next < listing_->keys.size()) {
    // One app a pass, so that no pass takes long.
    CardApp a;
    if (cards_->look(listing_->keys[listing_->next++], a)) {
      IconText i = cards_->icon(a.key);
      a.icon = std::move(i.icon);
      if (!i.error.empty())
        log("ui: card icon app=%s wrong at=\"%s\" what=\"%s\"", a.key.c_str(), iconPlace(a.key, i).c_str(),
            i.error.c_str());
      listing_->found.push_back(std::move(a));
    }
    return Refresh::None;
  }
  // The launcher's menus and dialogs keep the list they opened on.
  if (screen_ == Screen::Launcher && overlay_ != Overlay::None) return Refresh::None;
  std::vector<CardApp> found = std::move(listing_->found);
  listing_.reset();
  return showCardApps(std::move(found));
}

Refresh App::showCardApps(std::vector<CardApp> apps) {
  if (apps == cardApps_) return Refresh::None;
  cardApps_ = std::move(apps);
  cardAppsChanged_ = true;
  // The launcher's categories know them apart from its own apps, whatever
  // their folders are called.
  cardMembers_.clear();
  for (const CardApp& a : cardApps_) {
    cardMembers_.push_back("card-" + a.key);
    cats_.fileMember(kCatLauncher, cardMembers_.back(), a.category);
  }
  mergeLauncherApps();
  log("ui: card apps found=%d", static_cast<int>(cardApps_.size()));
  if (screen_ != Screen::Launcher) return Refresh::None;
  focused_ = false;
  const int pages = (static_cast<int>(launcherShown().size()) + launcherPerPage() - 1) / launcherPerPage();
  launcherPage_ = std::max(0, std::min(launcherPage_, pages - 1));
  return Refresh::Fast;
}

void App::mergeLauncherApps() {
  allApps_.clear();
  launcherApps_ = ownApps_;
  if (cardApps_.empty()) return;
  allApps_ = *ownApps_;
  for (size_t i = 0; i < cardApps_.size(); ++i) {
    const CardApp& a = cardApps_[i];
    LauncherApp app = {AppId::Calc, a.name.c_str(), cardMembers_[i].c_str(), a.name.c_str(), static_cast<int>(i)};
    // After any other of its name: one of PxOS's own comes first.
    const auto at = std::find_if(allApps_.begin(), allApps_.end(),
                                 [&](const LauncherApp& b) { return nameBefore(app.name, b.name); });
    allApps_.insert(at, app);
  }
  launcherApps_ = &allApps_;
}

// --- Opening and leaving ----------------------------------------------------------

Refresh App::openCardApp(int i) {
  const CardApp app = cardApps_[static_cast<size_t>(i)];  // the list may be made again
  closeCardApp("open");
  pressedCell_ = -1;
  overlay_ = Overlay::None;
  log("ui: open card_app=%s", app.key.c_str());
  card_ = std::make_unique<CardAppOpen>(app);
  std::string text, script;
  const char* file = "";
  const CardRead got = cards_->read(app.key, text, script, file);
  const std::string path = app.key + "/" + file;
  AppText t = parseAppText(text);
  // What app.txt says is wrong comes first: an app for a newer PxOS need
  // not have a main.lua.
  const bool haveText = got == CardRead::Read || std::strcmp(file, kCardAppScript) == 0;
  if (haveText && !t.error.empty()) {
    std::string where = app.key + "/" + kCardAppText;
    if (t.errorLine) where += ":" + std::to_string(t.errorLine);
    return cardAppFailed(where, t.error);
  }
  switch (got) {
    case CardRead::Read:
      break;
    case CardRead::NoCard:
      return cardAppFailed("The card can't be read.", app.name + " is kept on it.");
    case CardRead::Missing:
      return cardAppFailed(path, "This file is not on the card.");
    case CardRead::TooLarge:
      return cardAppFailed(path, "This file is larger than " + std::to_string(kMaxCardAppFile / 1024) + " KB.");
  }
  card_->kept = cardStates_.get(app.key);
  card_->state = card_->kept.state;
  takeCardAppPrefs(t.prefs);
  giveCardAppPrefs();
  if (settings_.developerMode) card_->vm.allowStuck();
  card_->vm.setClock(clockKnown_, now(nowMs_));
  if (t.fields.any()) return openRecords(std::move(t.fields), script);
  screen_ = Screen::Script;
  if (!card_->vm.start(script, card_->state)) return scriptFailed();
  updateScript();
  return Refresh::Fast;
}

// By value: the app's own words go with it.
Refresh App::cardAppFailed(std::string where, std::string what) {
  const std::string name = card_->app.name;
  const bool shown = card_->shown;
  log("ui: card app=%s failed at=\"%s\" what=\"%s\"", card_->app.key.c_str(), where.c_str(), what.c_str());
  closeCardApp("failed");
  screen_ = Screen::Launcher;
  openAlert(name.c_str(), where.c_str(), what.c_str());
  return shown ? fullRefresh() : Refresh::Fast;
}

void App::closeCardApp(const char* why) {
  if (!card_) return;
  const std::string name = card_->app.name;
  const bool stored = !records() || commitRecord(why);
  saveCardAppState(why);
  log("ui: card app=%s closed why=%s longest_ms=%lu lua_peak=%lu stack_free=%lu", card_->app.key.c_str(), why,
      static_cast<unsigned long>(card_->vm.longestMs()), static_cast<unsigned long>(card_->vm.peakBytes()),
      static_cast<unsigned long>(card_->vm.stackFree()));
  card_.reset();
  if (!stored && overlay_ == Overlay::None) openAlert(name.c_str(), "Not saved", "The store is full or not available.");
}

bool App::cardIconAlert() {
  if (!card_) return false;
  const IconText i = cards_->icon(card_->app.key);
  if (i.error.empty()) return false;
  openAlert(card_->app.name.c_str(), iconPlace(card_->app.key, i).c_str(), i.error.c_str());
  return true;
}

// --- What it keeps ------------------------------------------------------------------

void App::saveCardAppState(const char* why) {
  CardAppState s;
  s.state = card_->state;
  bool changed = s.state != card_->kept.state;
  for (size_t i = 0; i < card_->prefs.size(); ++i) {
    const CardAppPref& p = card_->prefs[i];
    const std::string& word = p.choices[card_->prefValues[i]];
    const auto was = std::find_if(card_->kept.prefs.begin(), card_->kept.prefs.end(),
                                  [&p](const auto& k) { return k.first == p.key; });
    // One never chosen is not written, so that app.txt's default is its.
    const bool kept = was != card_->kept.prefs.end();
    if (!kept && card_->prefValues[i] == 0) continue;
    changed = changed || !kept || was->second != word;
    s.prefs.emplace_back(p.key, word);
  }
  if (!changed) return;
  const bool ok = cardStates_.save(card_->app.key, s);
  log("ui: card state saved app=%s bytes=%u ok=%d why=%s", card_->app.key.c_str(),
      static_cast<unsigned>(s.state.size()), ok ? 1 : 0, why);
  card_->kept = std::move(s);
  if (!ok && overlay_ == Overlay::None)
    openAlert(card_->app.name.c_str(), "Not saved", "The store is full or not available.");
}

void App::takeCardAppPrefs(const std::vector<CardAppPref>& prefs) {
  CardAppOpen& c = *card_;
  c.prefs = prefs;
  c.prefsTitle = c.app.name + " Preferences";
  for (const CardAppPref& p : c.prefs) {
    std::vector<const char*>& words = c.choices.emplace_back();
    uint32_t value = 0;
    for (const std::string& w : p.choices) words.push_back(w.c_str());
    for (const auto& [key, word] : c.kept.prefs)
      if (key == p.key)
        value = static_cast<uint32_t>(std::find(p.choices.begin(), p.choices.end(), word) - p.choices.begin());
    c.prefValues.push_back(value < p.choices.size() ? value : 0);
    c.prefList.push_back({p.key.c_str(), p.label.c_str(), nullptr, static_cast<uint8_t>(p.choices.size()), 0});
  }
  for (size_t i = 0; i < c.choices.size(); ++i) c.prefList[i].choices = c.choices[i].data();
  c.prefsSpec = {c.app.key.c_str(), c.prefsTitle.c_str(), 1, c.prefList.data(),
                 static_cast<uint8_t>(c.prefList.size())};
}

bool App::setCardAppPrefs(const std::vector<uint32_t>& values) {
  if (values == card_->prefValues) return false;
  card_->prefValues = values;
  giveCardAppPrefs();
  if (records()) records()->footMade = false;
  saveCardAppState("preferences");
  return true;
}

// The script's `pref`: the word chosen for each.
void App::giveCardAppPrefs() {
  std::vector<std::pair<std::string, std::string>> p;
  for (size_t i = 0; i < card_->prefs.size(); ++i)
    p.emplace_back(card_->prefs[i].key, card_->prefs[i].choices[card_->prefValues[i]]);
  card_->vm.setPrefs(std::move(p));
}

}  // namespace ui
