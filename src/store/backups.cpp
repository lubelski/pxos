#include "backups.h"

#include <algorithm>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "card_records.h"

namespace store {

namespace {

using Owner = CardCopy::Owner;
using Lock = std::lock_guard<std::mutex>;

constexpr size_t kManifestMax = 4096;
constexpr size_t kCategoriesMax = 64 * 1024;
constexpr size_t kHeadBytes = 64;

std::string appFolder(const std::string& app) { return std::string(storage::kCardFolder) + "/" + app; }
std::string snapshotPath(const std::string& folder) { return std::string(kBackupsFolder) + "/" + folder; }
std::string appFile(const std::string& app) { return app + ".txt"; }

enum class Step : uint8_t { Ok, Paused, Failed };

// Holding the lock: the card is mounted and this store's. `why` says
// what it is not.
Step begin(CardCopy& cc, const char*& why) {
  if (!cc.mountedOrCheck()) {
    why = "no_card";
    return Step::Failed;
  }
  Owner o = cc.cardOwner();
  if (o == Owner::Failed && cc.ioFailed()) o = cc.cardOwner();
  if (o == Owner::Ours) return Step::Ok;
  // Another device's; or one whose store.txt does not read, or that will
  // not take ours: a card that does not read or write.
  why = o == Owner::Other ? "other_device" : o == Owner::Unclaimed ? "card_error" : "no_card";
  return Step::Failed;
}

// Holding the lock, after a read or write failed: the card gone, or one
// that does not read or write.
const char* failure(CardCopy& cc) { return cc.ioFailed() ? "card_error" : "no_card"; }

bool writeVerified(storage::CardDriver& d, const std::string& path, std::string_view bytes) {
  const auto* p = reinterpret_cast<const uint8_t*>(bytes.data());
  if (!d.writeFile(path.c_str(), p, bytes.size())) return false;
  std::vector<uint8_t> back;
  return d.readWhole(path.c_str(), back, bytes.size()) && back.size() == bytes.size() &&
         (bytes.empty() || std::memcmp(back.data(), p, bytes.size()) == 0);
}

// A folder in kBackupsFolder named like a snapshot.
struct Found {
  enum class Kind : uint8_t { Whole, Unfinished, NotOurs };
  std::string name;
  uint32_t number = 0;
  Kind kind = Kind::Unfinished;
  Manifest m;
};

// Lists the snapshot folders and reads each one's manifest. A folder with
// no manifest is unfinished; one whose manifest is not ours, or another
// store's, is left alone.
Step findSnapshots(CardCopy& cc, uint32_t storeId, std::vector<Found>& out, const char*& why) {
  storage::CardDriver& d = cc.driver();
  std::vector<std::string> names;
  {
    Lock g(cc.lock());
    if (!d.makeFolder(storage::kCardFolder) || !d.makeFolder(kBackupsFolder) || !d.listFolder(kBackupsFolder, names)) {
      why = failure(cc);
      return Step::Failed;
    }
  }
  std::sort(names.begin(), names.end());
  out.clear();
  for (const std::string& name : names) {
    Found f;
    if (!parseSnapshotFolderName(name, f.number)) continue;
    if (cc.pausing()) return Step::Paused;
    Lock g(cc.lock());
    f.name = name;
    const std::string path = snapshotPath(name) + "/" + kManifestName;
    size_t size = 0;
    std::vector<uint8_t> bytes;
    if (!d.fileSize(path.c_str(), size)) {
      f.kind = Found::Kind::Unfinished;
    } else if (size > kManifestMax) {
      f.kind = Found::Kind::NotOurs;
    } else if (!d.readWhole(path.c_str(), bytes, kManifestMax)) {
      why = failure(cc);
      return Step::Failed;
    } else {
      f.kind = parseManifest(bytes.data(), bytes.size(), f.m) && f.m.store == storeId ? Found::Kind::Whole
                                                                                       : Found::Kind::NotOurs;
    }
    out.push_back(std::move(f));
  }
  return Step::Ok;
}

const Found* newestWhole(const std::vector<Found>& found) {
  const Found* best = nullptr;
  for (const Found& f : found)
    if (f.kind == Found::Kind::Whole && (!best || f.number > best->number)) best = &f;
  return best;
}

SnapshotInfo infoOf(const Found& f) {
  SnapshotInfo s;
  s.number = f.m.number ? f.m.number : f.number;
  s.taken = f.m.taken;
  s.folder = f.name;
  s.apps = f.m.apps;
  s.settings = f.m.settings;
  return s;
}

// Removes the snapshots the rule does not keep, and unfinished ones: in
// each, only the files of ours (their first line), the manifest first, so
// a prune cut off leaves an unfinished snapshot, never one that looks
// whole; then the folder, if nothing else is in it.
Step prune(CardCopy& cc, std::vector<Found>& found, int& removed, int& left, const char*& why) {
  storage::CardDriver& d = cc.driver();
  std::vector<SnapshotEntry> entries;
  std::vector<size_t> whole;
  for (size_t i = 0; i < found.size(); ++i) {
    if (found[i].kind != Found::Kind::Whole) continue;
    entries.push_back({found[i].number, found[i].m.taken});
    whole.push_back(i);
  }
  const std::vector<bool> keep = keepSnapshots(entries);
  std::vector<bool> drop(found.size(), false);
  for (size_t k = 0; k < whole.size(); ++k) drop[whole[k]] = !keep[k];
  for (size_t i = 0; i < found.size(); ++i)
    if (found[i].kind == Found::Kind::Unfinished) drop[i] = true;
  std::vector<Found> kept;
  for (size_t i = 0; i < found.size(); ++i) {
    if (!drop[i]) {
      kept.push_back(std::move(found[i]));
      continue;
    }
    if (cc.pausing()) return Step::Paused;
    Lock g(cc.lock());
    const std::string folder = snapshotPath(found[i].name);
    std::vector<std::string> names;
    if (!d.listFolder(folder.c_str(), names)) continue;  // not a folder: not ours
    std::stable_partition(names.begin(), names.end(), [](const std::string& n) { return n == kManifestName; });
    bool all = true;
    for (const std::string& n : names) {
      const std::string p = folder + "/" + n;
      std::vector<uint8_t> head;
      if (!d.readStart(p.c_str(), head, kHeadBytes) || !ourFileLine(head.data(), head.size())) {
        all = false;  // a person's file, or a folder: left, and the snapshot's folder with it
        continue;
      }
      if (!d.removeFile(p.c_str())) {
        why = failure(cc);
        return Step::Failed;
      }
    }
    if (all && d.removeFolder(folder.c_str())) {
      ++removed;
    } else {
      ++left;
      found[i].kind = Found::Kind::Unfinished;
      kept.push_back(std::move(found[i]));
    }
  }
  found = std::move(kept);
  return Step::Ok;
}

}  // namespace

uint32_t loadStoreId(Files& files, const Env& env) {
  if (!files.available()) return 0;
  constexpr const char* kName = "store.txt";
  std::vector<uint8_t> bytes;
  uint32_t id = 0;
  if (files.exists(kName) && files.read(kName, bytes) && parseStoreIdText(bytes.data(), bytes.size(), id)) return id;
  if (files.exists(kName)) {
    // There, and not one of ours: left as it is, and no id.
    if (env.log) env.log("ui: store id unreadable");
    return 0;
  }
  uint32_t x = 0x2545F491u;
  while (id == 0) {
    if (env.random) {
      id = env.random();
    } else {
      x ^= x << 13;
      x ^= x >> 17;
      x ^= x << 5;
      id = x;
    }
  }
  const std::string text = storeIdText(id);
  if (!files.replace(kName, reinterpret_cast<const uint8_t*>(text.data()), text.size())) return 0;
  if (env.log) {
    char line[48], hex[9];
    formatId(id, hex);
    std::snprintf(line, sizeof(line), "ui: store id made id=%s", hex);
    env.log(line);
  }
  return id;
}

int SnapshotInfo::records(const std::string& name) const {
  for (const Manifest::App& a : apps)
    if (a.name == name) return a.records;
  return -1;
}

// --- The tasks ---------------------------------------------------------------

struct Backups::SnapshotJob : CardTask {
  Backups* b = nullptr;
  const char* reason = "";
  Next next = Next::Nothing;
  uint32_t storeId = 0;
  int64_t taken = kNoTime;
  uint64_t state = 0;
  std::vector<std::pair<std::string, Text>> files;
  std::vector<Manifest::App> apps;
  bool settings = false;
  bool categories = false;
  uint32_t changesAtSend = 0;
  // What happened.
  bool ok = false, took = false, haveNewest = false;
  const char* failed = "none";
  const char* pruneFailed = "none";
  uint32_t number = 0;
  std::string folder;
  SnapshotInfo newest;
  uint64_t newestHash = 0;
  int pruned = 0, left = 0;
  uint32_t ms = 0;

