#include "wifi.h"

#include <cstring>

namespace ui {

int signalBars(int rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -67) return 3;
  if (rssi >= -78) return 2;
  return 1;
}

const char* signalWord(int rssi) {
  static const char* const kWords[] = {"weak", "fair", "good", "excellent"};
  return kWords[signalBars(rssi) - 1];
}

std::string joinFailureText(const char* reason, int disconnect) {
  // The ESP-IDF's disconnect reasons: 2 auth expired, 15 four-way handshake
  // timeout, 202 auth failed, 204 handshake timeout: a password the network
  // did not take. 201: no access point with that name.
  const bool password = disconnect == 2 || disconnect == 15 || disconnect == 202 || disconnect == 204 ||
                        disconnect == 23 || (reason && std::strcmp(reason, "refused") == 0);
  if (password) return "Wrong password. Choose the network to try again.";
  if (disconnect == 201) return "Not found. It is out of range, or its name is not right.";
  if (reason && std::strcmp(reason, "radio") == 0) return "The radio did not start. Try again.";
  if (reason && std::strcmp(reason, "no_credentials") == 0) return "Choose a network first.";
  return "Out of range: the network did not answer in time.";
}

}  // namespace ui
