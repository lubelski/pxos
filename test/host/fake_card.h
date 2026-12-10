// A model of a microSD card for the host tests and the simulator: a
// storage::CardDriver over sectors and files kept in memory, with its own
// clock, so its results are the same in both. Not a FAT implementation: it
// answers the calls storage::Card makes the way a card in each mode would.
//
// It also keeps count of what must never happen on the owner's card: any
// folder, write or delete asked for outside storage::kCardFolder. The tests
// check that the count stays 0. (Formatting cannot be asked for at all:
// CardDriver has no such call.)
//
// The modes:
//   Fat32      a 32 GB card (29.7 GB in binary units) with an MBR and one
//              FAT32 partition, three entries in its root folder
//   ExFat      the same card formatted exFAT, which the firmware cannot read
//   None       no card: nothing answers
//   ReadFail   a card that answers but whose sector reads fail
//   WriteFail  Fat32, but every file write fails
//   Blank      a card that answers with all-zero sectors: no file system
//   Stall      a card that never finishes initializing: each init waits
//              1.5 s for it, as IDF's power-up poll can, and fails
//   SlowFat    Fat32, but counting the free space takes 5 s, as reading
//              the whole FAT of a large card whose FSINFO is not valid can
//
// Times are made up, not measured: 200 ms per power cycle (the firmware's
// real delays), 20 ms to initialize, and writes at 400 KB/s and reads at
// 1200 KB/s. A deadline (setDeadline) cuts any call that would run past it
// at the deadline, and the call fails, as the device driver's does.
//
// Files and folders behave as FatFs's do where the store relies on it: a
// file is written only into a folder that is there, a folder is made only
// in one that is there, a rename fails when the new name is taken, and a
// folder is removed only when empty. renameOldFolder renames the folder
// older builds used, with everything in it, as FatFs's f_rename does; it
// counts as a write for failWriteAt.
//
// For the record store's tests and the simulator's scenarios:
//   - hostDir: the card's files are also kept in that folder of the host
//     (loadHost() reads them back), so a second simulator run, or a person,
//     sees what the first wrote: x4sim --card-dir.
//   - pullOut() and putBack(): the card taken out (every call fails, as
//     with no card) and put back (it answers again; the next check mounts
//     it): the script's CARD:out and CARD:in.
//   - owner: the owner's own files and folders outside kCardFolder, to be
//     listed (readFolder) and nothing else: no other call finds them.
//   - failReadAt, pullReadAt: that many entries into a folder (from 1) the
//     reading of it fails, or the card is taken out. msPerEntry: each takes
//     this long to read.
//   - failWriteAt: the write, rename or delete with that number (from 1)
//     fails; a failing write leaves the first half of its bytes.
//     pullAtWrite: the card is taken out just before that one.
#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/storage/card_folders.h"

namespace fake_card {

enum class Mode { Fat32, ExFat, None, ReadFail, WriteFail, Blank, Stall, SlowFat };

inline bool parseMode(const std::string& s, Mode& out) {
  static const std::pair<const char*, Mode> kNames[] = {{"fat32", Mode::Fat32},         {"exfat", Mode::ExFat},
                                                        {"none", Mode::None},           {"read-fail", Mode::ReadFail},
                                                        {"write-fail", Mode::WriteFail}, {"blank", Mode::Blank},
                                                        {"stall", Mode::Stall},         {"slow-fat", Mode::SlowFat}};
  for (const auto& [name, mode] : kNames)
    if (s == name) {
      out = mode;
      return true;
    }
  return false;
}

class FakeCard : public storage::CardDriver, public storage::CardFolders {
 public:
  static constexpr uint32_t kCardSectors = 62333952;  // 29.7 GiB, sold as "32 GB"
  static constexpr uint32_t kPartStart = 8192;
  static constexpr uint32_t kPartSectors = kCardSectors - kPartStart;
  static constexpr uint32_t kReserved = 32, kFatSectors = 7608, kSectorsPerCluster = 64;
  static constexpr uint64_t kClusterBytes = uint64_t(kSectorsPerCluster) * storage::kSectorBytes;
  static constexpr uint64_t kOwnerBytes = 1288490189;  // 1.2 GiB of the owner's files

