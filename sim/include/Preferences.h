// Host stand-in for Arduino-ESP32's Preferences (NVS), limited to the calls
// the firmware makes, with the same signatures. Values live in memory for one
// run, so every simulator run starts from defaults, unless x4sim was given
// --flash-dir and --keep-nvs: then they are kept next to it, in
// FLASH_DIR.nvs, and a later run with the same options (a restart, or a
// wake from deep sleep) starts with them, as the device's NVS would.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "sim_host.h"

class Preferences {
 public:
  bool begin(const char* name, bool readOnly = false) {
    ns_ = name;
    readOnly_ = readOnly;
    return true;
  }
  void end() {}
  size_t getBytesLength(const char* key) {
    auto it = store().find(ns_ + "/" + key);
    return it == store().end() ? 0 : it->second.size();
  }
  size_t getBytes(const char* key, void* buf, size_t maxLen) {
    auto it = store().find(ns_ + "/" + key);
    if (it == store().end() || it->second.size() > maxLen) return 0;
    std::memcpy(buf, it->second.data(), it->second.size());
    return it->second.size();
  }
  bool remove(const char* key) {
    if (readOnly_) return false;
    const bool had = store().erase(ns_ + "/" + key) > 0;
    save();
    return had;
  }
  size_t putBytes(const char* key, const void* value, size_t len) {
    if (readOnly_) return 0;
    const auto* p = static_cast<const uint8_t*>(value);
    store()[ns_ + "/" + key] = std::vector<uint8_t>(p, p + len);
    save();
    return len;
  }

 private:
  // FLASH_DIR.nvs: each entry as its key's length (1 byte), the key, its
  // value's length (2 bytes, little-endian) and the value.
  static std::string file() { return sim::flashDir().empty() || !sim::keepNvs() ? "" : sim::flashDir() + ".nvs"; }
  static std::map<std::string, std::vector<uint8_t>>& store() {
    static std::map<std::string, std::vector<uint8_t>> s;
    static bool loaded = false;
    if (!loaded) {
      loaded = true;
      const std::string path = file();
      if (!path.empty() && std::filesystem::exists(path)) {
        std::ifstream in(path, std::ios::binary);
        const std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), {});
        for (size_t i = 0; i < b.size();) {
          const size_t k = b[i++];
          if (i + k + 2 > b.size()) break;
          const std::string key(b.begin() + static_cast<long>(i), b.begin() + static_cast<long>(i + k));
          i += k;
          const size_t n = b[i] | static_cast<size_t>(b[i + 1]) << 8;
          i += 2;
          if (i + n > b.size()) break;
          s[key] = std::vector<uint8_t>(b.begin() + static_cast<long>(i), b.begin() + static_cast<long>(i + n));
          i += n;
        }
      }
    }
    return s;
  }
  static void save() {
    const std::string path = file();
    if (path.empty()) return;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    for (const auto& [key, value] : store()) {
      out.put(static_cast<char>(key.size()));
      out.write(key.data(), static_cast<std::streamsize>(key.size()));
      out.put(static_cast<char>(value.size() & 0xFF));
      out.put(static_cast<char>(value.size() >> 8));
      out.write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
    }
  }
  std::string ns_;
  bool readOnly_ = false;
};
