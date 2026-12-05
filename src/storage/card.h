// The microSD card: a careful first look. Pure C++: the steps and the
// rules live here, and a CardDriver does the I/O. On the device the driver
// is the SDMMC slot (sdmmc_card.cpp); in the host tests and the simulator it
// is a model of a card (test/host/fake_card.h).
//
// The card holds the owner's own files, so:
//   - Nothing here formats the card. CardDriver has no call that could: a
//     card that will not mount is reported and left as it is.
//   - Checking the card at boot only reads: sector 0, the first
//     partition's boot sector, the free space, and how many entries the
//     root folder has (a count; no names are logged).
//   - Writing happens only inside kCardFolder: Test card's one file, and
//     the record store's card copy (src/store/card_copy.h). Every path is
//     built from that constant, and the device driver refuses any other
//     path (insideCardFolder). The one exception is the check's move of
//     the folder older builds used, kOldCardFolder, to kCardFolder: a
//     rename of that one folder, nothing else (moveOldFolder in card.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace storage {

constexpr size_t kSectorBytes = 512;
// The project's one folder on the card. Created by the first Test card,
// and left there for the project's later use.
constexpr const char* kCardFolder = "/pxos";
// The folder's name before the project was renamed PxOS (builds until
// 2026-12-01). A card that has it and no kCardFolder has it renamed to
// kCardFolder when it is checked; see Card::check().
constexpr const char* kOldCardFolder = "/x4-pro-organizer";
// Test card writes this file, reads it back, then deletes it.
constexpr const char* kTestFile = "/pxos/card-test.bin";
constexpr uint32_t kTestBytes = 64 * 1024;
// Whole mount attempts, each after a power cycle, as the stock firmware's
// mountSD does (see sdmmc_card.cpp).
constexpr int kMountAttempts = 4;
// The check's time limit. However the card behaves (no card, one that never
// finishes initializing, a slow free-space count), check() returns within
// about this long, so it never holds up boot for more. The driver makes
// each of its calls give up at the limit (CardDriver::setDeadline), and no
// new attempt starts with less than kAttemptMinMs of it left: the power
// cycle alone takes 200 ms.
constexpr uint32_t kCheckLimitMs = 2000;
constexpr uint32_t kAttemptMinMs = 300;

// True for kCardFolder itself and for paths inside it with no "..".
bool insideCardFolder(const char* path);

// What a volume's boot sector says it is. Gpt is a partition table this
// firmware's FAT driver cannot read (it is built without 64-bit sectors);
// None is a card with no partition table or boot sector at all.
enum class FsType : uint8_t { Unknown, None, Fat12, Fat16, Fat32, ExFat, Ntfs, Gpt };
const char* fsTypeName(FsType t);  // "FAT32", "exFAT", "none"
constexpr bool isFat(FsType t) { return t == FsType::Fat12 || t == FsType::Fat16 || t == FsType::Fat32; }

// A boot sector's file system, from its BPB, or Unknown when `s` is not a
// boot sector. FAT12/16/32 are told apart by cluster count, as the FAT
// specification does.
FsType bootSectorType(const uint8_t s[kSectorBytes]);

using LogFn = void (*)(const char* line);

// The I/O a Card needs. Every call is synchronous.
class CardDriver {
 public:
  virtual ~CardDriver() = default;
  // Sets up the SD host and its pins. False when the host does not start.
  virtual bool begin() = 0;
  // Turns the slot's power off and on again before an attempt.
  virtual void powerCycle() = 0;
  // Initializes the card. False when no card answers.
  virtual bool initCard() = 0;
  virtual bool readSector(uint32_t lba, uint8_t out[kSectorBytes]) = 0;
  virtual uint64_t cardBytes() const = 0;
  // Mounts the card's FAT volume and returns its type, or Unknown when it
  // does not mount. Mounting writes nothing to the card.
  virtual FsType mount() = 0;
  virtual bool space(uint64_t& totalBytes, uint64_t& freeBytes) = 0;
  // Entries in the root folder, or -1 when it cannot be read.
  virtual int rootEntries() = 0;
  // True when `path` is a folder afterwards (it was, or it was made).
  virtual bool makeFolder(const char* path) = 0;
  // Creates or replaces the file, writes it, flushes and closes it.
  virtual bool writeFile(const char* path, const uint8_t* data, size_t len) = 0;
  // Reads the whole file. False unless it is exactly `len` bytes.
  virtual bool readFile(const char* path, uint8_t* data, size_t len) = 0;
  virtual bool removeFile(const char* path) = 0;
  // The names (no path) of the files and folders in a folder inside
  // kCardFolder. False when it cannot be read; a folder that is not there
  // reads as empty and false.
  virtual bool listFolder(const char* path, std::vector<std::string>& names) = 0;
  // Reads a whole file of at most `max` bytes. False when it is missing,
  // larger, or does not read.
  virtual bool readWhole(const char* path, std::vector<uint8_t>& out, size_t max) = 0;
  // A file's size, without reading it. False when it is missing or is a
  // folder.
  virtual bool fileSize(const char* path, size_t& bytes) = 0;
  // The first `max` bytes of a file (`max` at most 4096), or all of it
  // when it is shorter. False when it is missing or does not read.
  virtual bool readStart(const char* path, std::vector<uint8_t>& out, size_t max) = 0;
  // `len` bytes of a file from `offset` (the Reader's books, read a piece
  // at a time: book/card_books.h). False when the file is missing, ends
  // before them, or does not read. Inside kCardFolder only.
  virtual bool readAt(const char* path, uint64_t offset, uint8_t* out, size_t len) = 0;
  // Renames a file to a name that is not taken. Both paths inside
  // kCardFolder.
  virtual bool renameFile(const char* from, const char* to) = 0;
  // Removes an empty folder inside kCardFolder, never kCardFolder itself.
  virtual bool removeFolder(const char* path) = 0;
  // Whether a folder named `path` is at the card's root, in `there`. For
  // kCardFolder and kOldCardFolder only. False when the card could not
  // say (a failed read), which is not the same as not there.
  virtual bool rootFolderThere(const char* path, bool& there) = 0;
  // Renames kOldCardFolder to kCardFolder: FatFs rewrites the root
  // folder's entries and moves no file. False when kCardFolder is taken or
  // the rename fails.
  virtual bool renameOldFolder() = 0;
  // Unmounts, releases the host and powers the slot off. Safe to call when
  // nothing is started.
  virtual void end() = 0;
  // The last error code from the SD stack (esp_err_t on the device), 0 for none.
  virtual int lastError() const = 0;
  virtual uint32_t nowMs() const = 0;
  // Until clearDeadline(), every call gives up and fails once nowMs()
  // reaches `atMs`, and none waits past it by more than a few ms. The
  // check sets one; Test card's own reads and writes run without.
  virtual void setDeadline(uint32_t atMs) = 0;
  virtual void clearDeadline() = 0;
};

