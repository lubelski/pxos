#include "data_mount.h"

#include <cstdio>
#include <vector>

namespace storage {

namespace {

// Reads the partition until a byte is not 0xFF. True when it read every
// byte and all were 0xFF. `readOk` is false after a read error.
bool allErased(DataPartition& p, DataMountResult& r, bool& readOk) {
  readOk = true;
  // On the heap, and only for the scan: too much for the firmware's loop
  // task stack, and not worth keeping in RAM for a check made once.
  std::vector<uint8_t> chunk(kBlankScanChunk);
  uint8_t* buf = chunk.data();
  const uint32_t size = p.size();
  for (uint32_t off = 0; off < size;) {
    const size_t n = size - off < kBlankScanChunk ? size - off : kBlankScanChunk;
    if (!p.read(off, buf, n)) {
      readOk = false;
      r.scannedBytes = off;
      return false;
    }
    for (size_t i = 0; i < n; ++i) {
      if (buf[i] != 0xFF) {
        r.firstData = off + static_cast<uint32_t>(i);
        r.scannedBytes = off + static_cast<uint32_t>(n);
        return false;
      }
    }
    off += static_cast<uint32_t>(n);
    r.scannedBytes = off;
  }
  return true;
}

}  // namespace

DataMountResult mountData(DataPartition& p, LogFn log) {
  DataMountResult r;
  char line[160];
  if (!p.found()) {
    r.reason = "no_partition";
  } else if (p.mount()) {
    r.mounted = true;
    r.reason = "none";
    return r;
  } else {
    const uint32_t t0 = p.nowMs();
    bool readOk;
    const bool blank = allErased(p, r, readOk);
    r.scanned = true;
    r.scanMs = p.nowMs() - t0;
    std::snprintf(line, sizeof(line), "ui: storage blank_check blank=%d read_ok=%d scanned=%lu size=%lu first_data=0x%lx ms=%lu",
                  blank ? 1 : 0, readOk ? 1 : 0, static_cast<unsigned long>(r.scannedBytes),
                  static_cast<unsigned long>(p.size()), static_cast<unsigned long>(blank ? 0 : r.firstData),
                  static_cast<unsigned long>(r.scanMs));
    if (log) log(line);
    if (!readOk) {
      r.reason = "read_failed";
    } else if (!blank) {
      r.reason = "not_blank";
    } else if (p.formatAndMount()) {
      r.mounted = r.formatted = true;
      r.reason = "formatted_blank";
      if (log) log("ui: storage formatted reason=blank");
      return r;
    } else {
      r.reason = "format_failed";
    }
  }
  std::snprintf(line, sizeof(line), "ui: storage not_formatted reason=%s", r.reason);
  if (log) log(line);
  return r;
}

}  // namespace storage