  bool run(CardCopy& cc) override {
    storage::CardDriver& d = cc.driver();
    ok = took = haveNewest = false;
    failed = pruneFailed = "none";
    pruned = left = 0;
    const uint32_t t0 = d.nowMs();
    {
      Lock g(cc.lock());
      if (cc.pausing()) return false;
      if (begin(cc, failed) != Step::Ok) return true;
    }
    std::vector<Found> found;
    Step s = findSnapshots(cc, storeId, found, failed);
    if (s == Step::Paused) return false;
    if (s != Step::Ok) return true;
    const Found* last = newestWhole(found);
    if (!last || last->m.state != state) {
      uint32_t top = 0;
      for (const Found& f : found) top = std::max(top, f.number);
      number = top + 1;
      folder = snapshotFolderName(number, taken);
      const std::string path = snapshotPath(folder);
      {
        Lock g(cc.lock());
        if (!d.makeFolder(path.c_str())) {
          failed = failure(cc);
          return true;
        }
      }
      for (const auto& f : files) {
        if (cc.pausing()) return false;
        Lock g(cc.lock());
        if (!writeVerified(d, path + "/" + f.first, f.second)) {
          failed = failure(cc);
          return true;
        }
      }
      Found made;
      made.name = folder;
      made.number = number;
      made.kind = Found::Kind::Whole;
      made.m.number = number;
      made.m.taken = taken;
      made.m.store = storeId;
      made.m.state = state;
      made.m.apps = apps;
      made.m.settings = settings;
      made.m.categories = categories;
      {
        if (cc.pausing()) return false;
        Lock g(cc.lock());
        if (!writeVerified(d, path + "/" + kManifestName, manifestText(made.m))) {
          failed = failure(cc);
          return true;
        }
      }
      took = true;
      found.push_back(std::move(made));
    }
    s = prune(cc, found, pruned, left, pruneFailed);
    if (s == Step::Paused) return false;
    if (const Found* n = newestWhole(found)) {
      haveNewest = true;
      newest = infoOf(*n);
      newestHash = n->m.state;
    }
    ok = true;
    ms = d.nowMs() - t0;
    return true;
  }
  void finish() override { b->snapshotDone(*this); }
};

struct Backups::ListJob : CardTask {
  Backups* b = nullptr;
  uint32_t storeId = 0;
  bool ok = false;
  const char* failed = "none";
  std::vector<SnapshotInfo> list;  // newest first
  uint64_t newestHash = 0;

