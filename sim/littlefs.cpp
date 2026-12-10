// The LittleFS stand-in's state (see sim/include/LittleFS.h), and the data
// partition's raw bytes as esp_partition_read() sees them
// (sim/include/esp_partition.h).

#include <LittleFS.h>
#include <esp_partition.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

#include "sim_host.h"

fs::LittleFSFS LittleFS;

namespace {

namespace stdfs = std::filesystem;

// partitions.csv: data, at 0x410000.
constexpr uint32_t kPartitionOffset = 0x410000;
constexpr size_t kPartitionBytes = 0xBD4000;
constexpr size_t kOverheadBytes = 8192;
constexpr const char* kMarker = ".littlefs-formatted";
// With --flash-unreadable, the first byte that is not 0xFF: past the first
// scan chunk, so the blank check has to read on to find it.
constexpr uint32_t kUnreadableDataAt = 0x180000;

struct Flash {
  bool loaded = false;
  bool formatted = false;
  bool mounted = false;
  bool unreadable = false;  // --flash-unreadable: does not mount, and is not blank
  std::map<std::string, std::vector<uint8_t>> files;  // "/memos/memo-00000001"
  std::set<std::string> dirs;                         // "/memos"
};

Flash& flash() {
  static Flash f;
  return f;
}

// The folder behind the partition, or empty for memory only.
stdfs::path hostDir() { return sim::flashDir(); }

void loadOnce() {
  Flash& f = flash();
  if (f.loaded) return;
  f.loaded = true;
  f.unreadable = sim::flashUnreadable();
  const stdfs::path dir = hostDir();
  if (dir.empty() || !stdfs::exists(dir / kMarker)) return;
  f.formatted = true;
  for (const auto& e : stdfs::recursive_directory_iterator(dir)) {
    const std::string rel = "/" + stdfs::relative(e.path(), dir).generic_string();
    if (e.is_directory()) {
      f.dirs.insert(rel);
    } else if (e.path().filename() != kMarker) {
      std::ifstream in(e.path(), std::ios::binary);
      f.files[rel] = std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
    }
  }
}

void persistFile(const std::string& path) {
  const stdfs::path dir = hostDir();
  if (dir.empty()) return;
  const stdfs::path host = dir / path.substr(1);
  auto it = flash().files.find(path);
  if (it == flash().files.end()) {
    stdfs::remove(host);
    return;
  }
  stdfs::create_directories(host.parent_path());
  std::ofstream out(host, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(it->second.data()), static_cast<std::streamsize>(it->second.size()));
}

size_t used() {
  size_t n = kOverheadBytes;
  for (const auto& f : flash().files) n += f.second.size();
  return n;
}

std::string parentOf(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == 0 ? "/" : path.substr(0, slash);
}

bool dirExists(const std::string& path) { return path == "/" || flash().dirs.count(path) > 0; }

}  // namespace

namespace fs {

struct File::Impl {
  bool directory = false;
  std::vector<uint8_t> data;
  size_t pos = 0;
  std::string shortName;
  std::vector<std::string> children;  // directory listing
  size_t nextChild = 0;
};

size_t File::read(uint8_t* buf, size_t n) {
  if (!impl_ || impl_->directory) return 0;
  const size_t k = std::min(n, impl_->data.size() - impl_->pos);
  std::copy_n(impl_->data.begin() + static_cast<long>(impl_->pos), k, buf);
  impl_->pos += k;
  return k;
}

size_t File::size() const { return impl_ ? impl_->data.size() : 0; }
bool File::isDirectory() const { return impl_ && impl_->directory; }
const char* File::name() const { return impl_ ? impl_->shortName.c_str() : ""; }

File File::openNextFile(const char*) {
  if (!impl_ || !impl_->directory || impl_->nextChild >= impl_->children.size()) return File();
  return LittleFS.open(impl_->children[impl_->nextChild++].c_str(), "r");
}

std::string File::getNextFileName() {
  if (!impl_ || !impl_->directory || impl_->nextChild >= impl_->children.size()) return "";
  return impl_->children[impl_->nextChild++];
}

void File::close() {}

bool LittleFSFS::begin(bool formatOnFail, const char*, uint8_t, const char*) {
  loadOnce();
  if (!flash().formatted && formatOnFail) format();
  flash().mounted = flash().formatted && !flash().unreadable;
  return flash().mounted;
}

bool LittleFSFS::format() {
  loadOnce();
  Flash& f = flash();
  if (f.unreadable) {
    // The firmware must never do this (src/storage/data_mount.h).
    std::fflush(stdout);
    std::fprintf(stderr, "sim: formatted a data partition that was not blank\n");
    std::exit(5);
  }
  f.files.clear();
  f.dirs.clear();
  f.formatted = true;
  const stdfs::path dir = hostDir();
  if (!dir.empty()) {
    stdfs::remove_all(dir);
    stdfs::create_directories(dir);
    std::ofstream(dir / kMarker) << "simulated littlefs partition\n";
  }
  return true;
}

size_t LittleFSFS::totalBytes() { return flash().mounted ? kPartitionBytes : 0; }
size_t LittleFSFS::usedBytes() { return flash().mounted ? used() : 0; }

File LittleFSFS::open(const char* path, const char* mode, const bool) {
  if (!flash().mounted) return File();
  if (std::string(mode) != "r") return File();  // written through sim::flashOpen()
  const std::string p = path;
  auto impl = std::make_shared<File::Impl>();
  impl->shortName = p.substr(p.find_last_of('/') + 1);
  if (dirExists(p)) {
    impl->directory = true;
    const std::string prefix = p == "/" ? "/" : p + "/";
    for (const auto& f : flash().files)
      if (f.first.compare(0, prefix.size(), prefix) == 0 && f.first.find('/', prefix.size()) == std::string::npos)
        impl->children.push_back(f.first);
    return File(impl);
  }
  auto it = flash().files.find(p);
  if (it == flash().files.end()) return File();
  impl->data = it->second;
  return File(impl);
}

bool LittleFSFS::exists(const char* path) {
  return flash().mounted && (dirExists(path) || flash().files.count(path) > 0);
}

bool LittleFSFS::mkdir(const char* path) {
  if (!flash().mounted || !dirExists(parentOf(path))) return false;
  flash().dirs.insert(path);
  const stdfs::path dir = hostDir();
  if (!dir.empty()) stdfs::create_directories(dir / std::string(path).substr(1));
  return true;
}

bool LittleFSFS::remove(const char* path) {
  if (!flash().mounted || flash().files.erase(path) == 0) return false;
  persistFile(path);
  return true;
}

bool LittleFSFS::rename(const char* from, const char* to) {
  if (!flash().mounted) return false;
  auto it = flash().files.find(from);
  if (it == flash().files.end()) return false;
  flash().files[to] = it->second;
  flash().files.erase(from);
  persistFile(from);
  persistFile(to);
  return true;
}

}  // namespace fs

