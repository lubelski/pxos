// Host tests for the portrait touch probe: frame transforms, target layout,
// candidate inference, and drawing bounds. Also writes each probe screen as a
// portrait PNG so the layout can be checked without a device.
//
// Build and run: scripts/host_test.sh [out-dir]

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/probe/geometry.h"
#include "../../src/probe/render.h"
#include "portrait_png.h"

using namespace probe;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    ++checks;                                                             \
    if (!(cond)) {                                                        \
      ++failures;                                                         \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                     \
  } while (0)

bool eq(Point a, Point b) { return a.x == b.x && a.y == b.y; }

// The SDK profile's inverse, for building raw taps: with swap + flipY over
// 0..799 / 0..479, portrait (px, py) comes from raw (px, py). See
// test_sdk_mapping_is_identity_to_portrait.
Point rawForPortraitUnderSdk(Point p) { return p; }

// Raw point that `mapping` sends to portrait p, by search over the GT911's
// reported range (0..479 x 0..799 per the FreeInk doc) plus a margin.
bool rawFor(Point p, const TouchMapping& m, Point& out) {
  for (int y = 0; y < 900; ++y)
    for (int x = 0; x < 900; ++x)
      if (eq(rawToPortrait({x, y}, m), p)) {
        out = {x, y};
        return true;
      }
  return false;
}

void test_portrait_panel_roundtrip_and_corners() {
  // Portrait corners against the panel corners. Panel (0,0) is portrait
  // top-right, where the hello-world marker showed with the device upright.
  CHECK(eq(portraitToPanel({kPortraitW - 1, 0}), {0, 0}));
  CHECK(eq(portraitToPanel({0, 0}), {0, kPanelH - 1}));
  CHECK(eq(portraitToPanel({0, kPortraitH - 1}), {kPanelW - 1, kPanelH - 1}));
  CHECK(eq(portraitToPanel({kPortraitW - 1, kPortraitH - 1}), {kPanelW - 1, 0}));
  for (int y = 0; y < kPortraitH; ++y)
    for (int x = 0; x < kPortraitW; ++x) {
      const Point n = portraitToPanel({x, y});
      CHECK(n.x >= 0 && n.x < kPanelW && n.y >= 0 && n.y < kPanelH);
      if (!eq(panelToPortrait(n), {x, y})) {
        CHECK(false);
        return;
      }
    }
}

void test_rotation_is_not_a_mirror() {
  // Moving right on portrait then down must turn the same way on the panel:
  // the 2D cross product keeps its sign under a rotation, flips under a mirror.
  const Point o = portraitToPanel({100, 100});
  const Point r = portraitToPanel({101, 100});
  const Point d = portraitToPanel({100, 101});
  const int cross = (r.x - o.x) * (d.y - o.y) - (r.y - o.y) * (d.x - o.x);
  CHECK(cross == 1);
}

void test_map_axis_matches_sdk() {
  // InputManager::mapTouchAxis: clamp at both ends, linear in between.
  CHECK(mapAxis(0, 0, 799, 799) == 0);
  CHECK(mapAxis(799, 0, 799, 799) == 799);
  CHECK(mapAxis(900, 0, 799, 799) == 799);
  CHECK(mapAxis(400, 0, 799, 799) == 400);
  CHECK(mapAxis(5, 10, 20, 100) == 0);
  CHECK(mapAxis(15, 10, 20, 100) == 50);
  // Identity profile passes every 16-bit raw value through unchanged.
  for (uint32_t v : {0u, 1u, 479u, 480u, 799u, 800u, 4095u, 65534u}) CHECK(mapAxis(v, 0, 0xFFFF, 0xFFFF) == v);
  CHECK(eq(rawToPanel({123, 456}, kIdentity), {123, 456}));
}

void test_sdk_mapping_is_identity_to_portrait() {
  // The FreeInk X4 Pro profile (swap + flipY) followed by CrossPoint Portrait
  // reduces to portrait = raw on the 480x800 range: the GT911's own frame is
  // the upright portrait frame. Checked over every in-range raw point.
  for (int y = 0; y < kPortraitH; ++y)
    for (int x = 0; x < kPortraitW; ++x)
      if (!eq(rawToPortrait({x, y}, kSdkX4Pro), {x, y})) {
        CHECK(false);
        return;
      }
  // Raw corners as the doc gives the range (X 0..480, Y 0..800).
  CHECK(eq(rawToPanel({0, 0}, kSdkX4Pro), {0, 479}));
  CHECK(eq(rawToPanel({479, 0}, kSdkX4Pro), {0, 0}));
  CHECK(eq(rawToPanel({0, 799}, kSdkX4Pro), {799, 479}));
  CHECK(eq(rawToPanel({479, 799}, kSdkX4Pro), {799, 0}));
  // Out-of-range raw clamps onto the edge rather than leaving the screen.
  CHECK(eq(rawToPortrait({480, 800}, kSdkX4Pro), {479, 799}));
  CHECK(eq(rawToPortrait({2000, 3000}, kSdkX4Pro), {479, 799}));
  CHECK(eq(rawToPortrait({-5, -5}, kSdkX4Pro), {0, 0}));
}