  bool run(CardCopy& cc) override {
    ok = false;
    failed = "none";
    list.clear();
    {
      Lock g(cc.lock());
      if (cc.pausing()) return false;
      if (begin(cc, failed) != Step::Ok) return true;
    }
    std::vector<Found> found;
    const Step s = findSnapshots(cc, storeId, found, failed);
    if (s == Step::Paused) return false;
    if (s != Step::Ok) return true;
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.number > b.number; });
    for (const Found& f : found) {
      if (f.kind != Found::Kind::Whole) continue;
      if (list.empty()) newestHash = f.m.state;
      list.push_back(infoOf(f));
    }
    ok = true;
    return true;
  }
  void finish() override { b->listDone(*this); }
};

struct Backups::ReadJob : CardTask {
  Backups* b = nullptr;
  uint32_t storeId = 0, number = 0;
  bool settings = false;
  std::vector<std::string> appNames;
  bool ok = false, settingsFound = false, categoriesFound = false;
  const char* failed = "none";
  SnapshotInfo info;
  std::vector<std::pair<std::string, List<uint8_t>>> apps;  // only those it holds
  std::string settingsText;
  std::string categoriesText;

  bool run(CardCopy& cc) override {
    storage::CardDriver& d = cc.driver();
    ok = settingsFound = categoriesFound = false;
    failed = "none";
    apps.clear();
    settingsText.clear();
    categoriesText.clear();
    {
      Lock g(cc.lock());
      if (cc.pausing()) return false;
      if (begin(cc, failed) != Step::Ok) return true;
    }
    std::vector<Found> found;
    const Step s = findSnapshots(cc, storeId, found, failed);
    if (s == Step::Paused) return false;
    if (s != Step::Ok) return true;
    const Found* f = nullptr;
    bool notOurs = false;
    for (const Found& x : found) {
      if (x.number != number) continue;
      if (x.kind == Found::Kind::Whole) f = &x;
      notOurs = notOurs || x.kind == Found::Kind::NotOurs;
    }
    if (!f) {
      failed = notOurs ? "other_store" : "not_found";
      return true;
    }
    if (f->m.format > kSnapshotFormat) {
      // Written by newer firmware: not read in part.
      failed = "newer";
      return true;
    }
    info = infoOf(*f);
    const std::string path = snapshotPath(f->name);
    std::vector<std::string> wanted = appNames;
    // A card app's that the store holds none of now.
    for (const Manifest::App& a : f->m.apps)
      if (isCardRecords(a.name) && std::find(wanted.begin(), wanted.end(), a.name) == wanted.end())
        wanted.push_back(a.name);
    if (settings) wanted.push_back("");  // the settings file
    for (const std::string& app : wanted) {
      if (cc.pausing()) return false;
      Lock g(cc.lock());
      const std::string p = path + "/" + (app.empty() ? std::string(kSettingsName) : appFile(app));
      size_t size = 0;
      if (!d.fileSize(p.c_str(), size)) continue;  // it holds none
      std::vector<uint8_t> bytes;
      if (!d.readWhole(p.c_str(), bytes, size)) {
        failed = failure(cc);
        return true;
      }
      if (app.empty()) {
        settingsFound = true;
        settingsText.assign(bytes.begin(), bytes.end());
      } else {
        apps.push_back({app, List<uint8_t>(bytes.begin(), bytes.end())});
      }
    }
    {
      // Its categories, when it holds them (a snapshot from before
      // categories does not).
      if (cc.pausing()) return false;
      Lock g(cc.lock());
      const std::string p = path + "/" + kCategoriesName;
      size_t size = 0;
      if (d.fileSize(p.c_str(), size)) {
        std::vector<uint8_t> bytes;
        if (size > kCategoriesMax || !d.readWhole(p.c_str(), bytes, size)) {
          failed = size > kCategoriesMax ? "read" : failure(cc);
          return true;
        }
        categoriesFound = true;
        categoriesText.assign(bytes.begin(), bytes.end());
      }
    }
    ok = true;
    return true;
  }
  void finish() override { b->readDone(*this); }
};

struct Backups::ScanJob : CardTask {
  Backups* b = nullptr;
  std::vector<std::string> appNames;
  bool ok = false;
  const char* failed = "none";
  std::vector<std::vector<ScannedFile>> files;  // by app
  uint32_t ms = 0;

