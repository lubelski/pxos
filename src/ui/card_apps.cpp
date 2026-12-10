#include "card_apps.h"

#if X4_UI_CARD_APPS

#include <algorithm>

namespace ui {

bool validCardAppKey(const std::string& key) {
  if (key.empty() || key.size() > 12) return false;
  for (const char c : key)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  return true;
}

std::string cardAppLabel(const std::string& key) {
  std::string out = "SD " + key;
  if (out[3] >= 'a' && out[3] <= 'z') out[3] = static_cast<char>(out[3] - 'a' + 'A');
  return out;
}

std::vector<std::string> CardAppSource::list() {
  std::vector<std::string> keys;
  if (!ready()) return keys;
  std::vector<std::string> names;
  {
    std::lock_guard<std::mutex> g(lock_);
    d_.listFolder(kCardAppsFolder, names);  // a folder that is not there: none
  }
  for (const std::string& n : names)
    if (validCardAppKey(n)) keys.push_back(n);
  std::sort(keys.begin(), keys.end());
  if (keys.size() > static_cast<size_t>(kMaxCardApps)) keys.resize(kMaxCardApps);
  return keys;
}

bool CardAppSource::read(const std::string& key, const char* file, std::string& out) {
  out.clear();
  if (!ready() || !validCardAppKey(key)) return false;
  const std::string path = std::string(kCardAppsFolder) + "/" + key + "/" + file;
  std::vector<uint8_t> bytes;
  std::lock_guard<std::mutex> g(lock_);
  if (!d_.readWhole(path.c_str(), bytes, kMaxCardAppFile)) return false;
  out.assign(bytes.begin(), bytes.end());
  return true;
}

bool CardAppSource::write(const std::string& key, const std::string& file, const std::string& text) {
  if (!ready() || !validCardAppKey(key) || (file != kCardAppSchema && file != kCardAppScript)) return false;
  const std::string folder = std::string(kCardAppsFolder) + "/" + key;
  std::lock_guard<std::mutex> g(lock_);
  return d_.makeFolder(storage::kCardFolder) && d_.makeFolder(kCardAppsFolder) && d_.makeFolder(folder.c_str()) &&
         d_.writeFile((folder + "/" + file).c_str(), reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

bool CardAppSource::remove(const std::string& key) {
  if (!ready() || !validCardAppKey(key)) return false;
  const std::string folder = std::string(kCardAppsFolder) + "/" + key;
  std::lock_guard<std::mutex> g(lock_);
  d_.removeFile((folder + "/" + kCardAppSchema).c_str());
  d_.removeFile((folder + "/" + kCardAppScript).c_str());
  const bool gone = d_.removeFolder(folder.c_str());
  d_.removeFolder(kCardAppsFolder);  // refused while it holds anything
  return gone;
}

}  // namespace ui

#endif  // X4_UI_CARD_APPS
