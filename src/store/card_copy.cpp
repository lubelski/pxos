#include "card_copy.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "snapshot.h"

namespace store {

namespace {

std::string folderOf(const std::string& collection) { return std::string(storage::kCardFolder) + "/" + collection; }

bool has(const std::vector<std::string>& names, const std::string& n) {
  return std::find(names.begin(), names.end(), n) != names.end();
}

// A file this store wrote for record `id`: its header, or for a temp file,
// which a cut-off write may have left part written, its first line.
bool ourFile(const std::vector<uint8_t>& bytes, uint32_t id, bool temp) {
  const CardHeader h = parseCardFile(bytes.data(), bytes.size());
  return h.id == id && (h.ours || (temp && h.idLine));
}

bool sameBytes(const std::vector<uint8_t>& a, std::string_view b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

}  // namespace

CardCopy::CardCopy(storage::Card& card, LogFn log) : card_(card), log_(log) {}

void CardCopy::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[220];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

void CardCopy::logf(const char* fmt, ...) const {
  if (!log_) return;
  char buf[220];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

void CardCopy::add(Collection* c, const char* label) { colls_.push_back({c, label, c->changes()}); }

Collection* CardCopy::find(const std::string& name) {
  for (Coll& c : colls_)
    if (c.c->name() == name) return c.c;
  return nullptr;
}

int CardCopy::waiting() const {
  int n = 0;
  for (const Coll& c : colls_) n += c.c->pendingCount();
  return n;
}

// --- The main loop -------------------------------------------------------------

void CardCopy::booted() {
  shown_ = card_.status();
  {
    std::lock_guard<std::mutex> g(m_);
    published_ = shown_;
  }
  mounted_ = shown_.mounted;
  ++cardLooks_;
  needFull_ = mounted_;
  if (mounted_) ++cardsFound_;
}

void CardCopy::woke() {
  if (!ejected_) needCheck_ = checking_ = true;
}

void CardCopy::tested() {
  {
    std::lock_guard<std::mutex> g(cardLock_);
    owner_ = Owner::Unknown;  // the card was checked again: it may be another
  }
  ++cardLooks_;
  {
    std::lock_guard<std::mutex> g(m_);
    published_ = card_.status();
    shown_ = published_;
    // Test card powers the card: an ejected one is in use again.
    paused_ = paused_ && !ejected_;
  }
  ejected_ = false;
  checking_ = false;
  otherDevice_ = false;
  if (shown_.mounted) {
    needFull_ = true;
    ++cardsFound_;
  }
  mounted_ = shown_.mounted;
  ++revision_;
}

void CardCopy::pause() {
  {
    std::lock_guard<std::mutex> g(m_);
    paused_ = true;
  }
  std::lock_guard<std::mutex> g(cardLock_);
  card_.powerDown();
  owner_ = Owner::Unknown;
  publish();
  ++cardLooks_;
  mountedAtPause_ = mounted_;
  mounted_ = false;
  checking_ = !ejected_;
  shown_ = card_.status();
  ++revision_;
}

void CardCopy::resume() {
  if (ejected_) return;  // until Use card
  std::lock_guard<std::mutex> g(m_);
  paused_ = false;
}

void CardCopy::eject() {
  {
    std::lock_guard<std::mutex> g(m_);
    paused_ = true;
  }
  {
    // Waits for the file in hand.
    std::lock_guard<std::mutex> g(cardLock_);
    card_.powerDown();
    owner_ = Owner::Unknown;
    publish();
  }
  // What the worker did up to here, so its card marks are written now.
  applyResults(nullptr);
  int flushed = 0;
  for (Coll& c : colls_) flushed += c.c->flush() ? 1 : 0;
  rounds_.clear();  // what they had not sent waits for Use card
  ejected_ = true;
  ++cardLooks_;
  checking_ = false;
  mounted_ = false;
  mountedAtPause_ = false;
  otherDevice_ = false;
  shown_ = card_.status();
  ++revision_;
  log("ui: card eject waiting=%d flushed=%d", waiting(), flushed);
}

void CardCopy::useCard() {
  ejected_ = false;
  mountedAtPause_ = false;
  {
    std::lock_guard<std::mutex> g(m_);
    paused_ = false;
  }
  needCheck_ = checking_ = true;
  ++revision_;
  log("ui: card use");
}

bool CardCopy::settled() const {
  return inFlight_ == 0 && rounds_.empty() && !needCheck_ && !needFull_ && !retryAll_;
}

bool CardCopy::ready() const {
  std::lock_guard<std::mutex> g(m_);
  return mounted_ && !paused_ && !ejected_ && !otherDevice_;
}

void CardCopy::submit(std::shared_ptr<CardTask> task) {
  CardJob j;
  j.kind = CardJob::Kind::Task;
  j.task = std::move(task);
  submit(std::move(j));
}

void CardCopy::submit(CardJob job) {
  ++inFlight_;
  std::lock_guard<std::mutex> g(m_);
  queue_.push_back(std::move(job));
}

void CardCopy::startRound(Collection& c, bool full) {
  Round r;
  r.c = &c;
  r.full = full;
  for (int i = 0; i < c.count(); ++i)
    if (full || c.at(i).cardPending) r.ids.push_back(c.at(i).id);
  for (const Record& t : c.tombstones())
    if (t.cardPending) r.ids.push_back(t.id);
  if (r.ids.empty() && !full) return;
  rounds_.push_back(std::move(r));
}

bool CardCopy::sendBatch() {
  if (rounds_.empty()) return false;
  Round& r = rounds_.front();
  Collection& c = *r.c;
  CardJob job;
  job.kind = CardJob::Kind::Copy;
  job.collection = c.name();
  job.full = r.full;
  job.first = r.next == 0;
  // Each record as it is now: it may have changed, or been deleted, since
  // the round began.
  while (r.next < r.ids.size() && job.items.size() < kCopyBatch) {
    const uint32_t id = r.ids[r.next++];
    // Only what has reached flash: the card copies the store, never ahead of it.
    if (c.unsaved(id)) continue;
    const int i = c.indexOf(id);
    if (i >= 0) {
      const Record& rec = c.at(i);
      if (r.full || rec.cardPending) job.items.push_back({rec.id, rec.rev, c.cardHash(rec), false, c.cardTextOf(rec)});
      continue;
    }
    for (const Record& t : c.tombstones())
      if (t.id == id && t.cardPending) job.items.push_back({t.id, t.rev, 0, true, Text()});
  }
  job.last = r.next >= r.ids.size();
  if (job.last && r.full) job.known = r.ids;
  if (job.last) rounds_.pop_front();
  submit(std::move(job));
  return true;
}

void CardCopy::applyResults(bool* pausedOut) {
  std::vector<CardResult> results;
  bool paused;
  {
    std::lock_guard<std::mutex> g(m_);
    results.swap(results_);
    if (shown_.mounted != published_.mounted || shown_.present != published_.present ||
        shown_.checked != published_.checked)
      ++revision_;
    shown_ = published_;
    paused = paused_;
  }
  if (pausedOut) *pausedOut = paused;
  for (const CardResult& r : results) {
    switch (r.kind) {
      case CardResult::Kind::Owner:
        if (otherDevice_ != r.otherDevice) ++revision_;
        otherDevice_ = r.otherDevice;
        // Another device's card: the rounds stop; its records wait for a
        // card of this device's.
        if (otherDevice_) rounds_.clear();
        break;
      case CardResult::Kind::Checked:
        ++cardLooks_;
        // A card gone: the rounds being sent stop; what they had not sent
        // waits for the next chance.
        if (!r.mounted) rounds_.clear();
        if (r.mounted != mounted_) {
          ++revision_;
          otherDevice_ = false;  // known again at the next copy
        }
        if (r.mounted && !mounted_) {
          // A card found: everything, unless it is the card that was in
          // before the sleep, which needs only what is waiting.
          if (mountedAtPause_) {
            retryAll_ = true;
          } else {
            needFull_ = true;
            ++cardsFound_;
          }
        }
        mountedAtPause_ = false;
        mounted_ = r.mounted;
        needCheck_ = checking_ = false;
        break;
      case CardResult::Kind::Copied:
        if (Collection* c = find(r.collection)) c->cardCopied(r.id, r.rev);
        break;
      case CardResult::Kind::Removed:
        if (Collection* c = find(r.collection)) c->cardRemoved(r.id, r.rev);
        break;
      case CardResult::Kind::Missing:
        if (Collection* c = find(r.collection)) c->cardMissing(r.id, r.rev);
        break;
      case CardResult::Kind::JobDone:
        --inFlight_;
        if (r.task) r.task->finish();
        break;
      case CardResult::Kind::RoundStopped:
        while (!rounds_.empty() && rounds_.front().c->name() == r.collection) rounds_.pop_front();
        break;
    }
  }
}

void CardCopy::service() {
  bool paused;
  const int waitingBefore = waiting();
  applyResults(&paused);
  if (waiting() != waitingBefore) ++revision_;
  if (paused || inFlight_ > 0) return;
  if (sendBatch()) return;
  if (needCheck_) {
    needCheck_ = false;
    CardJob j;
    j.kind = CardJob::Kind::Check;
    submit(std::move(j));
    return;
  }
  if (!mounted_) {
    // A save while there is no card: check whether one is back.
    bool changed = false;
    for (Coll& c : colls_) {
      if (c.c->changes() == c.planned) continue;
      c.planned = c.c->changes();
      changed = changed || c.c->pendingCount() > 0;
    }
    if (changed) {
      CardJob j;
      j.kind = CardJob::Kind::Check;
      submit(std::move(j));
    }
    return;
  }
  if (otherDevice_) {
    // Another device's card: nothing is copied to it. Its changes wait.
    needFull_ = retryAll_ = false;
    for (Coll& c : colls_) c.planned = c.c->changes();
    return;
  }
  const bool full = needFull_, all = retryAll_;
  needFull_ = retryAll_ = false;
  for (Coll& c : colls_) {
    if (!full && !all && c.c->changes() == c.planned) continue;
    c.planned = c.c->changes();
    startRound(*c.c, full);
  }
  sendBatch();
}

void CardCopy::benchCard(List<CopyItem> items) {
  CardJob j;
  j.kind = CardJob::Kind::Bench;
  j.collection = kBenchCollection;
  j.items = std::move(items);
  submit(std::move(j));
}

// --- The worker ----------------------------------------------------------------

void CardCopy::post(const CardResult& r) {
  std::lock_guard<std::mutex> g(m_);
  results_.push_back(r);
}

void CardCopy::publish() {
  std::lock_guard<std::mutex> g(m_);
  published_ = card_.status();
}

bool CardCopy::paused() {
  std::lock_guard<std::mutex> g(m_);
  return paused_;
}

bool CardCopy::work() {
  CardJob job;
  {
    std::lock_guard<std::mutex> g(m_);
    if (paused_ || queue_.empty()) return false;
    job = std::move(queue_.front());
    queue_.pop_front();
  }
  bool finished = true;
  switch (job.kind) {
    case CardJob::Kind::Check:
      finished = runCheck(job);
      break;
    case CardJob::Kind::Copy:
      // A copy paused partway is put back with what is left: not done.
      finished = runCopy(job);
      break;
    case CardJob::Kind::Bench:
      finished = runBench(job);
      break;
    case CardJob::Kind::Task:
      finished = runTask(job);
      break;
  }
  if (finished) {
    CardResult done;
    done.kind = CardResult::Kind::JobDone;
    done.task = std::move(job.task);
    post(done);
  }
  return true;
}

bool CardCopy::runTask(CardJob& job) {
  if (job.task->run(*this)) return true;
  // Paused partway: again from its start after resume().
  std::lock_guard<std::mutex> g(m_);
  queue_.push_front(std::move(job));
  return false;
}

CardCopy::Owner CardCopy::cardOwner() {
  if (storeId_ == 0) return Owner::Ours;
  if (owner_ == Owner::Ours || owner_ == Owner::Other) return owner_;
  storage::CardDriver& d = card_.driver();
  std::vector<uint8_t> bytes;
  size_t size = 0;
  Owner o;
  bool adopted = false;
  if (d.fileSize(kStoreIdFile, size)) {
    uint32_t id = 0;
    if (size > 1024) {
      o = Owner::Other;  // not ours: ours is a few lines
    } else if (!d.readWhole(kStoreIdFile, bytes, 1024)) {
      o = Owner::Failed;
    } else {
      o = parseStoreIdText(bytes.data(), bytes.size(), id) && id == storeId_ ? Owner::Ours : Owner::Other;
    }
  } else {
    // None: the first use of this card by a store. It becomes this one's.
    const std::string text = storeIdText(storeId_);
    const auto* p = reinterpret_cast<const uint8_t*>(text.data());
    o = d.makeFolder(storage::kCardFolder) && d.writeFile(kStoreIdFile, p, text.size()) &&
                d.readWhole(kStoreIdFile, bytes, 1024) && bytes.size() == text.size() &&
                std::memcmp(bytes.data(), p, text.size()) == 0
            ? Owner::Ours
            : Owner::Unclaimed;
    adopted = o == Owner::Ours;
  }
  if (o == Owner::Failed || o == Owner::Unclaimed) return o;  // looked at again next time
  owner_ = o;
  char id[9];
  formatId(storeId_, id);
  logf("ui: card store id=%s card=%s", id, o == Owner::Ours ? (adopted ? "adopted" : "ours") : "other_device");
  CardResult r;
  r.kind = CardResult::Kind::Owner;
  r.otherDevice = o == Owner::Other;
  post(r);
  return o;
}

// Called holding cardLock_. A pause that came between taking the job and
// taking the lock: the card is powered down for sleep, so the job goes
// back, whole, to wait for resume().
bool CardCopy::putBackIfPaused(CardJob& job) {
  if (!paused()) return false;
  std::lock_guard<std::mutex> g(m_);
  queue_.push_front(std::move(job));
  return true;
}

bool CardCopy::runCheck(CardJob& job) {
  bool mounted;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    if (putBackIfPaused(job)) return false;
    owner_ = Owner::Unknown;
    mounted = card_.check().mounted;
    publish();
  }
  CardResult r;
  r.kind = CardResult::Kind::Checked;
  r.mounted = mounted;
  post(r);
  return true;
}

// Called holding cardLock_.
bool CardCopy::mountedOrCheck() {
  if (card_.status().mounted) return true;
  owner_ = Owner::Unknown;
  const bool m = card_.check().mounted;
  publish();
  CardResult r;
  r.kind = CardResult::Kind::Checked;
  r.mounted = m;
  post(r);
  return m;
}

// Called holding cardLock_, after a failed read or write.
bool CardCopy::ioFailed() {
  owner_ = Owner::Unknown;
  const bool m = card_.check().mounted;
  publish();
  CardResult r;
  r.kind = CardResult::Kind::Checked;
  r.mounted = m;
  post(r);
  return m;
}

// Writes one record's file: the temp, the old file removed, the rename, and
// a read back. Leaves alone a file of that name that is not ours.
bool CardCopy::writeItem(const std::string& folder, const CopyItem& it, bool& verified, bool& foreign,
                         bool* edited) {
  storage::CardDriver& d = card_.driver();
  verified = foreign = false;
  if (edited) *edited = false;
  const std::string txt = folder + "/" + cardName(it.id), tmp = folder + "/" + cardName(it.id, true);
  std::vector<uint8_t> back;
  for (const std::string* p : {&txt, &tmp}) {
    if (!d.readWhole(p->c_str(), back, kCardFileMaxBytes)) continue;  // missing (or unreadable: the write decides)
    if (!ourFile(back, it.id, p == &tmp)) {
      foreign = true;
      return true;
    }
    if (edited && p == &txt) {
      // A person's edit is left for Import, unless it now says just what
      // this revision says.
      const CardHeader h = parseCardFile(back.data(), back.size());
      if (h.contentHash != h.hash && !sameBytes(back, it.text)) {
        *edited = true;
        return true;
      }
    }
  }
  const auto* bytes = reinterpret_cast<const uint8_t*>(it.text.data());
  if (!d.writeFile(tmp.c_str(), bytes, it.text.size())) return false;
  d.removeFile(txt.c_str());  // false when there was none
  if (!d.renameFile(tmp.c_str(), txt.c_str())) return false;
  if (!d.readWhole(txt.c_str(), back, kCardFileMaxBytes)) return false;
  verified = sameBytes(back, it.text);
  return true;
}

bool CardCopy::ensureItem(const std::string& folder, const CopyItem& it, const std::vector<std::string>& names,
                          Tally& t, bool& copied) {
  storage::CardDriver& d = card_.driver();
  copied = false;
  const std::string txtName = cardName(it.id), tmpName = cardName(it.id, true);
  const std::string txt = folder + "/" + txtName, tmp = folder + "/" + tmpName;
  std::vector<uint8_t> bytes;
  bool rewrite = true;
  int* counter = &t.written;
  if (has(names, txtName)) {
    if (!d.readWhole(txt.c_str(), bytes, kCardFileMaxBytes)) return false;
    if (sameBytes(bytes, it.text)) {
      ++t.ok;
      copied = true;
      rewrite = false;
    } else {
      const CardHeader h = parseCardFile(bytes.data(), bytes.size());
      if (!h.ours || h.id != it.id) {
        ++t.foreign;
        return true;
      }
      if (h.contentHash != h.hash) {
        // Changed on a computer since it was written: a person's edit, for
        // Import. Of this revision, the card holds it; of an older one, the
        // record keeps waiting.
        ++t.edited;
        copied = h.rev == it.rev && h.hash == it.hash;
        if (!copied) return true;
        rewrite = false;
      } else {
        counter = &t.replaced;
      }
    }
    // A temp beside a file: left over from a write that did not finish.
    if (has(names, tmpName) && d.readWhole(tmp.c_str(), bytes, kCardFileMaxBytes) && ourFile(bytes, it.id, true) &&
        d.removeFile(tmp.c_str()))
      ++t.removed;
  } else if (has(names, tmpName)) {
    if (!d.readWhole(tmp.c_str(), bytes, kCardFileMaxBytes)) return false;
    if (sameBytes(bytes, it.text)) {
      // Cut off between the delete and the rename: finish it.
      if (!d.renameFile(tmp.c_str(), txt.c_str())) return false;
      if (!d.readWhole(txt.c_str(), bytes, kCardFileMaxBytes)) return false;
      ++t.finished;
      if (sameBytes(bytes, it.text)) {
        ++t.verified;
        copied = true;
      }
      rewrite = false;
    } else {
      if (!ourFile(bytes, it.id, true)) {
        ++t.foreign;
        return true;
      }
      counter = &t.replaced;
    }
  }
  if (!rewrite) return true;
  bool verified, foreign;
  if (!writeItem(folder, it, verified, foreign)) return false;
  if (foreign) {
    ++t.foreign;
    return true;
  }
  ++*counter;
  if (verified) {
    ++t.verified;
    copied = true;
  }
  return true;
}

bool CardCopy::removeItem(const std::string& folder, const CopyItem& it, Tally& t) {
  storage::CardDriver& d = card_.driver();
  std::vector<uint8_t> bytes;
  for (bool temp : {false, true}) {
    const std::string path = folder + "/" + cardName(it.id, temp);
    if (!d.readWhole(path.c_str(), bytes, kCardFileMaxBytes)) continue;  // not there
    if (!ourFile(bytes, it.id, temp)) {
      ++t.foreign;
      continue;
    }
    if (!temp) {
      const CardHeader h = parseCardFile(bytes.data(), bytes.size());
      if (h.contentHash != h.hash) {
        // Changed by a person after the record was deleted here: left, for
        // Import to bring back if they want it.
        ++t.edited;
        continue;
      }
    }
    if (!d.removeFile(path.c_str())) return false;
    ++t.removed;
  }
  return true;
}

bool CardCopy::runCopy(CardJob& job) {
  storage::CardDriver& d = card_.driver();
  const std::string folder = folderOf(job.collection);
  if (job.first || !rtOpen_ || rtCollection_ != job.collection) {
    rt_ = Tally{};
    rtNames_.clear();
    rtCollection_ = job.collection;
    rtFull_ = job.full;
    rtOpen_ = true;
    rt0_ = d.nowMs();
  }
  Tally& t = rt_;
  bool mounted;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    if (putBackIfPaused(job)) return false;
    mounted = mountedOrCheck();
    if (mounted) {
      // Whose card first: nothing of this store goes on another's.
      Owner o = cardOwner();
      if (o == Owner::Failed && ioFailed()) o = cardOwner();
      if (o == Owner::Failed) mounted = false;
      if (o == Owner::Other) {
        log("ui: card copy app=%s skipped=%u reason=other_device", job.collection.c_str(),
            static_cast<unsigned>(job.items.size()));
        rtOpen_ = false;
        if (!job.last) {
          CardResult stop;
          stop.kind = CardResult::Kind::RoundStopped;
          stop.collection = job.collection;
          post(stop);
        }
        return true;
      }
    }
    if (mounted) {
      bool ok = d.makeFolder(storage::kCardFolder) && d.makeFolder(folder.c_str());
      if (ok && job.full && job.first) ok = d.listFolder(folder.c_str(), rtNames_);
      if (!ok)
        mounted = ioFailed() && d.makeFolder(storage::kCardFolder) && d.makeFolder(folder.c_str()) &&
                  (!job.full || !job.first || d.listFolder(folder.c_str(), rtNames_));
    }
  }
  size_t done = 0;
  bool gone = !mounted, refused = false;
  int ioFailures = 0;
  for (; !gone && done < job.items.size(); ++done) {
    if (paused()) break;
    const CopyItem& it = job.items[done];
    std::lock_guard<std::mutex> g(cardLock_);
    const uint32_t i0 = d.nowMs();
    bool ok, copied = false;
    const int editedBefore = t.edited;
    ++t.records;
    if (it.deleted) {
      ok = removeItem(folder, it, t);
      copied = ok;
    } else if (job.full) {
      ok = ensureItem(folder, it, rtNames_, t, copied);
    } else {
      bool verified = false, foreign = false, edited = false;
      ok = writeItem(folder, it, verified, foreign, &edited);
      if (ok && foreign) ++t.foreign;
      if (ok && edited) ++t.edited;
      if (ok && !foreign && !edited) ++t.written;
      if (verified) ++t.verified;
      copied = verified;
      char id[9];
      formatId(it.id, id);
      log("ui: card copy app=%s id=%s rev=%u written=%d verified=%d pending=%d%s ms=%u", job.collection.c_str(), id,
          static_cast<unsigned>(it.rev), ok && !foreign && !edited ? 1 : 0, verified ? 1 : 0, copied ? 0 : 1,
          edited ? " edited=1" : "", static_cast<unsigned>(d.nowMs() - i0));
    }
    if (copied || (job.full && !it.deleted)) {
      // A catch-up that could not put a file right marks its record
      // waiting again.
      CardResult r;
      r.kind = copied ? (it.deleted ? CardResult::Kind::Removed : CardResult::Kind::Copied) : CardResult::Kind::Missing;
      r.collection = job.collection;
      r.id = it.id;
      r.rev = it.rev;
      post(r);
    }
    if (!copied && ok && !it.deleted && t.edited == editedBefore) {
      ++t.failed;  // written but did not read back right, or a file not ours
    }
    if (!ok) {
      // The first failure checks the card; a second in the same job means
      // a card that refuses writes: the rest waits for the next chance.
      ++t.failed;
      if (++ioFailures == 1) {
        gone = !ioFailed();
      } else {
        refused = true;
        ++done;
        break;
      }
    }
  }
  if (!gone && !refused && done < job.items.size()) {
    // Paused: the rest waits for resume(), first in the queue.
    job.items.erase(job.items.begin(), job.items.begin() + static_cast<long>(done));
    job.first = false;
    std::lock_guard<std::mutex> g(m_);
    queue_.push_front(std::move(job));
    return false;
  }
  t.skipped += static_cast<int>(job.items.size() - done);
  if (!job.last && !gone && !refused) return true;
  // The round is over: it ran to its end, or the card is gone or refuses
  // writes (the main loop sends no more of it).
  if (job.full) {
    // Files in the folder the store does not know: left alone.
    for (size_t k = 0; job.last && k < rtNames_.size(); ++k) {
      const std::string& n = rtNames_[k];
      uint32_t id;
      const bool record = n.size() == 12 && (n.compare(8, 4, ".txt") == 0 || n.compare(8, 4, ".tmp") == 0) &&
                          parseId(n.c_str(), 8, id);
      const bool known = record && std::find(job.known.begin(), job.known.end(), id) != job.known.end();
      if (!known) ++t.left;
    }
    log("ui: card catchup app=%s records=%d ok=%d written=%d replaced=%d finished=%d verified=%d removed=%d "
        "edited=%d left=%d foreign=%d failed=%d pending=%d mounted=%d ms=%u",
        job.collection.c_str(), t.records, t.ok, t.written, t.replaced, t.finished, t.verified, t.removed, t.edited,
        t.left, t.foreign, t.failed, t.failed + t.skipped, gone ? 0 : 1, static_cast<unsigned>(d.nowMs() - rt0_));
  } else if ((gone || refused) && t.skipped > 0) {
    log("ui: card copy app=%s skipped=%d reason=%s", job.collection.c_str(), t.skipped, gone ? "no_card" : "refused");
  } else if (t.removed > 0 || t.foreign > 0) {
    log("ui: card copy app=%s removed=%d foreign=%d", job.collection.c_str(), t.removed, t.foreign);
  }
  rtOpen_ = false;
  if (refused && !job.last) {
    // A card that refuses writes: the main loop sends no more of the round.
    CardResult stop;
    stop.kind = CardResult::Kind::RoundStopped;
    stop.collection = job.collection;
    post(stop);
  }
  return true;
}

bool CardCopy::runBench(CardJob& job) {
  storage::CardDriver& d = card_.driver();
  const std::string folder = folderOf(job.collection);
  int written = 0, verified = 0, removed = 0, failed = 0;
  uint32_t writeMs = 0, removeMs = 0, maxWrite = 0;
  bool folderRemoved = false;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    if (putBackIfPaused(job)) return false;
    if (!mountedOrCheck()) {
      log("ui: bench card skipped reason=no_card");
      if (heap_) heap_("bench_end");
      return true;
    }
    d.makeFolder(storage::kCardFolder);
    d.makeFolder(folder.c_str());
  }
  size_t tried = 0;
  for (const CopyItem& it : job.items) {
    // A sleep stops the bench: what it wrote is removed below once awake.
    if (paused()) break;
    ++tried;
    std::lock_guard<std::mutex> g(cardLock_);
    const uint32_t i0 = d.nowMs();
    bool v = false, foreign = false;
    if (writeItem(folder, it, v, foreign) && !foreign) {
      ++written;
    } else {
      ++failed;
    }
    verified += v ? 1 : 0;
    const uint32_t ms = d.nowMs() - i0;
    writeMs += ms;
    maxWrite = std::max(maxWrite, ms);
  }
  const int n = static_cast<int>(job.items.size());
  log("ui: bench card n=%d written=%d verified=%d failed=%d ms=%u per_file_ms=%u max_ms=%u", n, written, verified,
      failed, static_cast<unsigned>(writeMs), static_cast<unsigned>(n ? writeMs / static_cast<uint32_t>(n) : 0),
      static_cast<unsigned>(maxWrite));
  if (tried < job.items.size()) log("ui: bench card stopped reason=sleep tried=%u", static_cast<unsigned>(tried));
  // Every record's file is still held here: the card part's peak.
  if (heap_) heap_("bench_card");
  Tally t;
  for (size_t k = 0; k < tried; ++k) {
    while (paused()) {
      // Removing waits for the wake: the card is off while asleep.
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::lock_guard<std::mutex> g(cardLock_);
    const uint32_t i0 = d.nowMs();
    removeItem(folder, job.items[k], t);
    removeMs += d.nowMs() - i0;
  }
  removed = t.removed;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    folderRemoved = d.removeFolder(folder.c_str());
  }
  log("ui: bench card cleanup removed=%d left=%d folder_removed=%d ms=%u", removed, t.foreign, folderRemoved ? 1 : 0,
      static_cast<unsigned>(removeMs));
  job.items.clear();
  job.items.shrink_to_fit();
  if (heap_) heap_("bench_end");
  return true;
}

}  // namespace store
