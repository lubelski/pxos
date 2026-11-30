// Host stand-in for the parts of the Arduino core the firmware uses. Time is a
// virtual clock that only moves when the firmware calls delay() or when a
// simulated refresh blocks, so every run of a script is identical.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "sim_host.h"

constexpr int HIGH = 1, LOW = 0, INPUT = 1, OUTPUT = 3, INPUT_PULLUP = 5, INPUT_PULLDOWN = 9;

inline unsigned long millis() { return sim::now(); }
inline void delay(unsigned long ms) { sim::advance(static_cast<uint32_t>(ms)); }
inline void delayMicroseconds(unsigned int) {}
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return HIGH; }
// PSRAM allocation; plain heap on the host.
inline void* ps_malloc(size_t n) { return std::malloc(n); }

// USB CDC console. Each complete line goes to stdout unchanged and into the
// log the script's WAIT steps search. What it reads is the script's SERIAL
// steps' text.
class HostSerial {
 public:
  void begin(unsigned long) {}
  explicit operator bool() const { return true; }
  int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void flush() {}
  // Input typed at the console: the script's SERIAL steps.
  int available();
  int read();
};
extern HostSerial Serial;
