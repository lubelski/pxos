// Host stand-in for the I2C bus. Only the GT911 is on it, and it only answers
// the firmware's boot-time ACK probe.
#pragma once

#include <cstddef>
#include <cstdint>

#include "sim_host.h"

class TwoWire {
 public:
  template <typename... A>
  bool begin(A...) { return true; }
  void setTimeOut(int) {}
  void beginTransmission(uint8_t addr) { addr_ = addr; }
  size_t write(uint8_t) { return 1; }
  uint8_t endTransmission(bool = true) { return addr_ == sim::kGt911Address ? 0 : 2; }  // 2 = NACK on address

 private:
  uint8_t addr_ = 0;
};
inline TwoWire Wire;
