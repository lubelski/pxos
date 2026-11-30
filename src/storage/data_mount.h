// Mounting the internal flash's data partition, and the one rule about
// formatting it: never format a partition that has held user data. Pure
// C++: the policy lives here, and a DataPartition does the I/O. On the
// device that is the partition labelled "data" in partitions.csv, through
// esp_partition and Arduino's LittleFS (src/main.cpp); in the host tests a
// model; in the simulator the LittleFS stand-in.
//
// The policy, in order:
//   1. Mount as it is. Mounting never formats.
//   2. If that fails, read the whole partition. Only if every byte is 0xFF
//      (erased flash, as written by the flashing procedure) is it formatted,
//      and the log says so. Nothing has been lost: there was nothing there.
//   3. Otherwise nothing is written. The partition is left as it is, the log
//      says why, and the firmware shows "Storage can't be read. Nothing was
//      erased." Whatever is there (a damaged filesystem, an old image)
//      stays for a person to look at with the flash backup tools.
//
// So a partition that once held a filesystem is never formatted by the
// firmware, even after a failed mount: its bytes are not all 0xFF any more.
#pragma once

#include <cstddef>
#include <cstdint>

namespace storage {

class DataPartition {
 public:
  virtual ~DataPartition() = default;
  // False when the partition table has no such partition.
  virtual bool found() = 0;
  virtual uint32_t size() = 0;
  // Raw bytes, from the partition's start. False on a read error.
  virtual bool read(uint32_t offset, uint8_t* out, size_t len) = 0;
  // Mounts the filesystem as it is. Never formats.
  virtual bool mount() = 0;
  // Makes an empty filesystem and mounts it. The policy calls this only on
  // a partition read back as all 0xFF.
  virtual bool formatAndMount() = 0;
  virtual uint32_t nowMs() = 0;
};

struct DataMountResult {
  bool mounted = false;
  bool formatted = false;  // it was blank, and is now an empty filesystem
  // Why it is not mounted, or how it was: "none" (mounted as it was),
  // "formatted_blank", "no_partition", "not_blank", "read_failed",
  // "format_failed".
  const char* reason = "not_checked";
  bool scanned = false;        // the partition was read to see whether it is blank
  uint32_t scannedBytes = 0;   // how far the scan read (it stops at the first byte that is not 0xFF)
  uint32_t firstData = 0;      // offset of that byte, when not blank
  uint32_t scanMs = 0;
  // Not mounted and not formatted: the partition may hold someone's data,
  // so the firmware tells the person and writes nothing to it.
  bool unreadable() const { return !mounted; }
};

using LogFn = void (*)(const char* line);

// Bytes the blank scan reads at a time.
constexpr size_t kBlankScanChunk = 4096;

// Applies the policy above. Logs "ui: storage blank_check ..." when it had
// to read the partition, and "ui: storage not_formatted ..." when it left a
// partition that did not mount as it was. The caller logs the mount line.
DataMountResult mountData(DataPartition& p, LogFn log);

}  // namespace storage
