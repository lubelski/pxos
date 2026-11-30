// Storage probe: the timing test and the crash test, on any Volume. Pure
// C++; see records.h.
//
// Every log line starts with "sprobe: " and uses key=value.
#pragma once

#include <cstddef>
#include <cstdint>

#include "records.h"

namespace sprobe {

// ---- Timing ------------------------------------------------------------------

// The sizes the timing test runs, in order.
constexpr int kTimingSizes[] = {100, 500, 1000};
constexpr int kTimingSizeCount = 3;

struct TimingSummary {
  bool ran = false;
  bool ok = false;
  int n = 0;
  const char* failedStep = "none";
  uint32_t createMs = 0;   // n files written, each create, write, sync and close
  uint32_t remountMs = 0;  // unmount, then mount (the card's includes its power cycle)
  uint32_t listMs = 0;     // listing the folder, part of the scan
  uint32_t scanMs = 0;     // list, then open each file and read its header lines
  uint32_t readMs = 0;     // open, read whole and check each file
  uint32_t deleteMs = 0;   // remove each file, then the folder
  uint32_t fileUsMedian = 0, fileUsP95 = 0, fileUsMax = 0;  // one file's create
  uint32_t scanUsMedian = 0, scanUsMax = 0;                 // one file's header read
  int headersOk = 0;
  int valid = 0;
  int bad = 0;  // files that failed a header parse or a whole-file check
  uint64_t bytes = 0;
};

// Runs the timing test for n files in the folder "t<n>" on a mounted volume:
// create, remount, cold scan, read all, delete all. Removes what an earlier,
// interrupted run left in that folder first. Logs one "sprobe: timing" line
// per step and a "sprobe: summary" line. `buf` holds kRecordMax bytes.
TimingSummary runTiming(Volume& v, int n, Env& env, uint8_t* buf);

// ---- Crash safety ------------------------------------------------------------

// The crash test saves kCrashRecords records in turn, c0 to c7, each save a
// new revision: save n is record (n mod 8) at rev n. The device records n
// as committed in NVS once both volumes have it, so after a reset the record
// being saved was record (committed + 1) mod 8, and every other record
// should hold its last committed revision.
constexpr int kCrashRecords = 8;
constexpr const char* kCrashDir = "crash";

void crashRecordId(int i, char out[8]);  // "c3"
// The revision record i should hold once save `committed` is done, or 0 if
// it has not been written yet.
uint32_t expectedRev(int i, uint32_t committed);

struct SaveResult {
  bool ok = false;
  const char* failed = "none";  // write, remove, rename
};

// Saves one record the way the store would: write "<dir>/<id>.tmp" and sync
// it, then rename it over "<dir>/<id>.txt". littlefs renames over an existing
// file atomically. FatFs's f_rename fails when the target exists, so there
// the old record is removed first and the temp renamed after: between the
// two, the record is missing and only the temp holds it.
SaveResult saveRecord(Volume& v, const char* dir, const char* id, uint32_t rev, uint8_t* buf);

// What one record's file was found to be after a reset.
enum class RecState : uint8_t {
  Intact,     // not being saved, and holds its last committed revision
  Old,        // the record being saved, still at its previous revision
  New,        // the record being saved, already at the new revision
  Unwritten,  // never saved yet, and absent, as it should be
  Missing,    // should exist and does not
  Torn,       // exists but fails its check (empty, cut header, bad hash, wrong id)
  Stale,      // valid, but older than a revision that was committed
  Future,     // valid, but newer than any save that was started
};
constexpr int kRecStateCount = 8;
const char* recStateName(RecState s);

struct RecordCheck {
  RecState state = RecState::Missing;
  Check check = Check::Valid;  // for Torn: why
  uint32_t foundRev = 0;       // the file's rev, when its header parses
  uint32_t expectRev = 0;      // what it should hold (the old one for the record being saved)
  long size = -1;              // -1: no file
  bool tmp = false;            // a "<id>.tmp" is there
  Check tmpCheck = Check::Valid;
  uint32_t tmpRev = 0;
  bool tmpUsable = false;  // the temp is valid and holds the old or the new revision
};

enum class Verdict : uint8_t {
  NotMounted,
  Ok,           // every record intact, old, new or unwritten (a temp may be left over)
  Recoverable,  // some record missing or torn, but its temp holds a revision that may stand
  Damaged,      // a record lost, stale or impossible, with no usable temp
};
const char* verdictName(Verdict v);

struct CrashCheck {
  Verdict verdict = Verdict::NotMounted;
  uint32_t committed = 0;
  int inFlight = 0;  // the record being saved: (committed + 1) mod kCrashRecords
  RecordCheck recs[kCrashRecords];
  int counts[kRecStateCount] = {};
  int tmpLeft = 0;    // temps found
  int tmpUsable = 0;  // of those, holding the old or the new revision
  int extras = 0;     // other names in the folder
  uint32_t ms = 0;
};

// Reads every record and temp in kCrashDir and classifies them. Reads only.
CrashCheck checkCrash(Volume& v, uint32_t committed, Env& env, uint8_t* buf);
// "sprobe: crash check vol=... verdict=..." plus one "sprobe: crash record"
// line for each record that is not intact or unwritten, or has a temp.
void logCrashCheck(const CrashCheck& c, const char* vol, Env& env);
// Puts every record back to its committed revision (removing never-written
// ones) and removes every temp and extra, so the loop can go on from
// committed + 1. Logs "sprobe: crash repair". Returns false if a step failed.
bool repairCrash(Volume& v, const CrashCheck& c, Env& env, uint8_t* buf);
// Removes kCrashDir and everything in it.
bool clearCrashDir(Volume& v);

}  // namespace sprobe
