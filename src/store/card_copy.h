// The card copy: every record, as a plain-text file a computer can read, at
// /pxos/<collection>/<id>.txt on the microSD card (record.h has
// the format). Internal flash stays the one authoritative store; nothing on
// the card is read back into it. Pure C++.
//
// Two sides, so that card I/O never holds up typing or a refresh:
//   - The main loop (service()) decides what to copy, from the collections,
//     and applies what was done to them. Only it touches the collections.
//   - A worker (work()) does the card I/O: on the device a FreeRTOS task of
//     its own (card_worker.h), in the simulator and the host tests the main
//     loop, between frames. It gets each record's bytes in the job, so it
//     never reads a collection.
// The card itself (storage::Card and its driver) is used under one lock,
// lock(): the worker holds it for one file at a time; Test card and sleep
// take it on the main loop. The worker never touches the I2C bus the clock
// chip shares with the touch controller: record times are read by the main
// loop when it saves.
//
// What gets copied, and when:
//   - After a save or a delete, while the card is mounted: that record's
//     file is written (or removed).
//   - A save while the card is not mounted: the card is checked in the
//     background, since it may be back.
//   - Boot with a card, a card found by a check that had none before, and
//     Test card: a full catch-up (below).
//   - A wake: the card is checked in the background (the wake itself never
//     waits for it); copies still waiting are then written.
// Writing a file: "<id>.tmp", the old "<id>.txt" removed, the temp renamed
// to "<id>.txt", and the file read back and compared. Until a file reads
// back right its record stays "card copy pending" in the collection. Any
// failed read or write checks the card again; one that is gone fails the
// rest of the job, and its records wait for the next chance.
//
// A full catch-up lists the collection's folder and, for every record:
//   - the file is right: nothing to do;
//   - missing, or of another revision (its rev or hash is not the
//     store's): written again;
//   - missing, with a "<id>.tmp" that is exactly the right bytes (a write
//     cut off between its delete and its rename): the temp is renamed;
//     with a temp of ours that is not right: written again;
//   - its body or fields changed since it was written (its hash no longer
//     matches its content): left alone, as a person's edit for Import to
//     find, and counted as `edited`. If it was of this revision the card
//     counts as holding it; if not, the record keeps waiting;
// and for every deleted record whose file is still there, the file is
// removed, unless a person changed it (left, `edited`). A save's copy never
// writes over an edited file either. Only files that begin with our header and an id the store
// knows are ever written over or removed (record.h, parseCardFile);
// anything else in the folder is left alone and counted as `left`.
//
// Whose card it is: with a store id set (setStoreId), the card's folder
// holds /pxos/store.txt naming this device's store
// (snapshot.h). The first copy to a card without one writes it. A card
// whose store.txt names another store, or is not ours, is another
// device's: nothing is copied to it, and snapshots, Import and Restore
// leave it alone (backups.h), so two devices' records are never mixed.
//
// Eject and Use card (Preferences > Storage): eject() stops the copy after
// the file in hand, writes the card marks to flash, and powers the card
// down; it stays off, through sleep and wake, until useCard() or Test card.
//
// Other card work (snapshots, Import, Restore: backups.h) runs as a
// CardTask, in the same queue as the copy's jobs, so the card has one user
// at a time.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../storage/card.h"
#include "collection.h"
#include "memory.h"

