// The LittleFS stand-in's state (see sim/include/LittleFS.h).

#include <LittleFS.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

#include "sim_host.h"

fs::LittleFSFS LittleFS;

namespace {

namespace stdfs = std::filesystem;

constexpr size_t kPartitionBytes = 0x14000;
constexpr size_t kOverheadBytes = 8192;
constexpr const char* kMarker = ".littlefs-formatted";

struct Flash {
  bool loaded = false;
  bool formatted = false;
  bool mounted = false;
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
  std::string path;
  bool directory = false;
  bool writing = false;
  std::vector<uint8_t> data;
  size_t pos = 0;
  std::string shortName;
  std::vector<std::string> children;  // directory listing
  size_t nextChild = 0;
  bool open = true;
};

size_t File::read(uint8_t* buf, size_t n) {
  if (!impl_ || impl_->writing || impl_->directory) return 0;
  const size_t k = std::min(n, impl_->data.size() - impl_->pos);
  std::copy_n(impl_->data.begin() + static_cast<long>(impl_->pos), k, buf);
  impl_->pos += k;
  return k;
}

size_t File::write(const uint8_t* buf, size_t n) {
  if (!impl_ || !impl_->writing) return 0;
  // The new file replaces any old one with the same path when it closes.
  auto old = flash().files.find(impl_->path);
  const size_t oldSize = old == flash().files.end() ? 0 : old->second.size();
  if (used() - oldSize + impl_->data.size() + n > kPartitionBytes) return 0;
  impl_->data.insert(impl_->data.end(), buf, buf + n);
  return n;
}

size_t File::size() const { return impl_ ? impl_->data.size() : 0; }
bool File::isDirectory() const { return impl_ && impl_->directory; }
const char* File::name() const { return impl_ ? impl_->shortName.c_str() : ""; }

File File::openNextFile(const char*) {
  if (!impl_ || !impl_->directory || impl_->nextChild >= impl_->children.size()) return File();
  return LittleFS.open(impl_->children[impl_->nextChild++].c_str(), "r");
}

void File::close() {
  if (!impl_ || !impl_->open) return;
  impl_->open = false;
  if (impl_->writing) {
    flash().files[impl_->path] = impl_->data;
    persistFile(impl_->path);
  }
}

bool LittleFSFS::begin(bool formatOnFail, const char*, uint8_t, const char*) {
  loadOnce();
  if (!flash().formatted && formatOnFail) format();
  flash().mounted = flash().formatted;
  return flash().mounted;
}

bool LittleFSFS::format() {
  loadOnce();
  Flash& f = flash();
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
  const std::string p = path;
  auto impl = std::make_shared<File::Impl>();
  impl->path = p;
  impl->shortName = p.substr(p.find_last_of('/') + 1);
  if (std::string(mode) == "w") {
    if (!dirExists(parentOf(p))) return File();
    impl->writing = true;
    return File(impl);
  }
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