void test_candidates() {
  CHECK(candidateIndexOf(kSdkX4Pro) == 5);
  CHECK(candidate(5) == kSdkX4Pro);
  char code[4];
  candidateCode(5, code);
  CHECK(std::strcmp(code, "S-Y") == 0);
  candidateCode(0, code);
  CHECK(std::strcmp(code, "---") == 0);
  candidateCode(7, code);
  CHECK(std::strcmp(code, "SXY") == 0);
  CHECK(candidateIndexOf(kIdentity) == -1);
  // Every candidate keeps every raw point on the screen.
  for (int c = 0; c < kCandidateCount; ++c)
    for (Point r : {Point{0, 0}, Point{479, 799}, Point{799, 799}, Point{65535, 65535}}) {
      const Point p = rawToPortrait(r, candidate(c));
      CHECK(p.x >= 0 && p.x < kPortraitW && p.y >= 0 && p.y < kPortraitH);
    }
}

void test_targets_layout() {
  for (int i = 0; i < kTargetCount; ++i) {
    const Rect& r = kTargets[i];
    CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= kPortraitW && r.y + r.h <= kPortraitH);
    CHECK(targetAt(r.center()) == i);
    CHECK(targetAt({r.x, r.y}) == i);
    CHECK(targetAt({r.x + r.w - 1, r.y + r.h - 1}) == i);
    CHECK(targetAt({r.x - 1, r.y}) != i);
    // Inference zones do not overlap, so one tap cannot fit two targets.
    for (int j = i + 1; j < kTargetCount; ++j) {
      const Rect a = r.grown(kInferSlack), b = kTargets[j].grown(kInferSlack);
      const bool overlap = a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
      CHECK(!overlap);
    }
  }
  // Corners in order: top-left, top-right, bottom-right, bottom-left, center.
  CHECK(targetAt({0 + 20, 0 + 20}) == 0);
  CHECK(targetAt({kPortraitW - 20, 20}) == 1);
  CHECK(targetAt({kPortraitW - 20, kPortraitH - 20}) == 2);
  CHECK(targetAt({20, kPortraitH - 20}) == 3);
  CHECK(targetAt({kPortraitW / 2, kPortraitH / 2}) == 4);
  CHECK(targetAt({kPortraitW / 2, 100}) == -1);
}

// Taps each target's center as a device whose true mapping is `truth`, scored
// against `tested`.
Session runSession(const TouchMapping& truth, const TouchMapping& tested) {
  Session s;
  for (int i = 0; i < kTargetCount; ++i) {
    Point raw;
    if (!rawFor(kTargets[i].center(), truth, raw)) {
      // Some candidates cannot reach every point; fall back to the nearest
      // raw the truth sends inside the target.
      bool found = false;
      for (int y = 0; y < 900 && !found; y += 2)
        for (int x = 0; x < 900 && !found; x += 2)
          if (kTargets[i].contains(rawToPortrait({x, y}, truth))) {
            raw = {x, y};
            found = true;
          }
      CHECK(found);
    }
    CHECK(recordTap(s, raw, tested) == i);
  }
  CHECK(recordTap(s, {0, 0}, tested) == -1);
  return s;
}

void test_session_when_sdk_is_right() {
  const Session s = runSession(kSdkX4Pro, kSdkX4Pro);
  CHECK(s.complete());
  CHECK(s.hits() == kTargetCount);
  CHECK(s.candidateMask == (1u << 5));  // the corners rule out the other 7
  CHECK(eq(s.taps[0].raw, rawForPortraitUnderSdk(kTargets[0].center())));
}

void test_session_identifies_each_reachable_truth() {
  // For each true mapping, a session scored with the SDK mapping must end with
  // that truth as the only fit.
  int reachable = 0;
  for (int c = 0; c < kCandidateCount; ++c) {
    bool canReach = true;
    for (int i = 0; i < kTargetCount && canReach; ++i) {
      bool found = false;
      for (int y = 0; y < 900 && !found; y += 3)
        for (int x = 0; x < 900 && !found; x += 3)
          found = kTargets[i].contains(rawToPortrait({x, y}, candidate(c)));
      canReach = found;
    }
    if (!canReach) continue;
    ++reachable;
    const Session s = runSession(candidate(c), kSdkX4Pro);
    CHECK(s.candidateMask == (1u << c));  // exactly the truth fits
    if (c != 5) CHECK(s.hits() < kTargetCount);
    std::printf("  truth %d: hits %d/5, fits mask 0x%02x\n", c, s.hits(), s.candidateMask);
  }
  CHECK(reachable == kCandidateCount);
}

void test_session_records_raw_range_and_miss() {
  Session s;
  // Wrong mapping: swap without flipY mirrors portrait left-right, so a raw
  // top-left tap lands in the top-right target.
  CHECK(recordTap(s, {40, 40}, candidate(1)) == 0);
  CHECK(s.results[0] == Result::Miss);
  CHECK(s.taps[0].hitTarget == 1);
  CHECK(recordTap(s, {440, 30}, kSdkX4Pro) == 1);
  CHECK(s.results[1] == Result::Hit);
  CHECK(eq(s.rawMin, {40, 30}) && eq(s.rawMax, {440, 40}));
}

