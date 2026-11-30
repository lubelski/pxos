#include "card_copy.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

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

bool sameBytes(const std::vector<uint8_t>& a, const std::string& b) {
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
  needFull_ = mounted_;
}

void CardCopy::woke() { needCheck_ = true; }

void CardCopy::tested() {
  {
    std::lock_guard<std::mutex> g(m_);
    published_ = card_.status();
    shown_ = published_;
  }
  if (shown_.mounted) needFull_ = true;
  mounted_ = shown_.mounted;
}

void CardCopy::pause() {
  {
    std::lock_guard<std::mutex> g(m_);
    paused_ = true;
  }
  std::lock_guard<std::mutex> g(cardLock_);
  card_.powerDown();
  publish();
  mountedAtPause_ = mounted_;
  mounted_ = false;
  shown_ = card_.status();
}

void CardCopy::resume() {
  std::lock_guard<std::mutex> g(m_);
  paused_ = false;
}

void CardCopy::submit(CardJob job) {
  ++inFlight_;
  std::lock_guard<std::mutex> g(m_);
  queue_.push_back(std::move(job));
}

CardJob CardCopy::plan(Collection& c, bool full) const {
  CardJob job;
  job.kind = CardJob::Kind::Copy;
  job.collection = c.name();
  job.full = full;
  for (int i = 0; i < c.count(); ++i) {
    const Record& r = c.at(i);
    // Only what has reached flash: the card copies the store, never ahead of it.
    if ((!full && !r.cardPending) || c.unsaved(r.id)) continue;
    job.items.push_back({r.id, r.rev, r.hash, false, cardText(r)});
  }
  for (const Record& t : c.tombstones())
    if (t.cardPending && !c.unsaved(t.id)) job.items.push_back({t.id, t.rev, 0, true, std::string()});
  return job;
}

void CardCopy::service() {
  std::vector<CardResult> results;
  bool paused;
  {
    std::lock_guard<std::mutex> g(m_);
    results.swap(results_);
    shown_ = published_;
    paused = paused_;
  }
  for (const CardResult& r : results) {
    switch (r.kind) {
      case CardResult::Kind::Checked:
        if (r.mounted && !mounted_) {
          // A card found: everything, unless it is the card that was in
          // before the sleep, which needs only what is waiting.
          if (mountedAtPause_) {
            retryAll_ = true;
          } else {
            needFull_ = true;
          }
        }
        mountedAtPause_ = false;
        mounted_ = r.mounted;
        needCheck_ = false;
        break;
      case CardResult::Kind::Copied:
        if (Collection* c = find(r.collection)) c->cardCopied(r.id, r.rev);
        break;
      case CardResult::Kind::Removed:
        if (Collection* c = find(r.collection)) c->cardRemoved(r.id, r.rev);
        break;
      case CardResult::Kind::JobDone:
        --inFlight_;
        break;
    }
  }
  if (paused || inFlight_ > 0) return;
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
  const bool full = needFull_, all = retryAll_;
  needFull_ = retryAll_ = false;
  for (Coll& c : colls_) {
    if (!full && !all && c.c->changes() == c.planned) continue;
    c.planned = c.c->changes();
    CardJob job = plan(*c.c, full);
    if (job.items.empty() && !full) continue;
    submit(std::move(job));
  }
}

void CardCopy::benchCard(std::vector<CopyItem> items) {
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
      runCheck();
      break;
    case CardJob::Kind::Copy:
      // A copy paused partway is put back with what is left: not done.
      finished = runCopy(job);
      break;
    case CardJob::Kind::Bench:
      runBench(job);
      break;
  }
  if (finished) {
    CardResult done;
    done.kind = CardResult::Kind::JobDone;
    post(done);
  }
  return true;
}

void CardCopy::runCheck() {
  bool mounted;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    mounted = card_.check().mounted;
    publish();
  }
  CardResult r;
  r.kind = CardResult::Kind::Checked;
  r.mounted = mounted;
  post(r);
}