namespace store {

class CardCopy;

// Card work other than the copy, run by the worker in the queue's order.
class CardTask {
 public:
  virtual ~CardTask() = default;
  // On the worker. False when the copy was paused partway (sleep, Eject):
  // the task goes back first in the queue and runs again from its start
  // after resume(), so it must be safe to run twice.
  virtual bool run(CardCopy& copy) = 0;
  // On the main loop, once run() has returned true, before the copy
  // plans its next job.
  virtual void finish() {}
};

// One record's file to write, or a deleted record's file to remove. Its
// bytes, and the jobs' lists, are in bulk memory (memory.h): PSRAM on the
// device, since a bench job holds every record's file at once.
struct CopyItem {
  uint32_t id = 0, rev = 0;
  uint64_t hash = 0;
  bool deleted = false;
  Text text;  // the file's bytes
};

// A Copy job is one batch of a round: a catch-up, or the copies waiting,
// for one collection. Its records' bytes are made when the batch is sent,
// so memory holds one batch's files at a time, not the whole collection's.
struct CardJob {
  enum class Kind : uint8_t { Check, Copy, Bench, Task };
  Kind kind = Kind::Copy;
  std::string collection;
  bool full = false;   // a catch-up
  bool first = false;  // the round's first batch: list the folder
  bool last = false;   // its last: count what is left, log the round
  List<CopyItem> items;
  List<uint32_t> known;  // last batch of a catch-up: every id in the round
  std::shared_ptr<CardTask> task;
};

struct CardResult {
  enum class Kind : uint8_t { Checked, Copied, Removed, Missing, JobDone, RoundStopped, Owner };
  Kind kind = Kind::JobDone;
  std::string collection;
  uint32_t id = 0, rev = 0;
  bool mounted = false;
  bool otherDevice = false;  // Owner: the card is another device's
  std::shared_ptr<CardTask> task;  // JobDone of a task
};

// The largest card file read back: a body's limit plus its header.
constexpr size_t kCardFileMaxBytes = 300 * 1024;
// Records per Copy job.
constexpr size_t kCopyBatch = 24;
// The bench's scratch folder on the card (bench.h).
constexpr const char* kBenchCollection = "bench";

class CardCopy {
 public:
  CardCopy(storage::Card& card, LogFn log);

  // The collections to copy, with the name Preferences > Storage shows.
  void add(Collection* c, const char* label);
  int collections() const { return static_cast<int>(colls_.size()); }
  const Collection& collection(int i) const { return *colls_[static_cast<size_t>(i)].c; }
  const char* label(int i) const { return colls_[static_cast<size_t>(i)].label; }

  // --- The main loop ---
  // After the boot's own check of the card (or none, after a deep-sleep
  // wake: then woke() follows).
  void booted();
  // After a wake: checks the card in the background.
  void woke();
  // After Test card, which the caller ran holding lock().
  void tested();
  // Applies the worker's results to the collections and starts the next
  // job. Call it every loop.
  void service();
  // Before sleep or a restart: waits for the file in hand, keeps the rest
  // for later, and powers the card down (storage::Card::powerDown).
  void pause();
  void resume();
  // Card copies waiting, over every collection.
  int waiting() const;
  // The card as last seen, for Preferences > Storage; updated by service().
  const storage::CardStatus& cardStatus() const { return shown_; }
  // Writes N scratch records to /pxos/bench/, reads each back,
  // then removes them and the folder, and logs the times (bench.h). Calls
  // the heap probe (setHeapProbe) with "bench_card" after the writes and
  // "bench_end" when the bench is over, from the worker.
  void benchCard(List<CopyItem> items);
  void setHeapProbe(HeapFn heap) { heap_ = heap; }
  // Held around every use of the card.
  std::mutex& lock() { return cardLock_; }
  // True while a job is queued or running.
  bool busy() const { return inFlight_ > 0; }
  // Nothing queued, running or planned: the copy has caught up as far as
  // it can.
  bool settled() const;
  // The store id that store.txt names on a card of this device's. 0 (the
  // default): no check, and no store.txt is written.
  void setStoreId(uint32_t id) { storeId_ = id; }
  uint32_t storeId() const { return storeId_; }

  // Eject (main loop): stops after the file in hand, applies what the
  // worker did, writes every collection's card marks to flash (flush), and
  // powers the card down. The card stays off until useCard() or Test card
  // (tested()), whatever sleep and wake do meanwhile.
  void eject();
  // Use card (main loop): checks the card in the background; a card found
  // gets a full catch-up.
  void useCard();
  bool ejected() const { return ejected_; }
  // The card as the main loop last knew it: mounted, and this device's.
  bool mounted() const { return mounted_; }
  bool otherDevice() const { return otherDevice_; }
  // Not known to be in or out: the card is off for a sleep, or a check of
  // it is still to come.
  bool checking() const { return checking_; }
  // Looks at the card in the background: something that should be on it is
  // not.
  void recheck() { woke(); }
  // Mounted, this device's, and not ejected or paused: card work can be
  // sent.
  bool ready() const;
  // Sends a task (main loop). It runs after what is queued already.
  void submit(std::shared_ptr<CardTask> task);
  // Bumped whenever what Preferences > Storage shows of the copy changes.
  uint32_t revision() const { return revision_; }
  // Bumped each time a card is found that gets a full catch-up: at boot,
  // a card put in, Use card, Test card. Not a wake with the same card.
  uint32_t cardsFound() const { return cardsFound_; }
  // Bumped whenever the card may be another, or hold other files than it
  // did: each time it is checked, as after a wake, and each time its power
  // goes, for Eject or a sleep.
  uint32_t cardLooks() const { return cardLooks_; }

