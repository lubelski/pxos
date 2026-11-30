// Storage probe: the test records and the file-system interface the tests
// run on. Pure C++ with no Arduino or SDK headers, so the host tests in
// test/host/ drive exactly this code.
//
// A record is plain text, as the storage design has it: a few header lines,
// a blank line, then the body.
//
//   v: 1
//   id: r0042
//   rev: 17
//   hash: 1a2b3c4d
//
//   body text ...
//
// `hash` is FNV-1a 32 of the body, so a file cut short or half old and half
// new fails its check. The body is made from (id, rev) alone, so any record
// can be made again from its id and revision.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sprobe {

// Every record fits in this many bytes (header plus body).
constexpr size_t kRecordMax = 2048;
// What a scan reads of each file: enough for the header lines.
constexpr size_t kHeaderReadBytes = 128;

uint32_t fnv1a(const uint8_t* p, size_t n, uint32_t h = 2166136261u);

// The body length for (id, rev): 260 to 1960 bytes, so a whole record is
// about 300 bytes to 2 KB.
size_t bodyLength(const char* id, uint32_t rev);
// Writes the record for (id, rev) into out. Returns its length, or 0 if it
// does not fit in cap or the id is longer than 15 characters.
size_t makeRecord(const char* id, uint32_t rev, uint8_t* out, size_t cap);

struct Header {
  char id[16] = {};
  uint32_t version = 0;
  uint32_t rev = 0;
  uint32_t hash = 0;
  size_t bodyStart = 0;  // offset of the body, after the blank line
};

// Parses the header lines. They must all be within the n bytes given and end
// with the blank line. False when they are not, or a line is malformed.
bool parseHeader(const uint8_t* p, size_t n, Header& h);

enum class Check : uint8_t {
  Valid,
  Empty,      // zero bytes
  BadHeader,  // the header lines are cut short or malformed
  BadHash,    // the header parses but the body does not match its hash
};
const char* checkName(Check c);
// Checks a whole file's bytes.
Check checkRecord(const uint8_t* p, size_t n, Header& h);

// A volume the tests write to: the internal flash's littlefs scratch area or
// the card's FAT. Every path is relative to the probe's own folder on that
// volume ("t100/r0001.txt"); the device side turns it into a full path and
// refuses anything outside that folder.
class Volume {
 public:
  virtual ~Volume() = default;
  virtual const char* name() const = 0;  // "lfs" or "card", in log lines
  // Mounts; never formats. False when it does not mount.
  virtual bool mount() = 0;
  virtual void unmount() = 0;
  virtual bool mounted() const = 0;
  // True when `rel` is a folder afterwards.
  virtual bool makeDir(const char* rel) = 0;
  // Removes an empty folder.
  virtual bool removeDir(const char* rel) = 0;
  // Creates or truncates the file, writes it in one call, syncs and closes it.
  virtual bool writeFile(const char* rel, const uint8_t* data, size_t len) = 0;
  // Reads up to cap bytes from the start of the file. Returns the bytes read,
  // or -1 when it cannot be opened. `size` gets the file's size.
  virtual long readFile(const char* rel, uint8_t* buf, size_t cap, long& size) = 0;
  virtual bool exists(const char* rel) = 0;
  // The names in a folder, without "." and "..". False when it cannot be read.
  virtual bool list(const char* rel, std::vector<std::string>& names) = 0;
  // Renames a file. Where renameReplaces() is false (FAT), it fails when
  // `to` exists.
  virtual bool rename(const char* from, const char* to) = 0;
  virtual bool renameReplaces() const = 0;
  virtual bool removeFile(const char* rel) = 0;
  virtual bool space(uint64_t& used, uint64_t& total) = 0;
  // The last error from the file system: errno for littlefs, a FatFs
  // FRESULT for the card. 0 for none.
  virtual int lastError() const = 0;
};

// What the tests need from the device besides a volume.
class Env {
 public:
  virtual ~Env() = default;
  virtual uint64_t nowUs() = 0;
  virtual void log(const char* line) = 0;
};

// True for a path the probe may hand a Volume: relative (no leading "/"),
// with no "..", and not too long for the device's buffers. The device
// refuses any other path before it reaches the file system.
bool relativePathOk(const char* rel);

// Builds a log line with printf formatting and hands it to env.log().
void logf(Env& env, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

}  // namespace sprobe
