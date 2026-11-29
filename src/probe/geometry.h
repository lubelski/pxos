// Portrait touch probe: coordinate frames, touch mapping, targets, and the tap
// session. Pure C++ with no Arduino or SDK headers, so the host tests in
// test/host/ compile exactly this file.
//
// Three frames:
//   raw       what the GT911 reports, before any mounting correction
//   panel     the display's native 800x480 framebuffer frame
//   portrait  480x800, x right and y down with the device held upright
#pragma once

#include <cstdint>

namespace probe {

constexpr int kPanelW = 800;
constexpr int kPanelH = 480;
constexpr int kPortraitW = kPanelH;
constexpr int kPortraitH = kPanelW;

struct Point {
  int x;
  int y;
};

struct Rect {
  int x, y, w, h;
  bool contains(Point p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
  Rect grown(int by) const { return {x - by, y - by, w + 2 * by, h + 2 * by}; }
  Point center() const { return {x + w / 2, y + h / 2}; }
};

// Portrait <-> panel. Same formulas as CrossPoint's GfxRenderer Portrait
// orientation (rotateCoordinates and tapToLogical): panel (0,0) is the
// portrait top-right corner, which is where the hello-world marker showed.
constexpr Point portraitToPanel(Point p) { return {p.y, kPanelH - 1 - p.x}; }
constexpr Point panelToPortrait(Point n) { return {kPanelH - 1 - n.y, n.x}; }

// Raw -> panel mounting correction, field for field the same as the FreeInk
// TouchConfig: swap first, then map each axis over its post-swap range, then
// flip. Ranges are inclusive and describe the post-swap (panel) axes.
struct TouchMapping {
  bool swapXY;
  bool flipX;
  bool flipY;
  uint16_t rawMinX, rawMaxX, rawMinY, rawMaxY;
  bool operator==(const TouchMapping& o) const {
    return swapXY == o.swapXY && flipX == o.flipX && flipY == o.flipY && rawMinX == o.rawMinX &&
           rawMaxX == o.rawMaxX && rawMinY == o.rawMinY && rawMaxY == o.rawMaxY;
  }
};

// The X4 Pro profile at FreeInk de19f15 (BoardConfig.h, XTEINK_X4_PRO.touch).
// The firmware reads the live profile; this copy is for tests and for a boot
// log line that says whether the live profile still matches it.
constexpr TouchMapping kSdkX4Pro = {true, false, true, 0, 799, 0, 479};

// InputManager::mapTouchAxis, widened so it cannot overflow.
constexpr uint16_t mapAxis(uint32_t raw, uint16_t rawMin, uint16_t rawMax, uint16_t outMax) {
  if (raw <= rawMin) return 0;
  if (raw >= rawMax) return outMax;
  return static_cast<uint16_t>((raw - rawMin) * outMax / (rawMax - rawMin));
}

// InputManager::pollGt911's per-contact transform.
constexpr Point rawToPanel(Point raw, const TouchMapping& m) {
  const uint32_t rx = raw.x < 0 ? 0u : static_cast<uint32_t>(raw.x);
  const uint32_t ry = raw.y < 0 ? 0u : static_cast<uint32_t>(raw.y);
  const uint32_t sx = m.swapXY ? ry : rx;
  const uint32_t sy = m.swapXY ? rx : ry;
  const uint16_t outX = static_cast<uint16_t>(m.rawMaxX - m.rawMinX);
  const uint16_t outY = static_cast<uint16_t>(m.rawMaxY - m.rawMinY);
  int x = mapAxis(sx, m.rawMinX, m.rawMaxX, outX);
  int y = mapAxis(sy, m.rawMinY, m.rawMaxY, outY);
  if (m.flipX) x = outX - x;
  if (m.flipY) y = outY - y;
  return {x, y};
}

constexpr Point rawToPortrait(Point raw, const TouchMapping& m) { return panelToPortrait(rawToPanel(raw, m)); }

// A profile that makes InputManager hand back raw controller coordinates:
// no swap, no flip, and a 0..65535 range, which mapAxis passes through
// unchanged. The firmware installs it so it can log raw values and apply the
// real mapping itself.
constexpr TouchMapping kIdentity = {false, false, false, 0, 0xFFFF, 0, 0xFFFF};

// The 8 swap/flip combinations over the SDK's panel ranges. Bit 0 = swapXY,
// bit 1 = flipX, bit 2 = flipY. The SDK profile is candidate 5 (swap + flipY).
constexpr int kCandidateCount = 8;
constexpr TouchMapping candidate(int i) {
  return {(i & 1) != 0, (i & 2) != 0, (i & 4) != 0, 0, kPanelW - 1, 0, kPanelH - 1};
}
// Three-letter code shown on screen and in logs: S or -, X or -, Y or -.
inline void candidateCode(int i, char out[4]) {
  out[0] = (i & 1) ? 'S' : '-';
  out[1] = (i & 2) ? 'X' : '-';
  out[2] = (i & 4) ? 'Y' : '-';
  out[3] = '\0';
}
constexpr int candidateIndexOf(const TouchMapping& m) {
  for (int i = 0; i < kCandidateCount; ++i) {
    if (candidate(i) == m) return i;
  }
  return -1;
}

// Five targets in tap order: the four corners clockwise from top-left, then
// the center. The drawn square is the hit region.
constexpr int kTargetCount = 5;
constexpr int kTargetSize = 160;
constexpr int kTargetMargin = 16;
constexpr Rect kTargets[kTargetCount] = {
    {kTargetMargin, kTargetMargin, kTargetSize, kTargetSize},
    {kPortraitW - kTargetMargin - kTargetSize, kTargetMargin, kTargetSize, kTargetSize},
    {kPortraitW - kTargetMargin - kTargetSize, kPortraitH - kTargetMargin - kTargetSize, kTargetSize, kTargetSize},
    {kTargetMargin, kPortraitH - kTargetMargin - kTargetSize, kTargetSize, kTargetSize},
    {(kPortraitW - kTargetSize) / 2, (kPortraitH - kTargetSize) / 2, kTargetSize, kTargetSize},
};
// Slack for candidate inference only, so a tap on a target's edge still
// counts for the mapping that put it there. Hit tests use the drawn square.
constexpr int kInferSlack = 24;

constexpr int targetAt(Point portrait) {
  for (int i = 0; i < kTargetCount; ++i) {
    if (kTargets[i].contains(portrait)) return i;
  }
  return -1;
}

enum class Result : uint8_t { Pending, Hit, Miss };

struct Tap {
  Point raw;
  Point portrait;  // through the mapping under test
  int hitTarget;   // target under `portrait`, or -1
};

// One pass over the five targets. Every accepted tap counts for the target
// whose turn it is, hit or miss, so a wrong mapping cannot trap the user on
// one target. candidateMask keeps the candidates that put every tap so far
// within kInferSlack of the target the user was asked to tap.
struct Session {
  int next = 0;
  Result results[kTargetCount] = {};
  Tap taps[kTargetCount] = {};
  uint8_t candidateMask = 0xFF;
  Point rawMin = {0x7FFFFFFF, 0x7FFFFFFF};
  Point rawMax = {-1, -1};