  bool run(CardCopy& cc) override {
    storage::CardDriver& d = cc.driver();
    ok = false;
    failed = "none";
    const uint32_t t0 = d.nowMs();
    {
      Lock g(cc.lock());
      if (cc.pausing()) return false;
      if (begin(cc, failed) != Step::Ok) return true;
      // And the folders of card apps that the store holds nothing of.
      std::vector<std::string> folders;
      if (!d.listFolder(storage::kCardFolder, folders)) {
        failed = failure(cc);
        return true;
      }
      for (const std::string& f : folders)
        if (isCardRecords(f) && std::find(appNames.begin(), appNames.end(), f) == appNames.end()) appNames.push_back(f);
    }
    files.assign(appNames.size(), {});
    for (size_t a = 0; a < appNames.size(); ++a) {
      const std::string folder = appFolder(appNames[a]);
      std::vector<std::string> names;
      {
        Lock g(cc.lock());
        if (!d.makeFolder(folder.c_str()) || !d.listFolder(folder.c_str(), names)) {
          failed = failure(cc);
          return true;
        }
      }
      for (const std::string& name : names) {
        ScannedFile f;
        f.name = name;
        std::string ext = name.size() > 4 ? name.substr(name.size() - 4) : std::string();
        for (char& ch : ext)
          if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        const bool txt = name[0] != '.' && ext == ".txt";
        if (txt) {
          if (cc.pausing()) return false;
          Lock g(cc.lock());
          const std::string p = folder + "/" + name;
          size_t size = 0;
          std::vector<uint8_t> bytes;
          if (!d.fileSize(p.c_str(), size)) {
            f.status = ScannedFile::Status::Unreadable;  // a folder, or gone
          } else if (size > kImportReadMax) {
            f.status = ScannedFile::Status::TooLarge;
          } else if (!d.readWhole(p.c_str(), bytes, kImportReadMax)) {
            if (!cc.ioFailed()) {
              failed = "no_card";
              return true;
            }
            f.status = ScannedFile::Status::Unreadable;
          } else {
            f.bytes.assign(bytes.begin(), bytes.end());
          }
        }
        files[a].push_back(std::move(f));
      }
    }
    ok = true;
    ms = d.nowMs() - t0;
    return true;
  }
  void finish() override { b->scanDone(*this); }
};

// Import's write-back: each file brought in gets the record's card file,
// our header and all, so the card copy can keep it up to date from then
// on; a file under another name is then renamed to the record's, unless
// that name is taken.
struct Backups::AdoptJob : CardTask {
  Backups* b = nullptr;
  struct Item {
    std::string app, file;
    uint32_t id = 0, rev = 0;
    Text text;
    bool ok = false;       // the record's file holds `text`
    bool renamed = false;  // the person's file became the record's
  };
  std::vector<Item> items;

  bool run(CardCopy& cc) override {
    storage::CardDriver& d = cc.driver();
    for (Item& it : items) it.ok = it.renamed = false;
    {
      Lock g(cc.lock());
      if (cc.pausing()) return false;
      const char* why;
      if (begin(cc, why) != Step::Ok) return true;
    }
    for (Item& it : items) {
      if (cc.pausing()) return false;
      Lock g(cc.lock());
      const std::string folder = appFolder(it.app);
      const std::string from = folder + "/" + it.file, to = folder + "/" + cardName(it.id);
      size_t size;
      std::vector<uint8_t> back;
      const auto holds = [&](const std::string& p) {
        return d.readWhole(p.c_str(), back, it.text.size()) && back.size() == it.text.size() &&
               std::memcmp(back.data(), it.text.data(), back.size()) == 0;
      };
      if (!d.fileSize(from.c_str(), size)) {
        it.ok = holds(to);  // done by a run cut off by a pause
        continue;
      }
      if (!writeVerified(d, from, it.text)) {
        if (!cc.ioFailed()) return true;
        continue;
      }
      if (from == to) {
        it.ok = true;
        continue;
      }
      if (d.fileSize(to.c_str(), size)) continue;  // the name is taken: left, with our header
      it.ok = it.renamed = d.renameFile(from.c_str(), to.c_str()) && holds(to);
      cc.logf("ui: import adopt app=%s file=\"%s\" ok=%d", it.app.c_str(), it.file.c_str(), it.ok ? 1 : 0);
    }
    return true;
  }
  void finish() override { b->adoptDone(*this); }
};

// The card's /pxos/categories.txt: written when it does not
// hold the names already. A file there that is not ours is left alone.
struct Backups::CategoriesJob : CardTask {
  Backups* b = nullptr;
  std::string text;
  bool ok = false, written = false, foreign = false;
  const char* failed = "none";

  bool run(CardCopy& cc) override {
    storage::CardDriver& d = cc.driver();
    ok = written = foreign = false;
    failed = "none";
    Lock g(cc.lock());
    if (cc.pausing()) return false;
    if (begin(cc, failed) != Step::Ok) return true;
    size_t size = 0;
    std::vector<uint8_t> bytes;
    if (d.fileSize(kCategoriesFile, size)) {
      if (!d.readStart(kCategoriesFile, bytes, kHeadBytes)) {
        failed = failure(cc);
        return true;
      }
      if (!ourFileLine(bytes.data(), bytes.size())) {
        foreign = true;
        ok = true;
        return true;
      }
      if (size == text.size() && d.readWhole(kCategoriesFile, bytes, size) && bytes.size() == size &&
          (size == 0 || std::memcmp(bytes.data(), text.data(), size) == 0)) {
        ok = true;
        return true;
      }
    }
    if (!d.makeFolder(storage::kCardFolder) || !writeVerified(d, kCategoriesFile, text)) {
      failed = failure(cc);
      return true;
    }
    ok = written = true;
    return true;
  }
  void finish() override { b->categoriesDone(*this); }
};

// --- The main loop ---------------------------------------------------------------

Backups::Backups(CardCopy& copy, const Env& env) : copy_(copy), env_(env) {}

void Backups::log(const char* fmt, ...) const {
  if (!env_.log) return;
  char buf[220];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  env_.log(buf);
}

void Backups::add(Collection* c, const AppRules& rules) {
  auto at = apps_.end();
  if (isCardRecords(c->name()))
    at = std::find_if(apps_.begin(), apps_.end(),
                      [c](const App& a) { return isCardRecords(a.c->name()) && a.c->name() > c->name(); });
  apps_.insert(at, {c, rules});
  changesAtSnapshot_ += c->changes();
}

