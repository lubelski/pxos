// Host stand-in for Arduino-ESP32's Preferences (NVS), limited to the calls
// the firmware makes, with the same signatures. Values live in memory for one
// run, so every simulator run starts from defaults. Persistence across a
// restart is only on the device.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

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
  size_t putBytes(const char* key, const void* value, size_t len) {
    if (readOnly_) return 0;
    const auto* p = static_cast<const uint8_t*>(value);
    store()[ns_ + "/" + key] = std::vector<uint8_t>(p, p + len);
    return len;
  }

 private:
  static std::map<std::string, std::vector<uint8_t>>& store() {
    static std::map<std::string, std::vector<uint8_t>> s;
    return s;
  }
  std::string ns_;
  bool readOnly_ = false;
};