// --- A file being written ----------------------------------------------------

namespace {

struct Writing {
  std::string path;
  std::vector<uint8_t> data;  // the whole file, as it would be
  bool dirty = false;         // written and not in flash yet
  bool failed = false;
};
std::map<int, Writing> writing;

bool commit(Writing& w) {
  if (w.failed) return false;
  if (!w.dirty) return true;
  Flash& f = flash();
  const auto old = f.files.find(w.path);
  const size_t oldSize = old == f.files.end() ? 0 : old->second.size();
  w.failed = used() - oldSize + w.data.size() > kPartitionBytes || (sim::flashFull() && w.data.size() > oldSize);
  if (w.failed) return false;
  f.files[w.path] = w.data;
  persistFile(w.path);
  w.dirty = false;
  return true;
}

}  // namespace

namespace sim {

int flashOpen(const std::string& path, bool append) {
  Flash& f = flash();
  if (!f.mounted || !dirExists(parentOf(path))) return -1;
  // Emptied, or made, at once, as littlefs does it.
  std::vector<uint8_t>& now = f.files[path];
  if (!append) now.clear();
  persistFile(path);
  static int last = 0;
  writing[++last] = Writing{path, now, false, false};
  return last;
}

long flashWrite(int file, const uint8_t* data, size_t len) {
  Writing& w = writing.at(file);
  w.data.insert(w.data.end(), data, data + len);
  w.dirty = true;
  return static_cast<long>(len);
}

bool flashSync(int file) { return commit(writing.at(file)); }

// After a sync that failed, as littlefs: nothing is written, and no error.
bool flashClose(int file) {
  Writing w = writing.at(file);
  writing.erase(file);
  return w.failed || commit(w);
}

}  // namespace sim

// --- The data partition's raw bytes ------------------------------------------

namespace {

esp_partition_t dataPartition() {
  esp_partition_t p = {ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, kPartitionOffset,
                       static_cast<uint32_t>(kPartitionBytes), "data"};
  return p;
}

esp_partition_t app0Partition() {
  esp_partition_t p = {ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x10000, 0x300000, "app0"};
  return p;
}

}  // namespace

const esp_partition_t* esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                const char* label) {
  static const esp_partition_t data = dataPartition(), app0 = app0Partition();
  if (type == data.type && subtype == data.subtype && (!label || std::strcmp(label, data.label) == 0)) return &data;
  if (type == app0.type && subtype == app0.subtype && (!label || std::strcmp(label, app0.label) == 0)) return &app0;
  return nullptr;
}

const esp_partition_t* esp_ota_get_running_partition() { return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr); }

// Erased flash (0xFF) until formatted. A formatted partition starts with
// littlefs's superblock; an unreadable one has bytes from kUnreadableDataAt.
esp_err_t esp_partition_read(const esp_partition_t* partition, size_t srcOffset, void* dst, size_t size) {
  if (!partition || partition->type != ESP_PARTITION_TYPE_DATA || srcOffset + size > partition->size) return ESP_FAIL;
  loadOnce();
  auto* out = static_cast<uint8_t*>(dst);
  std::fill(out, out + size, 0xFF);
  const Flash& f = flash();
  const size_t dataAt = f.unreadable ? kUnreadableDataAt : f.formatted ? 0 : partition->size;
  for (size_t i = 0; i < size; ++i)
    if (srcOffset + i >= dataAt) out[i] = static_cast<uint8_t>(0x5A ^ (srcOffset + i));
  return ESP_OK;
}