  explicit FakeCard(Mode m = Mode::Fat32) : mode(m) {}

  bool begin() override {
    ++begins;
    started = true;
    clock += 1;
    return true;
  }
  void powerCycle() override {
    ++powerCycles;
    clock += 200;
  }
  bool initCard() override {
    if (mode == Mode::Stall) {
      spend(1500);
      return false;
    }
    return spend(20) && started && mode != Mode::None;
  }
  bool readSector(uint32_t lba, uint8_t out[storage::kSectorBytes]) override {
    if (!spend(1)) return false;
    if (!started || mode == Mode::None || mode == Mode::ReadFail) return false;
    sector(lba, out);
    return true;
  }
  uint64_t cardBytes() const override {
    return mode == Mode::None ? 0 : uint64_t(kCardSectors) * storage::kSectorBytes;
  }
  storage::FsType mount() override {
    if (!spend(15)) return storage::FsType::Unknown;
    if (!started || (mode != Mode::Fat32 && mode != Mode::WriteFail && mode != Mode::SlowFat))
      return storage::FsType::Unknown;
    mounted = true;
    return storage::FsType::Fat32;
  }
  bool space(uint64_t& total, uint64_t& free) override {
    if (!spend(mode == Mode::SlowFat ? 5000 : 30)) return false;
    if (!mounted || mode == Mode::None) return false;
    const uint64_t clusters = (kPartSectors - kReserved - 2 * kFatSectors) / kSectorsPerCluster;
    total = clusters * kClusterBytes;
    uint64_t used = roundUp(kOwnerBytes) + kClusterBytes * folders.size();
    for (const auto& f : files) used += roundUp(f.second.size());
    free = total - used;
    return true;
  }
  int rootEntries() override {
    if (!spend(5)) return -1;
    if (!mounted || mode == Mode::None) return -1;
    int n = 3;  // the owner's
    for (const std::string& f : folders)
      if (f.find('/', 1) == std::string::npos) ++n;
    return n;
  }
  bool makeFolder(const char* path) override {
    clock += 10;
    if (!allowed(path)) return false;
    if (folders.count(path)) return true;
    if (!parentThere(path) || files.count(path)) return false;
    folders.insert(path);
    syncFolder(path);
    return true;
  }
  bool writeFile(const char* path, const uint8_t* data, size_t len) override {
    if (!allowed(path)) return false;
    clock += static_cast<uint32_t>(len * 1000 / (400 * 1024)) + 5;
    if (mode == Mode::WriteFail) return false;
    if (!parentThere(path) || folders.count(path)) return false;
    if (writeFails()) {
      if (mode != Mode::None) {
        files[path].assign(data, data + len / 2);
        sync(path);
      }
      return false;
    }
    files[path].assign(data, data + len);
    sync(path);
    ++fileWrites;
    return true;
  }
  bool readFile(const char* path, uint8_t* data, size_t len) override {
    if (!mounted || mode == Mode::None) return false;
    const auto it = files.find(path);
    if (it == files.end() || it->second.size() != len) return false;
    clock += static_cast<uint32_t>(len * 1000 / (1200 * 1024)) + 2;
    if (len) std::memcpy(data, it->second.data(), len);
    if (corruptReads && len) data[len / 2] ^= 0xFF;
    return true;
  }
  bool removeFile(const char* path) override {
    clock += 10;
    if (!allowed(path)) return false;
    if (writeFails()) return false;
    if (files.erase(path) != 1) return false;
    sync(path);
    return true;
  }
  bool listFolder(const char* path, std::vector<std::string>& names) override {
    names.clear();
    clock += 5;
    if (!storage::insideCardFolder(path) || !mounted || mode == Mode::None || !folders.count(path)) return false;
    const std::string prefix = std::string(path) + "/";
    for (const auto& f : files)
      if (f.first.compare(0, prefix.size(), prefix) == 0 && f.first.find('/', prefix.size()) == std::string::npos)
        names.push_back(f.first.substr(prefix.size()));
    for (const std::string& d : folders)
      if (d.compare(0, prefix.size(), prefix) == 0 && d.find('/', prefix.size()) == std::string::npos)
        names.push_back(d.substr(prefix.size()));
    return true;
  }
  // Every folder on it: the project's, and the owner's. Z to A, so that
  // nothing shows in order that was not put in order.
  storage::FolderRead readFolder(const char* path, storage::FolderEntries& to) override {
    using storage::FolderRead;
    ++folderReads;
    clock += 5;
    if (!mounted || mode == Mode::None) return FolderRead::Failed;
    if (!storage::cardFolderPath(path)) return FolderRead::Missing;
    const std::string at = path, prefix = at == "/" ? at : at + "/";
    std::map<std::string, Owned> here;
    bool there = at == "/";
    const auto look = [&](const std::string& p, const Owned& o) {
      there = there || (p == at && o.folder);
      if (p.size() <= prefix.size() || p.compare(0, prefix.size(), prefix) != 0) return;
      const size_t slash = p.find('/', prefix.size());
      if (slash == std::string::npos) {
        here[p.substr(prefix.size())] = o;
      } else {
        here.emplace(p.substr(prefix.size(), slash - prefix.size()), Owned{true});  // a folder in between
      }
      there = true;
    };
    for (const std::string& d : folders) look(d, {true});
    for (const auto& [p, bytes] : files) look(p, {false, static_cast<uint32_t>(bytes.size())});
    for (const auto& [p, o] : owner) look(p, o);
    if (!there) return FolderRead::Missing;
    int n = 0;
    for (auto e = here.rbegin(); e != here.rend(); ++e) {
      clock += msPerEntry;
      if (++n == pullReadAt) pullOut();
      if (n == failReadAt || mode == Mode::None) return FolderRead::Failed;
      const Owned& o = e->second;
      if (!to.take({e->first.c_str(), o.folder, o.hidden, o.bytes, o.date, o.time})) break;
    }
    return FolderRead::Read;
  }