Backups::App* Backups::appFor(const std::string& name) {
  const auto find = [&]() -> App* {
    for (App& a : apps_)
      if (a.c->name() == name) return &a;
    return nullptr;
  };
  if (App* a = find()) return a;
  if (cardRecords_) cardRecords_->open(name);
  return find();
}

void Backups::booted() { bootDue_ = true; }

uint32_t Backups::totalChanges() const {
  uint32_t n = 0;
  for (const App& a : apps_) n += a.c->changes();
  return n;
}

uint64_t snapshotStateOf(const std::vector<const Collection*>& apps, const std::string* settings,
                         const std::string* categories) {
  StateHash h;
  for (const Collection* c : apps) {
    h.app(c->name());
    std::vector<std::pair<uint32_t, uint64_t>> recs;
    for (int i = 0; i < c->count(); ++i) recs.push_back({c->at(i).id, c->cardHash(c->at(i))});
    std::sort(recs.begin(), recs.end());
    for (const auto& r : recs) h.record(r.first, r.second);
  }
  if (settings) h.text(*settings);
  if (categories) h.text(*categories);
  return h.value();
}

SnapshotFiles snapshotFilesOf(const std::vector<const Collection*>& apps, const std::string* settings,
                              const std::string* categories, uint32_t storeId, int64_t taken, bool manifest) {
  SnapshotFiles f;
  f.state = snapshotStateOf(apps, settings, categories);
  for (const Collection* c : apps) {
    List<Text> cards;
    for (int i = 0; i < c->count(); ++i) cards.push_back(c->cardTextOf(c->at(i)));
    Text text;
    snapshotAppText(c->name(), cards, taken, text);
    f.files.push_back({appFile(c->name()), std::move(text)});
    f.apps.push_back({c->name(), c->count()});
  }
  if (settings) {
    f.files.push_back({kSettingsName, Text(*settings)});
    f.settings = true;
  }
  if (categories) {
    f.files.push_back({kCategoriesName, Text(*categories)});
    f.categories = true;
  }
  if (manifest) {
    Manifest m;
    m.number = 0;
    m.taken = taken;
    m.store = storeId;
    m.state = f.state;
    m.apps = f.apps;
    m.settings = f.settings;
    m.categories = f.categories;
    f.files.push_back({kManifestName, Text(manifestText(m))});
  }
  return f;
}

uint64_t Backups::state() const {
  std::vector<const Collection*> apps;
  for (const App& a : apps_) apps.push_back(a.c);
  const std::string settings = settings_ ? settings_() : std::string();
  const std::string categories = categories_ ? categories_->text() : std::string();
  return snapshotStateOf(apps, settings_ ? &settings : nullptr, categories_ ? &categories : nullptr);
}

int Backups::importChanged() const {
  int n = 0;
  for (const ImportPlan& p : plans_) n += p.changed;
  return n;
}
int Backups::importAdded() const {
  int n = 0;
  for (const ImportPlan& p : plans_) n += p.added;
  return n;
}
int Backups::importSkipped() const {
  int n = 0;
  for (const ImportPlan& p : plans_) n += static_cast<int>(p.skipped.size());
  return n;
}

void Backups::categoriesDone(CategoriesJob& j) {
  catInFlight_ = false;
  log("ui: card categories written=%d ok=%d foreign=%d failed=%s bytes=%u", j.written ? 1 : 0, j.ok ? 1 : 0,
      j.foreign ? 1 : 0, j.failed, static_cast<unsigned>(j.text.size()));
}

void Backups::service() {
  if (!copy_.mounted() && newestState_ != Newest::Unknown) {
    newestState_ = Newest::Unknown;
    ++revision_;
  }
  // The card's categories.txt, once the card is up and caught up: after a
  // change of the categories, or a card found. Tried once each time.
  if (categories_ && !catInFlight_ && copy_.storeId() != 0 && copy_.ready() && copy_.settled() &&
      (!catWritten_ || categories_->revision() != catRevision_ || copy_.cardsFound() != catCards_)) {
    catWritten_ = true;
    catRevision_ = categories_->revision();
    catCards_ = copy_.cardsFound();
    auto j = std::make_shared<CategoriesJob>();
    j->b = this;
    j->text = categories_->text();
    catInFlight_ = true;
    copy_.submit(j);
  }
  if (waitForCard_ && copy_.revision() != failedAt_) waitForCard_ = false;
  if (copy_.cardsFound() != cardsSeen_) {
    // A card found: its snapshots are looked at, and one is taken if it
    // does not hold the store as it is.
    cardsSeen_ = copy_.cardsFound();
    cardDue_ = true;
  }
  if (inFlight_ > 0 || copy_.storeId() == 0 || apps_.empty()) return;
  if (op_ != Op::None && op_ != Op::Done) return;
  if (waitForCard_ || !copy_.ready() || !copy_.settled()) return;
  const uint32_t changes = totalChanges();
  const bool saves = changes - changesAtSnapshot_ >= static_cast<uint32_t>(kSnapshotEverySaves);
  if (!bootDue_ && !cardDue_ && !saves) return;
  if (!bootDue_ && !cardDue_ && newestState_ == Newest::Known && state() == newestHash_) {
    changesAtSnapshot_ = changes;  // as the newest holds it: nothing to take
    return;
  }
  sendSnapshot(bootDue_ ? "boot" : cardDue_ ? "card" : "saves", Next::Nothing);
}

