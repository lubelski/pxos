// The Drive image's own screens (drive_screens.h).

#include "drive_screens.h"

#include <cstdio>
#include <vector>

#include "../ui/fonts.h"
#include "../ui/text_fit.h"

namespace drive {

using ui::kBlack;
using ui::kWhite;

namespace {

struct Words {
  const char* heading;
  std::string body;
  const char* hint;  // the last line, under the counts; may be empty
};

const char* endWords(End e) {
  switch (e) {
    case End::Eject:
      return "The computer ejected the card.";
    case End::Unplugged:
      return "The computer let go of the card.";
    case End::NoHost:
      return "No computer took the card.";
    case End::Idle:
      return "Nothing moved for a while.";
    case End::Button:
      return "Stopped with the power button.";
    case End::Error:
      return "The card stopped answering.";
    case End::Usb:
      return "USB did not start.";
    case End::NoCard:
      return "The card did not answer.";
    case End::None:
      break;
  }
  return "";
}

Words wordsFor(const ScreenState& st) {
  switch (st.phase) {
    case Phase::Opening:
      return {"Opening the card…", "PxOS has saved everything. In a moment the card goes to your computer.", ""};
    case Phase::Waiting: {
      char wait[192];
      std::snprintf(wait, sizeof(wait),
                    "Connect the USB cable to your computer. The card shows up there as a drive. If no computer "
                    "takes it in %u minutes, PxOS comes back.",
                    static_cast<unsigned>(st.noHostMinutes));
      return {"Waiting for your computer", wait, "Press the power button to cancel."};
    }
    case Phase::Connected:
    case Phase::Copying:
      if (st.notice == Notice::EjectFirst)
        return {"Eject it on your computer first",
                "To stop anyway, hold the power button for 5 seconds. Files being copied may be lost.", ""};
      return {st.phase == Phase::Copying ? "Copying…" : "On your computer",
              "The card is a drive on your computer. Eject it there before you unplug the cable, and PxOS comes "
              "back.",
              ""};
    case Phase::Ending:
      return {"Returning to PxOS…", endWords(st.end), ""};
    case Phase::NoHandoff:
      return {"Returning to PxOS…", "Drive starts from the Drive app in PxOS.", ""};
    case Phase::NoPxOS:
      return {"PxOS did not start again",
              "This device could not be set to start PxOS again. Connect it to a computer and flash PxOS.",
              ""};
  }
  return {"", "", ""};
}

bool showsCounts(Phase p) { return p == Phase::Connected || p == Phase::Copying || p == Phase::Ending; }

}  // namespace

const char* phaseName(Phase p) {
  switch (p) {
    case Phase::Opening:
      return "opening";
    case Phase::Waiting:
      return "waiting";
    case Phase::Connected:
      return "connected";
    case Phase::Copying:
      return "copying";
    case Phase::Ending:
      return "ending";
    case Phase::NoHandoff:
      return "no_handoff";
    case Phase::NoPxOS:
      return "no_pxos";
  }
  return "unknown";
}

std::string sizeText(uint64_t bytes) {
  char b[24];
  if (bytes < 1024ull * 1024ull) {
    std::snprintf(b, sizeof(b), "%llu KB", static_cast<unsigned long long>((bytes + 1023) / 1024));
  } else if (bytes < 1024ull * 1024ull * 1024ull) {
    const unsigned long long tenths = (bytes * 10 + 512 * 1024) / (1024ull * 1024ull);
    std::snprintf(b, sizeof(b), "%llu.%llu MB", tenths / 10, tenths % 10);
  } else {
    const unsigned long long tenths = (bytes * 10 + 512ull * 1024 * 1024) / (1024ull * 1024ull * 1024ull);
    std::snprintf(b, sizeof(b), "%llu.%llu GB", tenths / 10, tenths % 10);
  }
  return b;
}

bool screenDiffers(const ScreenState& a, const ScreenState& b) {
  if (a.phase != b.phase || a.notice != b.notice || a.end != b.end || a.noHostMinutes != b.noHostMinutes) return true;
  if (!showsCounts(a.phase)) return false;
  return sizeText(a.readBytes) != sizeText(b.readBytes) || sizeText(a.writtenBytes) != sizeText(b.writtenBytes);
}

void drawScreen(ui::Surface& s, const ScreenState& st) {
  s.clearClip();
  s.clear(kWhite);
  const int w = s.width(), h = s.height();
  const bool turned = w > h;
  const ui::Font& bold = ui::fonts::kBold;
  const ui::Font& f = ui::fonts::kStandard;
  const int line = f.lineHeight + 8;

  // The title tab and its rule, as PxOS draws an app's (chrome::titleTab).
  constexpr int kTitleH = 56;
  const char* title = "Drive";
  const int tabW = ui::Surface::textWidth(bold, title) + 36;
  s.fillRoundRect(0, 0, tabW, kTitleH, {0, 16, 0, 0}, kBlack);
  s.text(bold, 18, (kTitleH - 4 - bold.lineHeight) / 2, title, kWhite);
  s.fill({0, kTitleH - 4, w, 4}, kBlack);

  const Words words = wordsFor(st);
  const int x = 24;
  const int textW = (turned ? w / 2 + 120 : w) - 2 * x;
  int y = kTitleH + (turned ? 28 : 40);

  // The card going to a computer: a card, an arrow, a screen. Upright above
  // the words; turned, at the right.
  {
    const int cx = turned ? w - 170 : w / 2, top = turned ? kTitleH + 60 : y;
    // The card: a rounded body with its top-right corner cut, and its
    // contacts.
    const float kx = static_cast<float>(cx - 120), ky = static_cast<float>(top);
    const float card[] = {kx, ky + 6, kx + 6, ky, kx + 40, ky, kx + 56, ky + 16, kx + 56, ky + 74, kx, ky + 74, kx, ky + 6};
    s.polyline(card, 7, 4, kBlack);
    for (int i = 0; i < 4; ++i) s.fill({static_cast<int>(kx) + 10 + i * 9, static_cast<int>(ky) + 10, 4, 14}, kBlack);
    // The arrow.
    s.line(static_cast<float>(cx - 50), ky + 37, static_cast<float>(cx + 22), ky + 37, 4, kBlack);
    s.fillTriangle(static_cast<float>(cx + 18), ky + 25, static_cast<float>(cx + 34), ky + 37,
                   static_cast<float>(cx + 18), ky + 49, kBlack);
    // The computer: a screen on a stand.
    const float sx = static_cast<float>(cx + 52);
    s.strokeRoundRect(sx, ky + 4, 76, 52, ui::Corners::all(4), 4, kBlack);
    s.fill({static_cast<int>(sx) + 32, static_cast<int>(ky) + 56, 12, 10}, kBlack);
    s.fill({static_cast<int>(sx) + 18, static_cast<int>(ky) + 66, 40, 4}, kBlack);
    if (st.phase == Phase::Ending || st.phase == Phase::NoHandoff || st.phase == Phase::NoPxOS) {
      // Not going anywhere now: the arrow struck through.
      s.line(static_cast<float>(cx - 22), ky + 17, static_cast<float>(cx + 6), ky + 57, 4, kBlack);
    }
    if (!turned) y += 74 + 40;
  }

  for (const std::string& l : ui::wrapLines(bold, words.heading, textW, 2)) {
    s.text(bold, x, y, l.c_str(), kBlack);
    y += bold.lineHeight + 8;
  }
  y += 12;
  for (const std::string& l : ui::wrapLines(f, words.body, textW, 6)) {
    s.text(f, x, y, l.c_str(), kBlack);
    y += line;
  }
  y += 16;
  if (showsCounts(st.phase)) {
    // Value rows, as PxOS's: the label right-aligned, the value after it.
    const int labelRight = x + ui::Surface::textWidth(f, "Written:");
    const struct {
      const char* label;
      uint64_t bytes;
    } rows[] = {{"Written:", st.writtenBytes}, {"Read:", st.readBytes}};
    for (const auto& r : rows) {
      s.textRight(f, labelRight, y, r.label, kBlack);
      s.text(bold, labelRight + 12, y, sizeText(r.bytes).c_str(), kBlack);
      y += line;
    }
    y += 8;
  }
  if (words.hint[0]) {
    for (const std::string& l : ui::wrapLines(f, words.hint, textW, 2)) {
      s.text(f, x, y, l.c_str(), kBlack);
      y += line;
    }
  }
  (void)h;
}

}  // namespace drive
