// The record store's files in the data partition's littlefs, and the
// partition as the mount policy sees it: what a shell's firmware glue
// (src/main.cpp for PxOS, src/wx/wx_main.cpp for WxOS) mounts and gives the
// store. Device code: Arduino's LittleFS and ESP-IDF's partitions, or the
// simulator's stand-ins for them.
#pragma once

#include <Arduino.h>
#include <LittleFS.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <vector>

#ifdef ESP_PLATFORM
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include "sim_host.h"  // the simulator's flash
#endif

#include "esp_partition.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#include "../storage/data_mount.h"
#include "flash_files.h"

namespace store {

// The data partition (partitions.csv), mounted for files.
constexpr const char* kFsPartition = "data";
constexpr const char* kFsBase = "/data";
// The record store's folder: one file per app (store/collection.h).
constexpr const char* kStoreDir = "/store";

// The record store's files, under /store in the littlefs partition
// (store/files.h). littlefs commits a file when it is synced or closes:
// after a power cut an append or a temp file is there whole or not at all.
// The writes go past Arduino's File, whose close() has no answer to give
// (store/flash_files.h).
class LittleFsStoreFiles : public store::FlashFiles {
 public:
  bool mounted = false;

  bool available() override { return mounted; }
  bool list(std::vector<std::string>& names) override {
    names.clear();
    if (!mounted) return false;
    File dir = LittleFS.open(kStoreDir, "r");
    if (!dir || !dir.isDirectory()) return false;
    // By name alone: opening each is what is slow on littlefs. No name is
    // the last one's, or readdir()'s failing, which sets errno.
    for (errno = 0;; errno = 0) {
      const auto n = dir.getNextFileName();
      if (n.c_str()[0] == '\0') return errno == 0;
      names.push_back(std::strrchr(n.c_str(), '/') + 1);
    }
  }
  bool read(const std::string& name, std::vector<uint8_t>& out) override {
    if (!mounted) return false;
    File f = LittleFS.open(path(name).c_str(), "r");
    if (!f) return false;
    out.resize(f.size());
    const size_t n = out.empty() ? 0 : f.read(out.data(), out.size());
    f.close();
    return n == out.size();
  }
  bool rename(const std::string& from, const std::string& to) override {
    return mounted && LittleFS.rename(path(from).c_str(), path(to).c_str());
  }
  bool remove(const std::string& name) override { return mounted && LittleFS.remove(path(name).c_str()); }
  bool space(size_t& used, size_t& total) override {
    if (!mounted) return false;
    used = LittleFS.usedBytes();
    total = LittleFS.totalBytes();
    return true;
  }

 protected:
#ifdef ESP_PLATFORM
  // Not LittleFS.exists(), which opens the file: a file that does not open
  // would be one that is not there.
  int lookUp(const std::string& name) override {
    struct stat st;
    if (!mounted) return ENOENT;
    return ::stat((kFsBase + path(name)).c_str(), &st) == 0 ? 0 : errno;
  }
  int openToWrite(const std::string& name, bool append) override {
    if (!mounted) return -1;
    return ::open((kFsBase + path(name)).c_str(), O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0666);
  }
  long write(int file, const uint8_t* data, size_t len) override { return ::write(file, data, len); }
  bool sync(int file) override { return ::fsync(file) == 0; }
  bool close(int file) override { return ::close(file) == 0; }
#else
  int lookUp(const std::string& name) override {
    return mounted && LittleFS.exists(path(name).c_str()) ? 0 : ENOENT;
  }
  int openToWrite(const std::string& name, bool append) override {
    return mounted ? sim::flashOpen(path(name), append) : -1;
  }
  long write(int file, const uint8_t* data, size_t len) override { return sim::flashWrite(file, data, len); }
  bool sync(int file) override { return sim::flashSync(file); }
  bool close(int file) override { return sim::flashClose(file); }
#endif

 private:
  static std::string path(const std::string& name) { return std::string(kStoreDir) + "/" + name; }
};
// The data partition as the mount policy sees it: found through the
// partition table by its label, its raw bytes read with esp_partition, and
// its filesystem through Arduino's LittleFS, which never formats on its own
// here (formatOnFail is false).
class FlashDataPartition : public storage::DataPartition {
 public:
  const esp_partition_t* partition() {
    if (!looked_) {
      part_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, kFsPartition);
      looked_ = true;
    }
    return part_;
  }
  bool found() override { return partition() != nullptr; }
  uint32_t size() override { return partition() ? partition()->size : 0; }
  bool read(uint32_t offset, uint8_t* out, size_t len) override {
    return partition() && esp_partition_read(partition(), offset, out, len) == ESP_OK;
  }
  bool mount() override { return LittleFS.begin(false, kFsBase, 4, kFsPartition); }
  // LittleFS.format() formats the partition the last begin() named.
  bool formatAndMount() override { return LittleFS.format() && LittleFS.begin(false, kFsBase, 4, kFsPartition); }
  uint32_t nowMs() override { return millis(); }

 private:
  bool looked_ = false;
  const esp_partition_t* part_ = nullptr;
};

#ifdef ESP_PLATFORM
// Where the store keeps its records' text and tables (store/memory.h):
// PSRAM, so that what grows with the records leaves internal RAM alone.
// Internal RAM only if PSRAM is full or missing. free() takes a block from
// either. Both glues set it, store::setBulkMemory(store::psramFirst, free),
// before any collection is loaded.
inline void* psramFirst(size_t bytes) {
  void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : malloc(bytes);
}
#endif
}  // namespace store
