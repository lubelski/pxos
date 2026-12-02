// Preferences > Wi-Fi's view of the radio (docs/wifi.md): what the panel
// asks for (a scan, a join, forgetting the network) and what it shows (the
// networks in range, the radio's work in progress, how the last join went).
// Pure C++. The firmware's net::WifiService (src/net/wifi_service.h) does
// the work on a task of its own; the host tests give the App a fake.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ui {

struct WifiNetwork {
  std::string name;
  int rssi = 0;  // dBm
  bool secured = false;
};

struct WifiState {
  enum class Job : uint8_t { None, Scanning, Joining };
  Job job = Job::None;
  // The last scan's networks, strongest first, each name once. Kept while
  // the next scan runs, so the list stays still until it has news.
  std::vector<WifiNetwork> networks;
  bool scanned = false;  // a scan has finished since the device started
  // The last join: none yet, joined, or failed with a sentence to show.
  enum class Joined : uint8_t { None, Ok, Failed };
  Joined joined = Joined::None;
  std::string joinedName;    // the network that join was for
  int joinedRssi = 0;        // its signal once joined
  std::string failure;       // what went wrong, in a sentence
  std::string joiningName;   // while Joining
  bool scanFailed = false;
  uint32_t revision = 0;     // bumped by every change
};

class Wifi {
 public:
  virtual ~Wifi() = default;
  // Preferences > Wi-Fi's switch: whether the device uses Wi-Fi at all.
  virtual bool enabled() const = 0;
  virtual void setEnabled(bool on) = 0;
  // The network the device joins to sync, "" for none. Its password is
  // never given out.
  virtual std::string network() const = 0;
  // Starts a scan, or a join that, when it works, makes `name` the network
  // remembered (with its password) in place of any other. Each runs in
  // the background; state() follows it. A request while another runs
  // waits its turn.
  virtual void scan() = 0;
  virtual void join(const std::string& name, const std::string& password) = 0;
  // Joins the remembered network again with its saved password.
  virtual void rejoin() = 0;
  // Forgets the remembered network and its password.
  virtual void forget() = 0;
  virtual const WifiState& state() const = 0;
};

// The signal in bars, 1 to 4, and in a word: "weak", "fair", "good",
// "excellent".
int signalBars(int rssi);
const char* signalWord(int rssi);

// What a join that failed says, from the radio's reason and the driver's
// disconnect reason (net::JoinReport): a wrong password, a network not
// found, out of range, or a radio that did not start.
std::string joinFailureText(const char* reason, int disconnectReason);

}  // namespace ui