  bool readWhole(const char* path, std::vector<uint8_t>& out, size_t max) override {
    out.clear();
    if (!storage::insideCardFolder(path) || !mounted || mode == Mode::None) return false;
    const auto it = files.find(path);
    if (it == files.end() || it->second.size() > max) return false;
    clock += static_cast<uint32_t>(it->second.size() * 1000 / (1200 * 1024)) + 2;
    out = it->second;
    if (corruptReads && !out.empty()) out[out.size() / 2] ^= 0xFF;
    return true;
  }
  bool readStart(const char* path, std::vector<uint8_t>& out, size_t max) override {
    out.clear();
    if (!storage::insideCardFolder(path) || !mounted || mode == Mode::None) return false;
    const auto it = files.find(path);
    if (it == files.end()) return false;
    clock += 2;
    out.assign(it->second.begin(), it->second.begin() + static_cast<long>(std::min(max, it->second.size())));
    return true;
  }
  bool readAt(const char* path, uint64_t offset, uint8_t* out, size_t len) override {
    if (!storage::insideCardFolder(path) || !mounted || mode == Mode::None) return false;
    const auto it = files.find(path);
    if (it == files.end() || offset > it->second.size() || len > it->second.size() - offset) return false;
    ++readAtCalls;
    clock += static_cast<uint32_t>(len * 1000 / (1200 * 1024)) + 2;
    std::memcpy(out, it->second.data() + offset, len);
    return true;
  }
  bool fileSize(const char* path, size_t& bytes) override {
    clock += 2;
    if (!storage::insideCardFolder(path) || !mounted || mode == Mode::None) return false;
    const auto it = files.find(path);
    if (it == files.end()) return false;
    bytes = it->second.size();
    return true;
  }
  bool renameFile(const char* from, const char* to) override {
    clock += 10;
    if (!allowed(from) || !allowed(to)) return false;
    if (writeFails()) return false;
    const auto it = files.find(from);
    if (it == files.end() || files.count(to) || folders.count(to)) return false;
    files[to] = std::move(it->second);
    files.erase(from);
    sync(from);
    sync(to);
    return true;
  }
  bool removeFolder(const char* path) override {
    clock += 10;
    if (!allowed(path) || std::strcmp(path, storage::kCardFolder) == 0) return false;
    if (!folders.count(path)) return false;
    const std::string prefix = std::string(path) + "/";
    for (const auto& f : files)
      if (f.first.compare(0, prefix.size(), prefix) == 0) return false;
    for (const std::string& d : folders)
      if (d.compare(0, prefix.size(), prefix) == 0) return false;
    folders.erase(path);
    syncFolder(path);
    return true;
  }

