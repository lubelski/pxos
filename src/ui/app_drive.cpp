// The Drive app (docs/drive.md): the microSD card shared with a computer as
// a USB drive. One large button, Share, that never starts by itself: a
// person presses it. The card and the battery under it, a sentence for
// where things stand, and how a share goes, or how the last one went.
//
// The share itself is not PxOS's: main.cpp checks, saves everything and
// restarts into the Drive image in the second app slot, which shows the
// card to the computer with its own screens and restarts back. This screen
// then opens on the result (showDriveResult).

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../drive/drive_screens.h"
#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "icons.h"
#include "text_fit.h"

namespace ui {

const char* driveRefusalName(DriveRefusal r) {
  switch (r) {
    case DriveRefusal::None:
      return "none";
    case DriveRefusal::NoImage:
      return "no_image";
    case DriveRefusal::OldImage:
      return "old_image";
    case DriveRefusal::Battery:
      return "battery";
    case DriveRefusal::WifiBusy:
      return "wifi_busy";
    case DriveRefusal::StorageBusy:
      return "storage_busy";
    case DriveRefusal::NoCard:
      return "no_card";
    case DriveRefusal::BootFailed:
      return "boot_failed";
  }
  return "none";
}

DriveRefusal driveRefusal(const DriveChecks& c) {
  if (!c.imageFound) return DriveRefusal::NoImage;
  if (c.imageFormat != drive::kRecordFormat) return DriveRefusal::OldImage;
  if (!c.charging && c.batteryPercent >= 0 && c.batteryPercent <= kDriveMinBattery) return DriveRefusal::Battery;
  if (c.wifiBusy) return DriveRefusal::WifiBusy;
  if (c.storageBusy) return DriveRefusal::StorageBusy;
  if (c.cardChecked && !c.cardPresent) return DriveRefusal::NoCard;
  return DriveRefusal::None;
}

namespace {

// The alert for a refusal: its headline and body, three lines at most.
struct RefusalWords {
  const char* headline;
  const char* body;
};

RefusalWords refusalWords(DriveRefusal r) {
  switch (r) {
    case DriveRefusal::NoImage:
      return {"Drive is not installed", "This device has PxOS without Drive. Flash PxOS again: Drive comes with it."};
    case DriveRefusal::OldImage:
      return {"Drive needs updating", "Drive on this device is from another version of PxOS. Flash PxOS again."};
    case DriveRefusal::Battery:
      return {"Battery too low", "Charge the battery past 10% first. A share can take a while."};
    case DriveRefusal::WifiBusy:
      return {"Wi-Fi is busy", "Wait for Wi-Fi to finish, then share the card again."};
    case DriveRefusal::StorageBusy:
      return {"Storage is busy", "Wait for the snapshot, Import or Restore to finish, then share again."};
    case DriveRefusal::NoCard:
      return {"No card", "No card answered. Put a microSD card in, then share it."};
    case DriveRefusal::BootFailed:
      return {"Drive did not start", "PxOS could not be set to restart into Drive. Nothing was changed."};
    case DriveRefusal::None:
      break;
  }
  return {"", ""};
}

const char* const kSteps[] = {
    "PxOS saves everything and restarts into Drive.",
    "The card shows up on your computer as a drive.",
    "Eject it on the computer, and PxOS comes back.",
};

// "Ejected", "Cable out"…: how the last share ended, in a value row.
const char* endedWord(drive::Outcome o) {
  switch (o) {
    case drive::Outcome::Ejected:
      return "Ejected";
    case drive::Outcome::ComputerLocked:
      return "Ejected at once";
    case drive::Outcome::Unplugged:
      return "Cable out";
    case drive::Outcome::Stopped:
      return "Stopped";
    case drive::Outcome::Cancelled:
      return "Cancelled";
    case drive::Outcome::NoComputer:
      return "No computer";
    case drive::Outcome::Idle:
      return "Nothing moving";
    case drive::Outcome::CardError:
      return "Card error";
    case drive::Outcome::NoCard:
      return "No card";
    case drive::Outcome::UsbError:
      return "USB did not start";
    case drive::Outcome::Lost:
      return "Unknown";
  }
  return "Unknown";
}

// "2 min", "45 s", "1 h 5 min".
std::string durationText(uint32_t seconds) {
  char b[24];
  if (seconds < 60) {
    std::snprintf(b, sizeof(b), "%u s", static_cast<unsigned>(seconds));
  } else if (seconds < 3600) {
    std::snprintf(b, sizeof(b), "%u min", static_cast<unsigned>(seconds / 60));
  } else {
    std::snprintf(b, sizeof(b), "%u h %u min", static_cast<unsigned>(seconds / 3600),
                  static_cast<unsigned>(seconds / 60 % 60));
  }
  return b;
}

}  // namespace

std::string App::driveResultText(const drive::Report& r) {
  const std::string written = drive::sizeText(r.result.writtenBytes);
  const char* check = " It was not closed cleanly: check it on a computer.";
  std::string t;
  switch (r.outcome) {
    case drive::Outcome::Ejected:
      t = "Card returned. " + written + " written.";
      break;
    case drive::Outcome::ComputerLocked:
      t = "The computer ejected the card at once. If its screen was locked, unlock it and share again.";
      check = "";  // nothing was written: the share left the card as it was
      break;
    case drive::Outcome::Unplugged:
      t = "Card returned, but the cable came out before it was ejected.";
      break;
    case drive::Outcome::Stopped:
      t = "Card returned, stopped before the computer ejected it.";
      break;
    case drive::Outcome::Cancelled:
      t = "Cancelled. The card was not shared.";
      break;
    case drive::Outcome::NoComputer:
      t = "No computer took the card. Connect the cable to one, then share again.";
      break;
    case drive::Outcome::Idle:
      t = "Card returned after a while with nothing moving.";
      break;
    case drive::Outcome::CardError:
      t = "The card stopped answering during the share. Check it on a computer.";
      check = "";
      break;
    case drive::Outcome::NoCard:
      t = "Drive could not open the card. Take it out and put it back, then share again.";
      check = "";
      break;
    case drive::Outcome::UsbError:
      t = "USB did not start, so the card was not shared. Share again.";
      check = "";
      break;
    case drive::Outcome::Lost:
      t = "Drive stopped without saying how the share went. Check the card on a computer.";
      check = "";
      break;
  }
  if (r.unclean) t += check;
  return t;
}

// --- Requests ----------------------------------------------------------------------------------

bool App::takeDriveRequest() {
  const bool r = driveRequest_;
  driveRequest_ = false;
  return r;
}

Refresh App::driveRefused(DriveRefusal why) {
  driveStarting_ = false;
  log("ui: drive refused reason=%s", driveRefusalName(why));
  const RefusalWords w = refusalWords(why);
  if (screen_ != Screen::Drive || asleep_) return Refresh::None;
  return noteRefresh(openAlert("Drive", w.headline, w.body));
}

Refresh App::driveStarting() {
  driveStarting_ = true;
  log("ui: drive starting");
  // A cover being made stops: the card goes to the computer.
  cancelCover("drive");
  return screen_ == Screen::Drive && overlay_ == Overlay::None && !asleep_ ? noteRefresh(Refresh::Fast)
                                                                           : Refresh::None;
}

Refresh App::showDriveResult(const drive::Report& r) {
  driveReport_ = r;
  driveHasResult_ = true;
  driveStarting_ = false;
  log("ui: drive result outcome=%s unclean=%d written_kb=%llu", drive::outcomeName(r.outcome), r.unclean ? 1 : 0,
      static_cast<unsigned long long>(r.result.writtenBytes / 1024));
  openApp(AppId::Drive);
  return fullRefresh();
}

// --- The screen --------------------------------------------------------------------------------

App::DriveLayout App::driveLayout() const {
  DriveLayout l;
  const Size a = area();
  if (a.w > kScreenW) {
    // Turned: the button, its rows and the sentence at the left; the steps
    // or the last share at the right.
    constexpr int kLeftW = 380;
    l.dx = 0;
    l.button = {(kLeftW - 200) / 2, 64, 200, 116};
    l.rowTop[0] = 192;
    l.rowTop[1] = 226;
    l.statusX = 16;
    l.statusW = kLeftW - 32;
    l.statusTop = 270;
    l.statusLineH = 30;
    l.statusLines = 6;
    l.listX = kLeftW + 8;
    l.listW = a.w - kLeftW - 24;
    l.headingTop = 64;
    l.ruleY = 98;
    l.listTop = 110;
  } else {
    l.dx = (a.w - kScreenW) / 2;
    l.button = {l.dx + (kScreenW - 220) / 2, 68, 220, 120};
    l.rowTop[0] = 204;
    l.rowTop[1] = 240;
    l.statusX = l.dx + 16;
    l.statusW = kScreenW - 32;
    l.statusTop = 288;
    l.statusLineH = 32;
    l.statusLines = 4;
    l.listX = l.dx + 16;
    l.listW = kScreenW - 32;
    l.ruleY = 432;
    l.headingTop = 442;
    l.listTop = 482;
  }
  // The labels' right edge: the wider of Card: and Battery: in the bold
  // they draw in, from the sentence's left edge.
  l.labelRight = l.statusX + std::max(Surface::textWidth(fonts::kBold, "Battery:"),
                                      Surface::textWidth(fonts::kBold, "Card:"));
  return l;
}

Refresh App::openDrive() {
  screen_ = Screen::Drive;
  log("ui: drive open result=%d", driveHasResult_ ? 1 : 0);
  return Refresh::Fast;
}

std::string App::driveStatusText() const {
  if (driveStarting_) return "Checking the card, saving everything, then restarting into Drive…";
  if (driveHasResult_) return driveResultText(driveReport_);
  return "Share puts this card on your computer as a USB drive, to copy books and files to it.";
}

Refresh App::tapDrive(int x, int y) {
  const DriveLayout l = driveLayout();
  if (l.button.contains(x, y) && !driveStarting_) {
    driveRequest_ = true;
    log("ui: drive share press");
    return Refresh::None;
  }
  return Refresh::None;
}

void App::drawDrive(Surface& s) const {
  const DriveLayout l = driveLayout();
  const Rect& b = l.button;
  // The button: the card and Share, or Starting… while PxOS gets ready, at
  // the same size so nothing moves.
  s.fillRoundRect(b.x, b.y, b.w, b.h, Corners::all(16), kWhite);
  s.strokeRoundRect(b.x, b.y, b.w, b.h, Corners::all(16), 3, kBlack);
  const Font& big = fonts::kBold;
  drawDriveMark(s, b.x + b.w / 2, b.y + 44);
  s.textCentered(big, b.x, b.w, b.y + b.h - big.lineHeight - 10, driveStarting_ ? "Starting…" : "Share", kBlack);

  const int valueW = l.statusX + l.statusW - l.labelRight - 8;
  std::string card = "Not checked";
  if (storage_) {
    const storage::CardStatus& c = storage_->card();
    char size[24];
    if (c.checked && !c.present) {
      card = "None";
    } else if (c.present) {
      storage::formatBytes(c.cardBytes, size, sizeof(size));
      card = size;
      if (!c.mounted) card += ", not readable here";
    }
  }
  chrome::valueRow(s, l.labelRight, l.rowTop[0], "Card:", fitted(fonts::kStandard, card, valueW).c_str());
  char battery[32] = "Not known";
  if (batteryPercent_ >= 0)
    std::snprintf(battery, sizeof(battery), "%d%%%s", batteryPercent_, batteryCharging_ ? ", charging" : "");
  chrome::valueRow(s, l.labelRight, l.rowTop[1], "Battery:", battery);

  const Font& f = fonts::kStandard;
  const std::vector<std::string> lines = wrapLines(f, driveStatusText(), l.statusW, l.statusLines);
  for (size_t i = 0; i < lines.size(); ++i)
    s.text(f, l.statusX, l.statusTop + static_cast<int>(i) * l.statusLineH, lines[i].c_str(), kBlack);

  // How a share goes, or how the last one went.
  const char* heading = driveHasResult_ ? "Last share" : "How it works";
  if (l.ruleY < l.headingTop) {
    s.fill({l.listX, l.ruleY, l.listW, 2}, kBlack);
    s.text(fonts::kBold, l.listX, l.headingTop, heading, kBlack);
  } else {
    s.text(fonts::kBold, l.listX, l.headingTop, heading, kBlack);
    s.fill({l.listX, l.ruleY, l.listW, 2}, kBlack);
  }
  if (driveHasResult_) {
    const drive::Result& r = driveReport_.result;
    const int labelRight = l.listX + Surface::textWidth(fonts::kBold, "Written:");
    const std::string written = drive::sizeText(r.writtenBytes), read = drive::sizeText(r.readBytes);
    const std::string time = durationText(r.seconds);
    struct Row {
      const char* label;
      std::string value;
    };
    const Row rows[] = {{"Written:", driveReport_.haveResult ? written : "Not known"},
                        {"Read:", driveReport_.haveResult ? read : "Not known"},
                        {"Time:", driveReport_.haveResult ? time : "Not known"},
                        {"Ended:", endedWord(driveReport_.outcome)}};
    int y = l.listTop;
    for (const Row& row : rows) {
      chrome::valueRow(s, labelRight, y, row.label,
                       fitted(f, row.value, l.listX + l.listW - labelRight - 12).c_str());
      y += l.stepH;
    }
    return;
  }
  int y = l.listTop;
  for (int i = 0; i < 3; ++i) {
    char n[4];
    std::snprintf(n, sizeof(n), "%d", i + 1);
    s.text(fonts::kBold, l.listX, y, n, kBlack);
    const std::vector<std::string> step = wrapLines(f, kSteps[i], l.listW - 28, 3);
    for (size_t k = 0; k < step.size(); ++k) {
      s.text(f, l.listX + 28, y, step[k].c_str(), kBlack);
      y += l.stepH;
    }
    y += 6;
  }
}

}  // namespace ui
