// Host stand-in for Arduino-ESP32's LittleFS and its File, limited to the
// calls the firmware makes, with the same signatures. The "partition" is
// partitions.csv's data partition (0xBD4000 bytes) of files kept in memory,
// or in a folder given by the simulator's --flash-dir, so a second run sees
// what the first one wrote, as a restart would. A fresh partition is erased
// flash: the first begin() fails, esp_partition_read() reads all 0xFF, and
// format() makes a filesystem. With the simulator's --flash-unreadable it
// holds bytes that are not a filesystem: begin() fails, the bytes are not
// all 0xFF, and format() ends the run with exit 5, since the firmware must
// never format such a partition.
//
// It models what the firmware relies on, not littlefs itself: a file is
// read through File, and written through sim::flashOpen() and the rest
// (sim_host.h); one written and synced or closed is there whole or not at
// all; a sync or a close that would pass the partition's size fails;
// rename replaces. Block sizes, wear and timing are not modeled. Used bytes
// are the files' sizes plus 8 KB.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fs {

class File {
 public:
  struct Impl;
  File() = default;
  explicit File(std::shared_ptr<Impl> impl) : impl_(std::move(impl)) {}
  explicit operator bool() const { return impl_ != nullptr; }
  size_t read(uint8_t* buf, size_t size);
  size_t size() const;
  bool isDirectory() const;
  const char* name() const;  // the last part of the path, as Arduino-ESP32 3.x gives it
  File openNextFile(const char* mode = "r");
  std::string getNextFileName();  // its path, "" after the last (a String on the device)
  void close();

 private:
  std::shared_ptr<Impl> impl_;
};

class LittleFSFS {
 public:
  bool begin(bool formatOnFail = false, const char* basePath = "/littlefs", uint8_t maxOpenFiles = 10,
             const char* partitionLabel = "spiffs");
  bool format();
  size_t totalBytes();
  size_t usedBytes();
  void end() {}
  File open(const char* path, const char* mode = "r", const bool create = false);
  bool exists(const char* path);
  bool mkdir(const char* path);
  bool remove(const char* path);
  bool rename(const char* pathFrom, const char* pathTo);
};

}  // namespace fs

extern fs::LittleFSFS LittleFS;
using fs::File;
