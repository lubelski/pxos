// Writes panel framebuffers as upright portrait PNGs: the 1-bit frame read
// through probe::Canvas, or the gray planes. Used by the host tests and the
// simulator, so both produce byte-identical files for the same frame.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/probe/render.h"
#include "../../src/ui/orientation.h"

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

// A PNG from raw scanlines (each starting with its filter byte), stored in
// uncompressed deflate blocks: no zlib dependency. `bitDepth` 1 or 8, gray.
inline bool writeGrayPng(const std::string& path, const std::vector<uint8_t>& raw, int w, int h, uint8_t bitDepth) {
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
  put32(ihdr, static_cast<uint32_t>(w));
  put32(ihdr, static_cast<uint32_t>(h));
  ihdr.insert(ihdr.end(), {bitDepth, 0, 0, 0, 0});  // grayscale
  chunk(png, "IHDR", ihdr);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", {});
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  return std::fclose(f) == 0 && ok;
}

// A 1-bit panel framebuffer, read upright through probe::Canvas.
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
  return writeGrayPng(path, raw, kPortraitW, kPortraitH, 1);
}

// FreeInk absolute grayscale planes (native 800x480, (LSB, MSB): black (0,0),
// dark (1,0), light (0,1), white (1,1)), upright as an 8-bit gray PNG with
// the levels at 0, 85, 170 and 255. How the panel's levels actually look is
// not known.
inline bool writeGrayPlanesPng(const std::string& path, const uint8_t* lsb, const uint8_t* msb, int widthBytes) {
  using probe::kPortraitH;
  using probe::kPortraitW;
  static constexpr uint8_t kTone[4] = {0x00, 0x55, 0xAA, 0xFF};
  std::vector<uint8_t> raw;
  for (int y = 0; y < kPortraitH; ++y) {
    raw.push_back(0);
    for (int x = 0; x < kPortraitW; ++x) {
      const probe::Point n = probe::portraitToPanel({x, y});
      const size_t i = static_cast<size_t>(n.y) * widthBytes + n.x / 8;
      const uint8_t bit = static_cast<uint8_t>(0x80u >> (n.x & 7));
      const int l = (lsb[i] & bit) ? 1 : 0, m = (msb[i] & bit) ? 1 : 0;
      raw.push_back(kTone[m * 2 + l]);  // 0 black, 1 dark, 2 light, 3 white
    }
  }
  return writeGrayPng(path, raw, kPortraitW, kPortraitH, 8);
}

// A 1-bit panel framebuffer (native 800x480) as the reader sees the screen
// held as `o`: 480 x 800 upright, byte for byte what writePortraitPng()
// writes, or 800 x 480 turned. The same transform the firmware draws with
// (ui::screenToPanel).
inline bool writeHeldPng(const std::string& path, const uint8_t* frame, int widthBytes, ui::Orientation o) {
  const int w = ui::screenWidth(o), h = ui::screenHeight(o);
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);  // filter: none
    for (int xb = 0; xb < w / 8; ++xb) {
      uint8_t b = 0;
      for (int k = 0; k < 8; ++k) {
        const ui::Point n = ui::screenToPanel(o, xb * 8 + k, y);
        if (frame[static_cast<size_t>(n.y) * widthBytes + n.x / 8] & (0x80u >> (n.x & 7))) b |= static_cast<uint8_t>(0x80 >> k);
      }
      raw.push_back(b);
    }
  }
  return writeGrayPng(path, raw, w, h, 1);
}

// The gray planes the same way: writeGrayPlanesPng() upright, turned as held.
inline bool writeHeldGrayPng(const std::string& path, const uint8_t* lsb, const uint8_t* msb, int widthBytes,
                             ui::Orientation o) {
  static constexpr uint8_t kTone[4] = {0x00, 0x55, 0xAA, 0xFF};
  const int w = ui::screenWidth(o), h = ui::screenHeight(o);
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) {
      const ui::Point n = ui::screenToPanel(o, x, y);
      const size_t i = static_cast<size_t>(n.y) * widthBytes + n.x / 8;
      const uint8_t bit = static_cast<uint8_t>(0x80u >> (n.x & 7));
      const int l = (lsb[i] & bit) ? 1 : 0, m = (msb[i] & bit) ? 1 : 0;
      raw.push_back(kTone[m * 2 + l]);
    }
  }
  return writeGrayPng(path, raw, w, h, 8);
}

}  // namespace probe_png