  // --- The worker ---
  // Runs the next job, if there is one and the copy is not paused. False
  // when there was nothing to run.
  bool work();

  // --- For tasks, on the worker ---
  storage::CardDriver& driver() { return card_.driver(); }
  // True once pause() or eject() has been asked: a task stops at its next
  // file and returns false.
  bool pausing() { return paused(); }
  // Holding lock(): true when the card is mounted, checking it when not.
  bool mountedOrCheck();
  // Holding lock(), after a failed read or write: checks the card again;
  // true when it is still mounted.
  bool ioFailed();
  // Holding lock(), with the card mounted: whose card it is. The first
  // look at a card that has no store.txt writes ours. Remembered until the
  // card is checked again or powered down. Failed: its store.txt did not
  // read. Unclaimed: it has none, and ours could not be written (a card
  // that refuses writes): no other device's either, so the copy goes on
  // and finds out, but snapshots, Import and Restore do not.
  enum class Owner : uint8_t { Unknown, Ours, Other, Failed, Unclaimed };
  Owner cardOwner();
  void logf(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));

 private:
  struct Coll {
    Collection* c;
    const char* label;
    uint32_t planned;  // changes() when last copied from
  };
  struct Tally {
    int written = 0, verified = 0, ok = 0, finished = 0, replaced = 0, removed = 0, edited = 0, left = 0,
        failed = 0, foreign = 0, records = 0, skipped = 0;
  };
  // A round being sent, one batch at a time (main loop).
  struct Round {
    Collection* c = nullptr;
    bool full = false;
    List<uint32_t> ids;
    size_t next = 0;
  };

  void submit(CardJob job);
  void applyResults(bool* paused);  // the worker's results, on the main loop
  void post(const CardResult& r);
  void publish();  // the card's status, for the main loop; caller holds cardLock_
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));
  Collection* find(const std::string& name);
  void startRound(Collection& c, bool full);
  bool sendBatch();  // the next batch of a round; false when none is left
  void endRound(bool gone);

  // The worker's steps. Each returns false on a card I/O error.
  bool runCheck(CardJob& job);  // false: put back, paused
  bool runCopy(CardJob& job);  // false: paused partway, the rest put back
  bool runBench(CardJob& job);
  bool runTask(CardJob& job);
  bool putBackIfPaused(CardJob& job);
  bool writeItem(const std::string& folder, const CopyItem& it, bool& verified, bool& foreign, bool* edited = nullptr);
  bool ensureItem(const std::string& folder, const CopyItem& it, const std::vector<std::string>& names, Tally& t,
                  bool& copied);
  bool removeItem(const std::string& folder, const CopyItem& it, Tally& t);
  bool paused();

  storage::Card& card_;
  LogFn log_;
  HeapFn heap_ = nullptr;
  std::vector<Coll> colls_;

  // Shared between the main loop and the worker, under m_.
  mutable std::mutex m_;
  std::deque<CardJob> queue_;
  std::vector<CardResult> results_;
  bool paused_ = false;
  storage::CardStatus published_;
  std::mutex cardLock_;
  // Under cardLock_: whose card the mounted one is.
  Owner owner_ = Owner::Unknown;
  uint32_t storeId_ = 0;

  // The worker's own: the round in hand.
  Tally rt_;
  uint32_t rt0_ = 0;
  std::vector<std::string> rtNames_;
  std::string rtCollection_;
  bool rtFull_ = false, rtOpen_ = false;

  // The main loop's own.
  std::deque<Round> rounds_;
  int inFlight_ = 0;
  bool mounted_ = false;
  bool needCheck_ = false;
  bool checking_ = false;
  bool needFull_ = false;
  bool retryAll_ = false;      // write every waiting copy once the card mounts (after a wake)
  bool mountedAtPause_ = false;
  bool ejected_ = false;
  bool otherDevice_ = false;
  uint32_t revision_ = 0;
  uint32_t cardsFound_ = 0;
  uint32_t cardLooks_ = 0;
  storage::CardStatus shown_;
};

}  // namespace store