  bool rootFolderThere(const char* path, bool& there) override {
    there = false;
    if (!rootFolder(path) || !mounted || mode == Mode::None) return false;
    there = folders.count(path) > 0;
    return true;
  }
  bool renameOldFolder() override {
    clock += 10;
    const std::string from = storage::kOldCardFolder, to = storage::kCardFolder;
    if (!mounted || mode == Mode::None || !folders.count(from)) return false;
    if (writeFails()) return false;
    if (folders.count(to) || files.count(to)) return false;
    // Every path under the old name, under the new one.
    const auto moved = [&](const std::string& p) {
      return p == from ? to : p.compare(0, from.size() + 1, from + "/") == 0 ? to + p.substr(from.size()) : p;
    };
    std::set<std::string> f2;
    for (const std::string& d : folders) f2.insert(moved(d));
    std::map<std::string, std::vector<uint8_t>> files2;
    for (auto& [p, b] : files) files2[moved(p)] = std::move(b);
    folders = std::move(f2);
    files = std::move(files2);
    if (!hostDir.empty()) {
      namespace fs = std::filesystem;
      fs::rename(fs::path(hostDir) / from.substr(1), fs::path(hostDir) / to.substr(1));
    }
    ++folderRenames;
    return true;
  }

  // The card taken out: nothing answers until putBack().
  void pullOut() {
    if (mode != Mode::None) heldMode = mode;
    mode = Mode::None;
    mounted = started = false;
  }
  // Put back: it answers again, and mounts at the next check.
  void putBack() {
    if (mode == Mode::None) mode = heldMode;
  }
  // Reads hostDir's files and folders as the card's.
  void loadHost() {
    namespace fs = std::filesystem;
    if (hostDir.empty() || !fs::exists(hostDir)) return;
    for (const auto& e : fs::recursive_directory_iterator(hostDir)) {
      const std::string rel = "/" + fs::relative(e.path(), hostDir).generic_string();
      if (e.is_directory()) {
        folders.insert(rel);
      } else {
        std::ifstream in(e.path(), std::ios::binary);
        files[rel] = std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
      }
    }
  }
  void end() override {
    started = mounted = false;
  }
  int lastError() const override {
    return mode == Mode::ReadFail || mode == Mode::Stall || cut ? 0x107 : 0;  // ESP_ERR_TIMEOUT
  }
  uint32_t nowMs() const override { return clock; }
  void setDeadline(uint32_t atMs) override {
    deadline = atMs;
    deadlineSet = true;
    cut = false;
  }
  void clearDeadline() override { deadlineSet = false; }

  Mode mode;
  uint32_t clock = 0;
  bool started = false, mounted = false;
  bool corruptReads = false;  // flip one byte of every read
  bool deadlineSet = false, cut = false;  // cut: a call was given up at the deadline
  uint32_t deadline = 0;
  int begins = 0, powerCycles = 0, fileWrites = 0, folderRenames = 0;
  int outsideCalls = 0;  // folders, writes or deletes asked for outside kCardFolder
  int readAtCalls = 0;   // readAt()s that read
  std::set<std::string> folders;
  std::map<std::string, std::vector<uint8_t>> files;
  struct Owned {
    bool folder = false;
    uint32_t bytes = 0;
    uint16_t date = 0, time = 0;  // FAT's
    bool hidden = false;
  };
  std::map<std::string, Owned> owner;
  int folderReads = 0;
  int failReadAt = 0, pullReadAt = 0;  // 0: none
  uint32_t msPerEntry = 0;
  std::string hostDir;
  int writeOps = 0;      // writes, renames and deletes asked for
  int failWriteAt = 0;   // 0: none
  int pullAtWrite = 0;   // 0: none
  Mode heldMode = Mode::Fat32;  // the mode putBack() gives back