SnapshotFiles Backups::snapshotFiles(uint32_t storeId, int64_t taken, bool manifest) const {
  std::vector<const Collection*> apps;
  for (const App& a : apps_) apps.push_back(a.c);
  const std::string settings = settings_ ? settings_() : std::string();
  const std::string categories = categories_ ? categories_->text() : std::string();
  return snapshotFilesOf(apps, settings_ ? &settings : nullptr, categories_ ? &categories : nullptr, storeId, taken,
                         manifest);
}

void Backups::sendSnapshot(const char* reason, Next next) {
  auto j = std::make_shared<SnapshotJob>();
  j->b = this;
  j->reason = reason;
  j->next = next;
  j->storeId = copy_.storeId();
  int64_t now = kNoTime;
  if (env_.clock && env_.clock(now)) j->taken = now;
  SnapshotFiles f = snapshotFiles(j->storeId, j->taken, false);
  j->state = f.state;
  j->files = std::move(f.files);
  j->apps = std::move(f.apps);
  j->settings = f.settings;
  j->categories = f.categories;
  j->changesAtSend = totalChanges();
  ++inFlight_;
  copy_.submit(j);
}

void Backups::snapshotDone(SnapshotJob& j) {
  --inFlight_;
  if (j.ok) {
    bootDue_ = cardDue_ = false;
    changesAtSnapshot_ = j.changesAtSend;
    newestState_ = j.haveNewest ? Newest::Known : Newest::None;
    newest_ = j.newest;
    newestHash_ = j.newestHash;
    ++revision_;
    int records = 0;
    for (const Manifest::App& a : j.apps) records += a.records;
    if (j.took) {
      log("ui: snapshot reason=%s taken=1 number=%u folder=%s records=%d settings=%d pruned=%d left=%d ms=%u", j.reason,
          static_cast<unsigned>(j.number), j.folder.c_str(), records, j.settings ? 1 : 0, j.pruned, j.left,
          static_cast<unsigned>(j.ms));
    } else {
      log("ui: snapshot reason=%s taken=0 why=unchanged newest=%u pruned=%d left=%d ms=%u", j.reason,
          static_cast<unsigned>(j.haveNewest ? j.newest.number : 0), j.pruned, j.left, static_cast<unsigned>(j.ms));
    }
  } else {
    log("ui: snapshot reason=%s taken=0 failed=%s", j.reason, j.failed);
    if (j.next == Next::Nothing) {
      // Not again until the card changes, or the next save.
      waitForCard_ = true;
      failedAt_ = copy_.revision();
    }
  }
  if (j.next == Next::Nothing) return;
  if (!j.ok) {
    finishOp(false, std::strcmp(j.failed, "other_device") == 0 ? "other_device" : "snapshot");
    return;
  }
  // The snapshot that holds the store as it was: this one, or the newest
  // when that already held it.
  outcome_.snapshot = j.took ? j.number : (j.haveNewest ? j.newest.number : 0);
  outcome_.snapshotTaken = j.took;
  if (j.next == Next::Import) {
    applyImport();
  } else if (j.next == Next::Restore) {
    applyRestore();
  } else {
    finishOp(true, "none");
  }
}

bool Backups::canStart(const char* what) {
  if (copy_.storeId() != 0 && copy_.ready()) return true;
  const char* why = copy_.otherDevice() ? "other_device" : "not_ready";
  log("ui: %s refused reason=%s", what, why);
  finishOp(false, why);
  return false;
}

void Backups::finishOp(bool ok, const char* failed) {
  op_ = Op::Done;
  outcome_.ok = ok;
  outcome_.failed = failed;
  ++revision_;
}

void Backups::dismiss() {
  if (op_ != Op::Listed && op_ != Op::Scanned && op_ != Op::Done) return;
  op_ = Op::None;
  plans_.clear();
  list_.clear();
  restoring_ = Restoring();
  ++revision_;
}

void Backups::listSnapshots() {
  if (op_ != Op::None && op_ != Op::Done) return;
  outcome_ = Outcome();
  list_.clear();
  if (!canStart("restore list")) return;
  op_ = Op::Listing;
  ++revision_;
  auto j = std::make_shared<ListJob>();
  j->b = this;
  j->storeId = copy_.storeId();
  ++inFlight_;
  copy_.submit(j);
}

void Backups::listDone(ListJob& j) {
  --inFlight_;
  if (!j.ok) {
    log("ui: restore list failed=%s", j.failed);
    finishOp(false, j.failed);
    return;
  }
  list_ = std::move(j.list);
  newestState_ = list_.empty() ? Newest::None : Newest::Known;
  if (!list_.empty()) {
    newest_ = list_.front();
    newestHash_ = j.newestHash;
  }
  log("ui: restore list snapshots=%u", static_cast<unsigned>(list_.size()));
  op_ = Op::Listed;
  ++revision_;
}

void Backups::scanImport() {
  if (op_ != Op::None && op_ != Op::Done) return;
  outcome_ = Outcome();
  plans_.clear();
  if (!canStart("import")) return;
  op_ = Op::Scanning;
  ++revision_;
  auto j = std::make_shared<ScanJob>();
  j->b = this;
  for (const App& a : apps_) j->appNames.push_back(a.c->name());
  ++inFlight_;
  copy_.submit(j);
}

