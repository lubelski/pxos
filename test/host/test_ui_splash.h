// The splash screen (src/ui/splash.h): when it shows, and its drawing.
// Included by test_ui.cpp.
#pragma once

#include "../../src/ui/splash.h"

namespace splash_test {

// The splash as the rest of the UI would draw it, on a Surface, to check
// the one drawn straight into the panel's framebuffer against.
std::vector<uint8_t> onSurface(Orientation o, const char* number) {
  std::vector<uint8_t> px(static_cast<size_t>(kScreenW) * kScreenH), small(px.size());
  Surface s(px.data(), RenderMode::Mono, o);
  s.clear(kWhite);
  const Font& bold = *fonts::family(FontFamily::Classic).bold;
  const Font& standard = *fonts::family(FontFamily::Classic).standard;
  const int w = s.width(), h = s.height(), middle = (h - 800) / 2;
  // The word at its own size, its ink's width, then five times as large.
  Surface word(small.data(), RenderMode::Mono, o);
  word.clear(kWhite);
  word.text(bold, 0, 0, "PxOS", kBlack);
  int left = w, right = 0;
  for (int y = 0; y < bold.lineHeight; ++y)
    for (int x = 0; x < 200; ++x)
      if (word.at(x, y) == kBlack) left = std::min(left, x), right = std::max(right, x + 1);
  const int x0 = (w - (right - left) * 5 - 10) / 2 - left * 5, y0 = middle + 250;
  for (int pass = 0; pass < 2; ++pass)
    for (int y = 0; y < bold.lineHeight; ++y)
      for (int x = 0; x < 200; ++x) {
        if (word.at(x, y) != kBlack) continue;
        const Rect block = {x0 + x * 5, y0 + y * 5, 5, 5};
        if (pass == 0) {
          s.checker({block.x + 10, block.y + 10, 5, 5}, kBlack, kWhite);
        } else {
          s.fill(block, kBlack);
        }
      }
  s.textCentered(standard, 0, w, middle + 470, "Starting…", kBlack);
  s.textCentered(standard, 0, w, h - 58, number, kBlack);
  std::vector<uint8_t> frame(kFrameBytes);
  presentMono(s, frame.data(), kWidthBytes);
  return frame;
}

bool black(const std::vector<uint8_t>& frame, Orientation o, int x, int y) {
  const Point n = screenToPanel(o, x, y);
  return !(frame[static_cast<size_t>(n.y) * kWidthBytes + n.x / 8] & (0x80u >> (n.x & 7)));
}

}  // namespace splash_test

void test_splash() {
  // Every start shows it but a wake from deep sleep.
  static_assert(splashShows(false) && !splashShows(true));

  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    // It covers the frame, whatever was in it, and nothing past its end.
    std::vector<uint8_t> frame(kFrameBytes + 64, 0x5A);
    drawSplash(frame.data(), kWidthBytes, o, "b169 0dde9f2+");
    bool past = false;
    for (size_t i = kFrameBytes; i < frame.size(); ++i) past = past || frame[i] != 0x5A;
    CHECK(!past);
    frame.resize(kFrameBytes);
    // Of the build id only the number. In Classic, whichever font these
    // tests run in.
    CHECK(frame == splash_test::onSurface(o, "b169"));

    if (outDir.empty() || testFamily != FontFamily::Classic) continue;
    const std::string name = o == Orientation::Upright ? "splash" : o == Orientation::RightEdgeUp ? "turned-splash" : "turned-down-splash";
    CHECK(probe_png::writeHeldPng(outDir + "/ui-mono-" + name + ".png", frame.data(), kWidthBytes, o));
    // The simulator's, whose build id is "sim".
    drawSplash(frame.data(), kWidthBytes, o, "sim");
    CHECK(probe_png::writeHeldPng(outDir + "/ui-mono-" + name + "-sim.png", frame.data(), kWidthBytes, o));
  }

  // The drawing, upright: the wordmark and its shadow are 395 x 115 px, 42 px
  // from the left and 43 from the right. The shadow is every other pixel.
  std::vector<uint8_t> frame(kFrameBytes);
  drawSplash(frame.data(), kWidthBytes, Orientation::Upright, "b169");
  int x0 = kScreenW, x1 = 0, y0 = kScreenH, y1 = 0;
  for (int y = 0; y < 440; ++y)
    for (int x = 0; x < kScreenW; ++x)
      if (splash_test::black(frame, Orientation::Upright, x, y))
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
  CHECK(x0 == 42 && x1 == 436 && y0 == 280 && y1 == 394);
  bool shadow = true;
  for (int x = 55; x < 70; ++x)
    shadow = shadow && splash_test::black(frame, Orientation::Upright, x, 390) == ((x + 390) % 2 == 0);
  CHECK(shadow);
  // A build id with nothing in it draws no number.
  drawSplash(frame.data(), kWidthBytes, Orientation::Upright, "");
  CHECK(frame == splash_test::onSurface(Orientation::Upright, ""));
}