 private:
  // Counts a write, rename or delete; true when it is to fail.
  bool writeFails() {
    ++writeOps;
    if (pullAtWrite && writeOps == pullAtWrite) pullOut();
    return mode == Mode::None || writeOps == failWriteAt;
  }
  bool parentThere(const char* path) const {
    const std::string p = path;
    const size_t slash = p.find_last_of('/');
    return slash == 0 || folders.count(p.substr(0, slash)) > 0;
  }
  void sync(const std::string& path) const {
    namespace fs = std::filesystem;
    if (hostDir.empty()) return;
    const fs::path host = fs::path(hostDir) / path.substr(1);
    const auto it = files.find(path);
    if (it == files.end()) {
      fs::remove(host);
      return;
    }
    fs::create_directories(host.parent_path());
    std::ofstream out(host, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(it->second.data()), static_cast<std::streamsize>(it->second.size()));
  }
  void syncFolder(const std::string& path) const {
    namespace fs = std::filesystem;
    if (hostDir.empty()) return;
    const fs::path host = fs::path(hostDir) / path.substr(1);
    if (folders.count(path)) {
      fs::create_directories(host);
    } else {
      fs::remove(host);
    }
  }

  // Spends `ms` on the clock, or up to the deadline and false when that
  // comes first.
  bool spend(uint32_t ms) {
    if (deadlineSet && clock + ms > deadline) {
      if (clock < deadline) clock = deadline;
      cut = true;
      return false;
    }
    clock += ms;
    return true;
  }

  static uint64_t roundUp(uint64_t n) { return (n + kClusterBytes - 1) / kClusterBytes * kClusterBytes; }

  static bool rootFolder(const char* path) {
    return path && (std::strcmp(path, storage::kCardFolder) == 0 || std::strcmp(path, storage::kOldCardFolder) == 0);
  }
  bool allowed(const char* path) {
    if (!storage::insideCardFolder(path)) {
      ++outsideCalls;
      return false;
    }
    return mounted && mode != Mode::None;
  }

  static void put16(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
  }
  static void put32(uint8_t* p, uint32_t v) {
    put16(p, v & 0xFFFF);
    put16(p + 2, v >> 16);
  }

  void sector(uint32_t lba, uint8_t* s) const {
    std::memset(s, 0, storage::kSectorBytes);
    if (mode == Mode::Blank) return;
    const bool exfat = mode == Mode::ExFat;
    if (lba == 0) {  // MBR: one partition
      uint8_t* e = s + 446;
      e[4] = exfat ? 0x07 : 0x0C;  // exFAT/NTFS, or FAT32 LBA
      put32(e + 8, kPartStart);
      put32(e + 12, kPartSectors);
    } else if (lba == kPartStart) {
      s[0] = 0xEB;
      s[1] = exfat ? 0x76 : 0x58;
      s[2] = 0x90;
      if (exfat) {
        std::memcpy(s + 3, "EXFAT   ", 8);
      } else {
        std::memcpy(s + 3, "MSDOS5.0", 8);
        put16(s + 11, 512);
        s[13] = kSectorsPerCluster;
        put16(s + 14, kReserved);
        s[16] = 2;
        put32(s + 32, kPartSectors);
        put32(s + 36, kFatSectors);
        std::memcpy(s + 82, "FAT32   ", 8);
      }
    } else {
      return;  // other sectors read as zeros
    }
    s[510] = 0x55;
    s[511] = 0xAA;
  }
};

}  // namespace fake_card
