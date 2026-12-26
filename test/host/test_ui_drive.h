// Drive's host tests (docs/drive.md): the Drive app in PxOS
// (src/ui/app_drive.cpp) and the Drive image's own screens
// (src/drive/drive_screens.cpp), a part of test_ui.cpp kept in a file of its
// own: included there, after the helpers it uses (Rig, TestStorage,
// heldAs, tapSeen, renderBoth).
#pragma once

#include "../../src/drive/drive_screens.h"

namespace {

// Drive is the fourth app A to Z: upright the fourth cell of the first
// row, turned the fourth of six.
constexpr Point kDriveIcon = {kAppX(AppId::Drive), kAppY(AppId::Drive)};
constexpr Point kTurnedDriveIcon = {kTurnedAppX(AppId::Drive), kTurnedAppY(AppId::Drive)};
// The Share button's middle: upright 220 x 120 from y 68, turned 200 x 116
// from (90, 64) at the left.
constexpr Point kShareButton = {240, 128}, kTurnedShareButton = {190, 122};

// A Drive image screen, as the panel would show it, held as `o`.
void renderDriveImage(const drive::ScreenState& st, Orientation o, const std::string& name) {
  Screen sc;
  Surface s(sc.px.data(), RenderMode::Mono, o);
  drive::drawScreen(s, st);
  if (outDir.empty()) return;
  std::vector<uint8_t> frame(kFrameBytes);
  presentMono(s, frame.data(), kWidthBytes);
  const std::string path = outDir + "/ui-mono-drive-image-" + name + ".png";
  const bool ok = probe_png::writeHeldPng(path, frame.data(), kWidthBytes, o);
  CHECK(ok);
  if (ok) std::printf("  wrote %s\n", path.c_str());
}

drive::Report reportFor(drive::End end, uint64_t written, bool dirty = false) {
  drive::Handoff h;
  h.session = 5;
  drive::Result r;
  r.session = 5;
  r.end = end;
  r.started = true;
  r.hostSetUp = end != drive::End::NoHost;
  r.seconds = 312;
  r.readBytes = 1843ull * 1024;
  r.writtenBytes = written;
  r.ejects = end == drive::End::Eject ? 1 : 0;
  r.ejectAfterMs = end == drive::End::Eject ? 300000 : UINT32_MAX;
  r.fatBefore = drive::FatState::Clean;
  r.fatAfter = dirty ? drive::FatState::Dirty : drive::FatState::Clean;
  drive::copyBuild(r.build, "sim");
  return drive::reportOf(h, true, r, "sim");
}

// The checks main.cpp runs before it restarts into the Drive image, in
// their order.
void test_drive_refusal_rules() {
  DriveChecks c;
  CHECK(driveRefusal(c) == DriveRefusal::NoImage);
  c.imageFound = true;
  c.imageFormat = drive::kRecordFormat + 1;
  CHECK(driveRefusal(c) == DriveRefusal::OldImage);
  c.imageFormat = drive::kRecordFormat;
  c.batteryPercent = kDriveMinBattery;
  CHECK(driveRefusal(c) == DriveRefusal::Battery);
  c.charging = true;  // charging: fine at any level
  CHECK(driveRefusal(c) == DriveRefusal::None);
  c.charging = false;
  c.batteryPercent = kDriveMinBattery + 1;
  CHECK(driveRefusal(c) == DriveRefusal::None);
  c.batteryPercent = -1;  // not read: not held against it
  CHECK(driveRefusal(c) == DriveRefusal::None);
  c.wifiBusy = true;
  CHECK(driveRefusal(c) == DriveRefusal::WifiBusy);
  c.wifiBusy = false;
  c.storageBusy = true;
  CHECK(driveRefusal(c) == DriveRefusal::StorageBusy);
  c.storageBusy = false;
  // The card is judged only once its check has run.
  CHECK(driveRefusal(c) == DriveRefusal::None);
  c.cardChecked = true;
  CHECK(driveRefusal(c) == DriveRefusal::NoCard);
  c.cardPresent = true;
  CHECK(driveRefusal(c) == DriveRefusal::None);
  CHECK(std::strcmp(driveRefusalName(DriveRefusal::StorageBusy), "storage_busy") == 0);
}

// The Drive app: opened from the launcher, Share asks main.cpp once and
// never starts anything by itself; each refusal's alert; Starting…; the
// result screen of each way a share ends. Upright and turned.
void test_drive_app() {
  TestStore store;
  TestStorage storage(fake_card::Mode::Fat32, &store);
  storage.boot();
  {
    Rig r(&store, &storage);
    CHECK(r.tap(kDriveIcon.x, kDriveIcon.y) == Refresh::Fast);
    CHECK(logged("ui: press app=Drive"));
    r.after();
    CHECK(r.at("screen=drive:idle page=1/1 overlay=none"));
    CHECK(logged("ui: drive open result=0"));
    renderBoth(r.app, r.t, "drive");
    // Nothing is asked for until Share is pressed, and then once.
    CHECK(!r.app.takeDriveRequest());
    CHECK(r.tap(240, 600) == Refresh::None);
    CHECK(!r.app.takeDriveRequest());
    CHECK(r.tap(kShareButton.x, kShareButton.y) == Refresh::None);
    CHECK(logged("ui: drive share press"));
    CHECK(r.app.takeDriveRequest());
    CHECK(!r.app.takeDriveRequest());
    // Each refusal: an alert over Drive, OK back to it.
    const DriveRefusal kAll[] = {DriveRefusal::NoImage,  DriveRefusal::OldImage,    DriveRefusal::Battery,
                                 DriveRefusal::WifiBusy, DriveRefusal::StorageBusy, DriveRefusal::NoCard,
                                 DriveRefusal::BootFailed};
    for (DriveRefusal why : kAll) {
      CHECK(r.app.driveRefused(why) == Refresh::Fast);
      CHECK(r.at("screen=drive:idle page=1/1 overlay=alert"));
      CHECK(logged((std::string("ui: drive refused reason=") + driveRefusalName(why)).c_str()));
      renderBoth(r.app, r.t, (std::string("drive-refused-") + driveRefusalName(why)).c_str());
      tapButton(r, 0);
      CHECK(r.at("screen=drive:idle page=1/1 overlay=none"));
    }
    // The checks passed: Starting…, and a second press is not taken.
    CHECK(r.tap(kShareButton.x, kShareButton.y) == Refresh::None);
    CHECK(r.app.takeDriveRequest());
    CHECK(r.app.driveStarting() == Refresh::Fast);
    CHECK(r.at("screen=drive:starting"));
    renderBoth(r.app, r.t, "drive-starting");
    CHECK(r.tap(kShareButton.x, kShareButton.y) == Refresh::None);
    CHECK(!r.app.takeDriveRequest());
    // The card check refused after all: Share again.
    CHECK(r.app.driveRefused(DriveRefusal::NoCard) == Refresh::Fast);
    tapButton(r, 0);
    CHECK(r.at("screen=drive:idle"));
    // Not on screen: a refusal is logged, nothing drawn.
    r.key(Key::BottomButton);
    CHECK(r.app.driveRefused(DriveRefusal::NoCard) == Refresh::None);
    CHECK(r.at("screen=launcher"));
  }
  // Turned: the button, its rows and the sentence at the left, the steps
  // at the right.
  {
    Rig t(heldAs(Orientation::RightEdgeUp), &store, &storage);
    CHECK(tapSeen(t, kTurnedDriveIcon.x, kTurnedDriveIcon.y) == Refresh::Fast);
    t.after();
    CHECK(t.at("screen=drive:idle page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-drive");
    CHECK(tapSeen(t, kTurnedShareButton.x, kTurnedShareButton.y) == Refresh::None);
    CHECK(t.app.takeDriveRequest());
    t.app.driveRefused(DriveRefusal::NoImage);
    renderBoth(t.app, t.t, "turned-drive-refused-no_image");
    tapButton(t, 0);
    t.app.driveStarting();
    renderBoth(t.app, t.t, "turned-drive-starting");
  }
  // The result screens: the boot after a share opens Drive on it, with a
  // full refresh, over whatever was on screen.
  struct Case {
    const char* name;
    drive::Report report;
  };
  drive::Report locked = reportFor(drive::End::Eject, 0);
  locked.result.ejectAfterMs = 2000;
  locked = drive::reportOf([] {
    drive::Handoff h;
    h.session = 5;
    return h;
  }(), true, locked.result, "sim");
  drive::Report forced = reportFor(drive::End::Button, 512ull * 1024, true);
  forced.result.forced = true;
  forced = drive::reportOf([] {
    drive::Handoff h;
    h.session = 5;
    return h;
  }(), true, forced.result, "sim");
  drive::Handoff lostHandoff;
  lostHandoff.session = 5;
  const Case cases[] = {
      {"ejected", reportFor(drive::End::Eject, 10485760)},
      {"computer_locked", locked},
      {"unplugged", reportFor(drive::End::Unplugged, 3ull << 20, true)},
      {"stopped", forced},
      {"no_computer", reportFor(drive::End::NoHost, 0)},
      {"card_error", reportFor(drive::End::Error, 1ull << 20)},
      {"lost", drive::reportOf(lostHandoff, false, drive::Result(), "sim")},
  };
  for (const Case& c : cases) {
    CHECK(std::strcmp(drive::outcomeName(c.report.outcome), c.name) == 0);
    for (Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
      Rig r(heldAs(o), &store, &storage);
      CHECK(r.app.showDriveResult(c.report) == Refresh::Full);
      CHECK(r.at("screen=drive:result page=1/1 overlay=none"));
      CHECK(logged((std::string("ui: drive result outcome=") + c.name).c_str()));
      renderBoth(r.app, r.t, (std::string(turned(o) ? "turned-" : "") + "drive-result-" + c.name).c_str());
      // Share again from the result.
      const Point b = turned(o) ? kTurnedShareButton : kShareButton;
      CHECK(tapSeen(r, b.x, b.y) == Refresh::None);
      CHECK(r.app.takeDriveRequest());
    }
  }
  // Every result's sentence fits its lines in every font, upright (4) and
  // turned (6), without being cut: no ellipsis.
  const drive::Outcome kOutcomes[] = {drive::Outcome::Ejected,  drive::Outcome::ComputerLocked,
                                      drive::Outcome::Unplugged, drive::Outcome::Stopped,
                                      drive::Outcome::Cancelled, drive::Outcome::NoComputer,
                                      drive::Outcome::Idle,     drive::Outcome::CardError,
                                      drive::Outcome::NoCard,   drive::Outcome::UsbError,
                                      drive::Outcome::Lost};
  for (drive::Outcome o : kOutcomes) {
    for (bool unclean : {false, true}) {
      drive::Report x = reportFor(drive::End::Eject, 1234567890ull);
      x.outcome = o;
      x.unclean = unclean;
      const std::string text = App::driveResultText(x);
      CHECK(!text.empty());
      for (const auto& [w, lines] : {std::pair<int, int>{kScreenW - 32, 4}, {380 - 32, 6}}) {
        const std::vector<std::string> l = wrapLines(fonts::kStandard, text, w, lines);
        const bool fits = !l.empty() && l.back().find("…") == std::string::npos;
        CHECK(fits);
        if (!fits) std::printf("  does not fit in %d lines of %d px: %s\n", lines, w, text.c_str());
      }
    }
  }
  CHECK(App::driveResultText(reportFor(drive::End::Eject, 10485760)) == "Card returned. 10.0 MB written.");
  CHECK(App::driveResultText(reportFor(drive::End::Unplugged, 3ull << 20, true))
            .find("not closed cleanly") != std::string::npos);
}

// The Drive image's own screens: each phase, upright and turned, in the
// font PxOS hands over.
void test_drive_image_screens() {
  CHECK(drive::sizeText(0) == "0 KB");
  CHECK(drive::sizeText(1) == "1 KB");
  CHECK(drive::sizeText(850 * 1024) == "850 KB");
  CHECK(drive::sizeText(10485760) == "10.0 MB");
  CHECK(drive::sizeText(12897484) == "12.3 MB");
  CHECK(drive::sizeText(2040109466ull) == "1.9 GB");
  CHECK(drive::sizeText(31914983424ull) == "29.7 GB");

  drive::ScreenState a, b;
  a.phase = b.phase = drive::Phase::Copying;
  a.writtenBytes = 10485760;
  b.writtenBytes = 10485760 + 4096;  // still "10.0 MB": no redraw
  CHECK(!drive::screenDiffers(a, b));
  b.writtenBytes = 10485760 + 200 * 1024;
  CHECK(drive::screenDiffers(a, b));
  b = a;
  b.notice = drive::Notice::EjectFirst;
  CHECK(drive::screenDiffers(a, b));
  b = a;
  b.phase = drive::Phase::Connected;
  CHECK(drive::screenDiffers(a, b));
  // Counts are not shown while waiting: they do not redraw it.
  a = drive::ScreenState();
  a.phase = drive::Phase::Waiting;
  b = a;
  b.readBytes = 1 << 20;
  CHECK(!drive::screenDiffers(a, b));

  struct Case {
    const char* name;
    drive::ScreenState st;
  };
  auto state = [](drive::Phase p, drive::Notice n = drive::Notice::None, drive::End e = drive::End::None) {
    drive::ScreenState s;
    s.phase = p;
    s.notice = n;
    s.end = e;
    s.readBytes = 1843ull * 1024;
    s.writtenBytes = 12897484;
    return s;
  };
  const Case cases[] = {
      {"opening", state(drive::Phase::Opening)},
      {"waiting", state(drive::Phase::Waiting)},
      {"connected", state(drive::Phase::Connected)},
      {"copying", state(drive::Phase::Copying)},
      {"eject-first", state(drive::Phase::Copying, drive::Notice::EjectFirst)},
      {"ending-eject", state(drive::Phase::Ending, drive::Notice::None, drive::End::Eject)},
      {"ending-error", state(drive::Phase::Ending, drive::Notice::None, drive::End::Error)},
      {"no-handoff", state(drive::Phase::NoHandoff)},
      {"no-pxos", state(drive::Phase::NoPxOS)},
  };
  for (const Case& c : cases) {
    for (Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
      Screen sc;
      Surface s(sc.px.data(), RenderMode::Mono, o);
      drive::drawScreen(s, c.st);
      // Something is drawn below the title row, and nothing runs off the
      // bottom: the last 16 rows stay white.
      int below = 0, bottom = 0;
      for (int y = 60; y < s.height(); ++y)
        for (int x = 0; x < s.width(); ++x) {
          if (s.at(x, y) < 128) {
            ++below;
            if (y >= s.height() - 16) ++bottom;
          }
        }
      CHECK(below > 0 && bottom == 0);
      renderDriveImage(c.st, o, std::string(turned(o) ? "turned-" : "") + c.name);
    }
  }
}

void test_drive() {
  test_drive_refusal_rules();
  test_drive_app();
  test_drive_image_screens();
}

}  // namespace