void Backups::scanDone(ScanJob& j) {
  --inFlight_;
  if (!j.ok) {
    log("ui: import scan failed=%s", j.failed);
    finishOp(false, j.failed);
    return;
  }
  plans_.clear();
  // A card app's folder with files in it is an app from here on.
  for (size_t k = 0; k < j.files.size(); ++k)
    if (!j.files[k].empty()) appFor(j.appNames[k]);
  for (const App& a : apps_) {
    const size_t k = static_cast<size_t>(std::find(j.appNames.begin(), j.appNames.end(), a.c->name()) - j.appNames.begin());
    const std::vector<ScannedFile> files = k < j.files.size() ? std::move(j.files[k]) : std::vector<ScannedFile>();
    plans_.push_back(planImport(*a.c, a.rules, files));
    const ImportPlan& p = plans_.back();
    log("ui: import scan app=%s files=%u changed=%d new=%d skipped=%u ms=%u", p.app.c_str(),
        static_cast<unsigned>(files.size()), p.changed, p.added, static_cast<unsigned>(p.skipped.size()),
        static_cast<unsigned>(j.ms));
    for (const auto& s : p.skipped)
      log("ui: import skipped app=%s file=\"%s\" reason=%s", p.app.c_str(), s.first.c_str(), skipName(s.second));
  }
  op_ = Op::Scanned;
  ++revision_;
}

void Backups::runImport() {
  if (op_ != Op::Scanned) return;
  if (!canStart("import")) return;
  op_ = Op::Importing;
  ++revision_;
  sendSnapshot("import", Next::Import);
}

void Backups::applyImport() {
  auto adopt = std::make_shared<AdoptJob>();
  adopt->b = this;
  for (const ImportPlan& p : plans_) {
    // By name: a card app's collection made since the plans were puts those
    // after it in other places.
    const App* const app = appFor(p.app);
    if (!app) continue;
    Collection& c = *app->c;
    std::vector<Incoming> in;
    CardResolve made;
    for (const ImportItem& it : p.items) {
      in.push_back(it.rec);
      // A category the device does not know is made now, or the record
      // filed Unfiled when there is no room; then the app's form again.
      if (CardForm* f = c.cardForm()) {
        f->resolve(in.back().fields, made);
        if (app->rules.normalise) app->rules.normalise(in.back());
      }
    }
    for (const std::string& m : made.made) outcome_.categoriesMade.push_back(m);
    outcome_.categoriesUnfiled += made.unfiled;
    std::vector<uint32_t> ids;
    const Collection::PutBack r = c.putBack(in, {}, &ids);
    outcome_.changed += r.changed;
    outcome_.added += r.added;
    outcome_.unchanged += r.unchanged;
    outcome_.stored = outcome_.stored && r.stored;
    for (const auto& s : p.skipped) outcome_.skipped.push_back(s);
    for (size_t k = 0; k < p.items.size() && k < ids.size(); ++k) {
      if (ids[k] == 0) continue;
      const int i = c.indexOf(ids[k]);
      if (i < 0) continue;
      AdoptJob::Item item;
      item.app = c.name();
      item.file = p.items[k].file;
      item.id = ids[k];
      item.rev = c.at(i).rev;
      item.text = c.cardTextOf(c.at(i));
      adopt->items.push_back(std::move(item));
    }
    log("ui: import done app=%s changed=%d new=%d unchanged=%d refused=%d skipped=%u stored=%d snapshot=%u",
        c.name().c_str(), r.changed, r.added, r.unchanged, r.refused, static_cast<unsigned>(p.skipped.size()),
        r.stored ? 1 : 0, static_cast<unsigned>(outcome_.snapshot));
  }
  if (adopt->items.empty()) {
    finishOp(true, "none");
    return;
  }
  ++inFlight_;
  copy_.submit(adopt);
}

void Backups::adoptDone(AdoptJob& j) {
  --inFlight_;
  for (const AdoptJob::Item& it : j.items) {
    if (it.renamed) ++outcome_.adopted;
    if (!it.ok) continue;
    for (App& a : apps_)
      if (a.c->name() == it.app) a.c->cardCopied(it.id, it.rev);
  }
  finishOp(true, "none");
}

void Backups::restore(uint32_t number, bool settings) {
  if (op_ != Op::None && op_ != Op::Listed && op_ != Op::Done) return;
  outcome_ = Outcome();
  outcome_.restored = number;
  outcome_.settingsAsked = settings;
  restoring_ = Restoring();
  if (!canStart("restore")) return;
  op_ = Op::Restoring;
  ++revision_;
  auto j = std::make_shared<ReadJob>();
  j->b = this;
  j->storeId = copy_.storeId();
  j->number = number;
  j->settings = settings;
  for (const App& a : apps_) j->appNames.push_back(a.c->name());
  ++inFlight_;
  copy_.submit(j);
}

void Backups::snapshotFirst(const char* reason) {
  if (op_ != Op::None && op_ != Op::Done) return;
  outcome_ = Outcome();
  if (!canStart(reason)) return;
  op_ = Op::Snapshotting;
  ++revision_;
  sendSnapshot(reason, Next::Finish);
}

void Backups::readDone(ReadJob& j) {
  --inFlight_;
  if (!j.ok) {
    log("ui: restore number=%u failed=%s", static_cast<unsigned>(j.number), j.failed);
    finishOp(false, j.failed);
    return;
  }
  restoring_.number = j.number;
  restoring_.settings = j.settings;
  for (auto& [app, bytes] : j.apps) {
    List<CardRecord> recs;
    int damaged = 0;
    if (!parseSnapshotApp(bytes.data(), bytes.size(), recs, damaged) || damaged > 0) {
      // Restoring part of an app would remove the records it lost.
      log("ui: restore number=%u failed=read app=%s damaged=%d", static_cast<unsigned>(j.number), app.c_str(),
          damaged);
      finishOp(false, "read");
      return;
    }
    // Here before the snapshot taken first, which then says it held none.
    appFor(app);
    restoring_.apps.push_back({app, std::move(recs)});
  }
  restoring_.settingsFound = j.settingsFound;
  restoring_.settingsText = std::move(j.settingsText);
  restoring_.categoriesFound = j.categoriesFound;
  restoring_.categoriesText = std::move(j.categoriesText);
  if (!canStart("restore")) return;
  sendSnapshot("restore", Next::Restore);
}