  bool complete() const { return next >= kTargetCount; }
  int hits() const {
    int n = 0;
    for (Result r : results) n += r == Result::Hit;
    return n;
  }
};

inline int popcount8(uint8_t v) {
  int n = 0;
  for (; v; v &= static_cast<uint8_t>(v - 1)) ++n;
  return n;
}

// Records a tap for the current target. Returns the tap index, or -1 when the
// session is already complete (the caller restarts it instead).
inline int recordTap(Session& s, Point raw, const TouchMapping& mapping) {
  if (s.complete()) return -1;
  const int i = s.next;
  const Point p = rawToPortrait(raw, mapping);
  const int hit = targetAt(p);
  s.taps[i] = {raw, p, hit};
  s.results[i] = hit == i ? Result::Hit : Result::Miss;
  const Rect zone = kTargets[i].grown(kInferSlack);
  for (int c = 0; c < kCandidateCount; ++c) {
    if (!zone.contains(rawToPortrait(raw, candidate(c)))) s.candidateMask &= static_cast<uint8_t>(~(1u << c));
  }
  if (raw.x < s.rawMin.x) s.rawMin.x = raw.x;
  if (raw.y < s.rawMin.y) s.rawMin.y = raw.y;
  if (raw.x > s.rawMax.x) s.rawMax.x = raw.x;
  if (raw.y > s.rawMax.y) s.rawMax.y = raw.y;
  s.next = i + 1;
  return i;
}

}  // namespace probe