// --- drawing ---------------------------------------------------------------

constexpr int kWidthBytes = kPanelW / 8;
constexpr size_t kFbBytes = static_cast<size_t>(kWidthBytes) * kPanelH;
constexpr size_t kGuard = 4096;

struct GuardedFb {
  std::vector<uint8_t> mem = std::vector<uint8_t>(kFbBytes + 2 * kGuard, 0xA5);
  uint8_t* fb() { return mem.data() + kGuard; }
  bool guardsIntact() const {
    for (size_t i = 0; i < kGuard; ++i)
      if (mem[i] != 0xA5 || mem[kGuard + kFbBytes + i] != 0xA5) return false;
    return true;
  }
};

void test_drawing_stays_in_bounds() {
  GuardedFb g;
  Canvas c(g.fb(), kWidthBytes);
  c.clear();
  c.fillRect({-1000, -1000, 5000, 5000}, true);
  for (size_t i = 0; i < kFbBytes; ++i) CHECK(g.fb()[i] == 0x00 || (std::printf("byte %zu\n", i), false));
  c.clear();
  c.flipRect({-50, -50, 100, 100});
  c.flipRect({kPortraitW - 50, kPortraitH - 50, 100, 100});
  c.text("WWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", -100, kPortraitH - 10, 9, true);
  c.strokeRect({-10, -10, kPortraitW + 20, kPortraitH + 20}, 30, true);
  c.hatch({kPortraitW - 5, kPortraitH - 5, 50, 50}, 16, 3);
  CHECK(g.guardsIntact());
  CHECK(c.isBlack(0, 0) && c.isBlack(kPortraitW - 5, kPortraitH - 5));  // hatch origin
  CHECK(!c.isBlack(-1, 0) && !c.isBlack(kPortraitW, 0));
  // A portrait pixel lands on the panel bit the rotation says.
  c.clear();
  c.set(kPortraitW - 1, 0, true);  // portrait top-right = panel (0,0)
  CHECK(g.fb()[0] == 0x7F);
  for (size_t i = 1; i < kFbBytes; ++i)
    if (g.fb()[i] != 0xFF) {
      CHECK(false);
      break;
    }
}

void test_markers_at_extremes() {
  GuardedFb g;
  Canvas c(g.fb(), kWidthBytes);
  Session s;
  // Taps whose mapped points sit on every screen edge.
  for (Point raw : {Point{0, 0}, Point{479, 0}, Point{479, 799}, Point{0, 799}, Point{65535, 65535}})
    recordTap(s, raw, kSdkX4Pro);
  renderSession(c, s, 5);
  CHECK(g.guardsIntact());
}

// --- PNG output ------------------------------------------------------------

using probe_png::writePortraitPng;

void renderScreens(const std::string& dir) {
  GuardedFb g;
  Canvas c(g.fb(), kWidthBytes);
  auto save = [&](const char* name, const Session& s) {
    renderSession(c, s, 5);
    CHECK(g.guardsIntact());
    const std::string path = dir + "/" + name;
    CHECK(writePortraitPng(path, c));
    std::printf("  wrote %s\n", path.c_str());
  };
  Session s;
  save("probe-0-start.png", s);
  recordTap(s, {kTargets[0].x + 50, kTargets[0].y + 60}, kSdkX4Pro);
  recordTap(s, {kTargets[1].x + 110, kTargets[1].y + 40}, kSdkX4Pro);
  save("probe-2-two-hits.png", s);
  recordTap(s, {kTargets[2].x + 80, kTargets[2].y + 80}, kSdkX4Pro);
  recordTap(s, {kTargets[3].x + 30, kTargets[3].y + 130}, kSdkX4Pro);
  recordTap(s, {kTargets[4].x + 90, kTargets[4].y + 70}, kSdkX4Pro);
  save("probe-5-done-ok.png", s);

  // A device whose touch is mirrored left-right relative to the SDK profile
  // (swap only, no flipY).
  const TouchMapping truth = candidate(1);
  Session m;
  for (int i = 0; i < kTargetCount; ++i) {
    Point raw;
    CHECK(rawFor(kTargets[i].center(), truth, raw));
    recordTap(m, raw, kSdkX4Pro);
  }
  save("probe-5-done-mirrored.png", m);
}

}  // namespace

int main(int argc, char** argv) {
  test_portrait_panel_roundtrip_and_corners();
  test_rotation_is_not_a_mirror();
  test_map_axis_matches_sdk();
  test_sdk_mapping_is_identity_to_portrait();
  test_candidates();
  test_targets_layout();
  test_session_when_sdk_is_right();
  test_session_identifies_each_reachable_truth();
  test_session_records_raw_range_and_miss();
  test_drawing_stays_in_bounds();
  test_markers_at_extremes();
  if (argc > 1) renderScreens(argv[1]);
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