void Backups::applyRestore() {
  applyRestoring(outcome_);
  restoring_ = Restoring();
  finishOp(true, "none");
}

Backups::Outcome Backups::restoreFrom(const std::vector<std::pair<std::string, Text>>& files, uint64_t state,
                                      bool settings) {
  Outcome out;
  outcome_ = Outcome();
  out.settingsAsked = settings;
  auto fail = [&](const char* why) {
    out.failed = why;
    log("ui: restore from=mac failed=%s", why);
    return out;
  };
  if (op_ != Op::None && op_ != Op::Done && op_ != Op::Listed) return fail("busy");
  auto file = [&](const std::string& name) -> const Text* {
    for (const auto& f : files)
      if (f.first == name) return &f.second;
    return nullptr;
  };
  const Text* mt = file(kManifestName);
  Manifest m;
  if (!mt || !parseManifest(reinterpret_cast<const uint8_t*>(mt->data()), mt->size(), m)) return fail("read");
  if (m.format > kSnapshotFormat) return fail("newer");
  if (m.state != state) return fail("state");
  Restoring r;
  r.settings = settings;
  StateHash h;
  for (const Manifest::App& a : m.apps) {
    const Text* t = file(appFile(a.name));
    if (!t) return fail("read");
    List<CardRecord> recs;
    int damaged = 0;
    if (!parseSnapshotApp(reinterpret_cast<const uint8_t*>(t->data()), t->size(), recs, damaged) || damaged > 0 ||
        static_cast<int>(recs.size()) != a.records)
      return fail("read");
    h.app(a.name);
    std::vector<std::pair<uint32_t, uint64_t>> ids;
    for (const CardRecord& c : recs) {
      if (c.hash != c.contentHash) return fail("read");
      ids.push_back({c.id, c.hash});
    }
    std::sort(ids.begin(), ids.end());
    for (const auto& x : ids) h.record(x.first, x.second);
    r.apps.push_back({a.name, std::move(recs)});
  }
  if (m.settings) {
    const Text* t = file(kSettingsName);
    if (!t) return fail("read");
    h.text(*t);
    r.settingsFound = true;
    r.settingsText = std::string(*t);
  }
  if (m.categories) {
    const Text* t = file(kCategoriesName);
    if (!t) return fail("read");
    h.text(*t);
    r.categoriesFound = true;
    r.categoriesText = std::string(*t);
  }
  // Every file is read and the whole hashes to what the Mac offered: only
  // now is anything changed.
  if (h.value() != m.state) return fail("state");
  restoring_ = std::move(r);
  applyRestoring(out);
  restoring_ = Restoring();
  out.ok = true;
  ++revision_;
  return out;
}

void Backups::applyRestoring(Outcome& outcome_) {
  // The categories first, so the records' names find them.
  if (categories_ && restoring_.categoriesFound) {
    int changed = 0;
    std::vector<std::string> held;
    for (const auto& a : restoring_.apps) held.push_back(a.first);
    const bool ok = categories_->applyText(restoring_.categoriesText, changed, &held);
    log("ui: restore number=%u categories=%s changed=%d", static_cast<unsigned>(restoring_.number),
        ok ? "yes" : "not_ours", changed);
  }
  CardResolve made;
  for (auto& [app, recs] : restoring_.apps) {
    App* const a = appFor(app);
    if (!a) continue;
    Collection& c = *a->c;
    std::vector<Incoming> in;
    std::vector<uint32_t> held;
    for (const CardRecord& r : recs) {
      Incoming x;
      x.id = r.id;
      x.v = a->rules.v;
      x.fields = r.fields;
      x.body = r.body;
      if (a->rules.title) x.title = Text(a->rules.title(r.body));
      if (CardForm* f = c.cardForm()) {
        f->fromCard(x.fields);
        f->resolve(x.fields, made);
      }
      if (a->rules.normalise) a->rules.normalise(x);
      in.push_back(std::move(x));
      held.push_back(r.id);
    }
    std::vector<uint32_t> drop;
    for (int i = 0; i < c.count(); ++i)
      if (std::find(held.begin(), held.end(), c.at(i).id) == held.end()) drop.push_back(c.at(i).id);
    const Collection::PutBack r = c.putBack(in, drop);
    outcome_.changed += r.changed;
    outcome_.added += r.added;
    outcome_.removed += r.removed;
    outcome_.unchanged += r.unchanged;
    outcome_.stored = outcome_.stored && r.stored;
    log("ui: restore number=%u app=%s changed=%d added=%d removed=%d unchanged=%d refused=%d stored=%d snapshot=%u",
        static_cast<unsigned>(restoring_.number), app.c_str(), r.changed, r.added, r.removed, r.unchanged, r.refused,
        r.stored ? 1 : 0, static_cast<unsigned>(outcome_.snapshot));
  }
  outcome_.categoriesMade = made.made;
  outcome_.categoriesUnfiled = made.unfiled;
  outcome_.settingsFound = restoring_.settingsFound;
  if (restoring_.settings && restoring_.settingsFound) outcome_.settingsText = restoring_.settingsText;
}

}  // namespace store
