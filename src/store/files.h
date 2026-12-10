// The files the store keeps in internal flash: a flat folder of named byte
// strings. Pure C++ interface. On the device it is the folder /store in
// the data partition's littlefs (src/main.cpp); in the host tests and the
// simulator's memory mode it is MemoryFiles below.
//
// What the store relies on, which littlefs gives (and the storage probe saw
// in 40 of 40 resets mid-save): a file written and closed is there whole or
// not at all after a power cut. And a write that says it worked did
// (flash_files.h). One that fails partway with an error (the partition
// full) may leave the part that was written; the store treats such a tail
// as torn and rewrites the file at its next save.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace store {

class Files {
 public:
  virtual ~Files() = default;
  // False when there is no storage to use at all (the data partition did
  // not mount).
  virtual bool available() { return true; }
  virtual bool exists(const std::string& name) = 0;
  // The names of all of them, in no order. False when they cannot all be
  // told: `names` then has those that can.
  virtual bool list(std::vector<std::string>& names) = 0;
  // The whole file. False when it is missing or cannot be read.
  virtual bool read(const std::string& name, std::vector<uint8_t>& out) = 0;
  // Adds `len` bytes to the end of the file, making it when it is missing.
  // True only when they are in flash, as with replace().
  virtual bool append(const std::string& name, const uint8_t* data, size_t len) = 0;
  // Replaces the file whole: writes "<name>.tmp", then renames it over
  // `name`. After a failure `name` is as it was, and a "<name>.tmp" may be
  // left, whole or part written.
  virtual bool replace(const std::string& name, const uint8_t* data, size_t len) = 0;
  // Renames `from` over `to`.
  virtual bool rename(const std::string& from, const std::string& to) = 0;
  virtual bool remove(const std::string& name) = 0;
  // Bytes used and the partition's size, for Preferences > Storage. False
  // when not known.
  virtual bool space(size_t& used, size_t& total) {
    (void)used;
    (void)total;
    return false;
  }
};

// Files in memory, for the host tests and the simulator. Every append,
// write of a temp file and rename is one step, counted in `steps`; with
// `failAt` set, the step with that number (from 1) fails. A failing append
// or temp write keeps the first half of its bytes, as a write that ran out
// of space partway would. `failAll` fails every step, as a full or missing
// flash would.
class MemoryFiles : public Files {
 public:
  bool available() override { return !unavailable; }
  bool exists(const std::string& name) override { return files.count(name) > 0; }
  bool list(std::vector<std::string>& names) override {
    names.clear();
    for (const auto& f : files) names.push_back(f.first);
    return !unavailable;
  }
  bool read(const std::string& name, std::vector<uint8_t>& out) override {
    const auto it = files.find(name);
    if (it == files.end()) return false;
    out = it->second;
    return true;
  }
  bool append(const std::string& name, const uint8_t* data, size_t len) override {
    std::vector<uint8_t>& f = files[name];
    if (fails()) {
      f.insert(f.end(), data, data + len / 2);
      return false;
    }
    f.insert(f.end(), data, data + len);
    ++appends;
    return true;
  }
  bool replace(const std::string& name, const uint8_t* data, size_t len) override {
    std::vector<uint8_t>& tmp = files[name + ".tmp"];
    if (fails()) {
      tmp.assign(data, data + len / 2);
      return false;
    }
    tmp.assign(data, data + len);
    if (!rename(name + ".tmp", name)) return false;
    ++replaces;
    return true;
  }
  bool rename(const std::string& from, const std::string& to) override {
    if (fails()) return false;
    const auto it = files.find(from);
    if (it == files.end()) return false;
    std::vector<uint8_t> bytes = std::move(it->second);
    files.erase(it);
    files[to] = std::move(bytes);
    return true;
  }
  bool remove(const std::string& name) override { return !failAll && files.erase(name) > 0; }
  bool space(size_t& used, size_t& total) override {
    used = 8192;
    for (const auto& f : files) used += f.second.size();
    total = 0xBD4000;
    return true;
  }

  std::map<std::string, std::vector<uint8_t>> files;
  int steps = 0;
  int failAt = 0;  // 0: none
  bool failAll = false;
  bool unavailable = false;
  int appends = 0, replaces = 0;

 private:
  bool fails() {
    ++steps;
    return failAll || steps == failAt;
  }
};

}  // namespace store