// Called holding cardLock_.
bool CardCopy::mountedOrCheck() {
  if (card_.status().mounted) return true;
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
bool CardCopy::writeItem(const std::string& folder, const CopyItem& it, bool& verified, bool& foreign) {
  storage::CardDriver& d = card_.driver();
  verified = foreign = false;
  const std::string txt = folder + "/" + cardName(it.id), tmp = folder + "/" + cardName(it.id, true);
  std::vector<uint8_t> back;
  for (const std::string* p : {&txt, &tmp}) {
    if (!d.readWhole(p->c_str(), back, kCardFileMaxBytes)) continue;  // missing (or unreadable: the write decides)
    if (!ourFile(back, it.id, p == &tmp)) {
      foreign = true;
      return true;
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
      if (h.rev == it.rev && h.hash == it.hash && h.contentHash != h.hash) {
        // This revision, changed on a computer since: a person's edit.
        ++t.edited;
        copied = true;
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
    if (!d.removeFile(path.c_str())) return false;
    ++t.removed;
  }
  return true;
}

bool CardCopy::runCopy(CardJob& job) {
  storage::CardDriver& d = card_.driver();
  const std::string folder = folderOf(job.collection);
  Tally t;
  std::vector<std::string> names;
  uint32_t t0;
  bool mounted;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    t0 = d.nowMs();
    mounted = mountedOrCheck();
    if (mounted) {
      bool ok = d.makeFolder(storage::kCardFolder) && d.makeFolder(folder.c_str());
      if (ok && job.full) ok = d.listFolder(folder.c_str(), names);
      if (!ok) mounted = ioFailed() && d.makeFolder(folder.c_str()) && (!job.full || d.listFolder(folder.c_str(), names));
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
    if (it.deleted) {
      ok = removeItem(folder, it, t);
      copied = ok;
    } else if (job.full) {
      ok = ensureItem(folder, it, names, t, copied);
    } else {
      bool verified = false, foreign = false;
      ok = writeItem(folder, it, verified, foreign);
      if (ok && foreign) ++t.foreign;
      if (ok && !foreign) ++t.written;
      if (verified) ++t.verified;
      copied = verified;
      char id[9];
      formatId(it.id, id);
      log("ui: card copy app=%s id=%s rev=%u written=%d verified=%d pending=%d ms=%u", job.collection.c_str(), id,
          static_cast<unsigned>(it.rev), ok && !foreign ? 1 : 0, verified ? 1 : 0, copied ? 0 : 1,
          static_cast<unsigned>(d.nowMs() - i0));
    }
    if (copied) {
      CardResult r;
      r.kind = it.deleted ? CardResult::Kind::Removed : CardResult::Kind::Copied;
      r.collection = job.collection;
      r.id = it.id;
      r.rev = it.rev;
      post(r);
    } else if (ok && !it.deleted) {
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
    std::lock_guard<std::mutex> g(m_);
    queue_.push_front(std::move(job));
    return false;
  }
  const int skipped = static_cast<int>(job.items.size() - done);
  if (job.full) {
    // Files in the folder the store does not know: left alone.
    for (const std::string& n : names) {
      uint32_t id;
      const bool record = n.size() == 12 && (n.compare(8, 4, ".txt") == 0 || n.compare(8, 4, ".tmp") == 0) &&
                          parseId(n.c_str(), 8, id);
      bool known = false;
      if (record)
        for (const CopyItem& it : job.items) known = known || it.id == id;
      if (!known) ++t.left;
    }
    std::lock_guard<std::mutex> g(cardLock_);
    log("ui: card catchup app=%s records=%u ok=%d written=%d replaced=%d finished=%d verified=%d removed=%d "
        "edited=%d left=%d foreign=%d failed=%d pending=%d mounted=%d ms=%u",
        job.collection.c_str(), static_cast<unsigned>(job.items.size()), t.ok, t.written, t.replaced, t.finished,
        t.verified, t.removed, t.edited, t.left, t.foreign, t.failed, t.failed + skipped, gone ? 0 : 1,
        static_cast<unsigned>(d.nowMs() - t0));
  } else if ((gone || refused) && skipped > 0) {
    log("ui: card copy app=%s skipped=%d reason=%s", job.collection.c_str(), skipped, gone ? "no_card" : "refused");
  } else if (t.removed > 0 || t.foreign > 0) {
    log("ui: card copy app=%s removed=%d foreign=%d", job.collection.c_str(), t.removed, t.foreign);
  }
  return true;
}

void CardCopy::runBench(CardJob& job) {
  storage::CardDriver& d = card_.driver();
  const std::string folder = folderOf(job.collection);
  int written = 0, verified = 0, removed = 0, failed = 0;
  uint32_t writeMs = 0, removeMs = 0, maxWrite = 0;
  bool folderRemoved = false;
  {
    std::lock_guard<std::mutex> g(cardLock_);
    if (!mountedOrCheck()) {
      log("ui: bench card skipped reason=no_card");
      job.items.clear();
      return;
    }
    d.makeFolder(storage::kCardFolder);
    d.makeFolder(folder.c_str());
  }
  for (const CopyItem& it : job.items) {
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
  Tally t;
  for (const CopyItem& it : job.items) {
    std::lock_guard<std::mutex> g(cardLock_);
    const uint32_t i0 = d.nowMs();
    removeItem(folder, it, t);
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
}

}  // namespace store
