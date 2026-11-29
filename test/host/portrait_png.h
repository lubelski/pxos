// Writes a probe framebuffer as a portrait 1-bit grayscale PNG, reading pixels
// through probe::Canvas so the image is what the device shows upright. Used by
// the host tests and the simulator, so both produce byte-identical files for
// the same framebuffer.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/probe/render.h"

namespace probe_png {

inline uint32_t crc(const uint8_t* p, size_t n) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    ready = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

inline void put32(std::vector<uint8_t>& v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s));
}

inline void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  put32(out, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  out.insert(out.end(), td.begin(), td.end());
  put32(out, crc(td.data(), td.size()));
}

// Stored (uncompressed) deflate blocks: no zlib dependency.
inline bool writePortraitPng(const std::string& path, const probe::Canvas& c) {
  using probe::kPortraitH;
  using probe::kPortraitW;
  std::vector<uint8_t> raw;
  const int rowBytes = kPortraitW / 8;
  for (int y = 0; y < kPortraitH; ++y) {
    raw.push_back(0);  // filter: none
    for (int xb = 0; xb < rowBytes; ++xb) {
      uint8_t b = 0;
      for (int k = 0; k < 8; ++k)
        if (!c.isBlack(xb * 8 + k, y)) b |= static_cast<uint8_t>(0x80 >> k);
      raw.push_back(b);
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  for (size_t off = 0; off < raw.size(); off += 65535) {
    const size_t n = std::min<size_t>(65535, raw.size() - off);
    z.push_back(off + n == raw.size() ? 1 : 0);
    z.push_back(n & 0xFF);
    z.push_back(n >> 8);
    z.push_back(~n & 0xFF);
    z.push_back((~n >> 8) & 0xFF);
    z.insert(z.end(), raw.begin() + off, raw.begin() + off + n);
  }
  put32(z, (b << 16) | a);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  put32(ihdr, kPortraitW);
  put32(ihdr, kPortraitH);
  ihdr.insert(ihdr.end(), {1, 0, 0, 0, 0});  // 1-bit grayscale
  chunk(png, "IHDR", ihdr);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", {});
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  return std::fclose(f) == 0 && ok;
}

}  // namespace probe_png