// What the last check of the card found.
struct CardStatus {
  bool checked = false;  // false until the first check
  bool present = false;  // a card answered
  bool mounted = false;
  // Why it is not mounted, or "none": no_card, read_failed, host_failed,
  // no_filesystem, exfat_unsupported, ntfs_unsupported, gpt_unsupported,
  // unknown_filesystem, mount_failed, folder_move_failed (the card has
  // kOldCardFolder and it could not be renamed: the card is left unused,
  // so nothing makes a new kCardFolder beside it; the next check tries
  // again).
  const char* reason = "not_checked";
  FsType fs = FsType::None;
  uint64_t cardBytes = 0;  // the card's capacity
  uint64_t sizeBytes = 0;  // the mounted volume's size and free space
  uint64_t freeBytes = 0;
  int rootEntries = -1;
  int attempts = 0;  // power cycles used
  int error = 0;     // CardDriver::lastError() when the check ended
  // What the check found of kOldCardFolder: "none" (not there), "moved"
  // (renamed to kCardFolder by this check), "kept" (there beside
  // kCardFolder, and left alone), "failed" (see folder_move_failed).
  const char* oldFolder = "none";
  uint32_t checkMs = 0;
  // Why the check stopped short, or "none": "attempts" when kMountAttempts
  // power cycles did not get sector 0 read, "time" when kCheckLimitMs ran
  // out (whatever was not done by then was given up).
  const char* gaveUp = "none";
};

// What the last Test card found.
struct CardTest {
  bool ran = false;
  bool pass = false;
  // "none"; no_card or not_mounted when the test could not start (no card,
  // or one that does not mount); or the step that failed: folder, write,
  // read, compare, delete.
  const char* reason = "not_run";
  uint32_t bytes = 0;
  uint32_t writeMs = 0;  // create, write, flush and close
  uint32_t readMs = 0;   // open, read and close
  // KB (1024 bytes) per second over the step's time, 0 when it took 0 ms or
  // did not run. A speed means something only when the step succeeded.
  uint32_t writeKBps() const;
  uint32_t readKBps() const;
};

class Card {
 public:
  Card(CardDriver& driver, LogFn log) : d_(driver), log_(log) {}

  // Powers the slot, mounts the card if it can, and logs one "ui: sd" line.
  // Reads only, except on a card that holds kOldCardFolder and no
  // kCardFolder: that folder is renamed kCardFolder (and a "ui: sd folder"
  // line logged). Any earlier mount is ended first. Returns within about
  // kCheckLimitMs.
  const CardStatus& check();
  // Writes kTestBytes to kTestFile, flushes and closes it, reads it back,
  // compares, and deletes it. Checks the card first when it is not
  // mounted (a card put in after boot), and again after a failed write or
  // read (a card taken out). Logs one "ui: sd test" line.
  const CardTest& test();
  // Before the device sleeps: unmounts, releases the host and powers the
  // slot off (CardDriver::end), and logs "ui: sd off". The status goes back
  // to not checked, since the card may change while the device sleeps;
  // the next Test card checks it again.
  void powerDown();

  const CardStatus& status() const { return status_; }
  const CardTest& lastTest() const { return test_; }
  // For the record store's card copy, which reads and writes files
  // through it. Callers share the card through one lock (card_copy.h).
  CardDriver& driver() { return d_; }

 private:
  void log(const char* line) const {
    if (log_) log_(line);
  }
  void moveOldFolder(CardStatus& s);

  CardDriver& d_;
  LogFn log_;
  CardStatus status_;
  CardTest test_;
  uint32_t runs_ = 0;
};

// The boot line, without a newline:
// "ui: sd present=1 mount=ok reason=none fs=FAT32 size_mb=30436 free_mb=30410
//  root_entries=3 mount_ms=262 card_mb=30440 attempts=1 err=0x0 gave_up=none"
// size_mb and free_mb are the mounted volume's (0 when not mounted); MB here
// is 2^20 bytes.
void formatStatusLine(const CardStatus& s, char* out, size_t len);
// "ui: sd test pass=1 reason=none bytes=65536 write_ms=160 read_ms=53
//  write_kbps=400 read_kbps=1207"
void formatTestLine(const CardTest& t, char* out, size_t len);

// Sizes for the screen, in binary units: "29.7 GB", "512 MB", "12 KB".
void formatBytes(uint64_t bytes, char* out, size_t len);
// "400 KB/s", "1.2 MB/s".
void formatSpeed(uint32_t kbps, char* out, size_t len);

}  // namespace storage
