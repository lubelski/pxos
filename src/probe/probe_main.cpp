// X4 Pro portrait touch probe. Five numbered targets (four corners, then the
// center) on a 480x800 portrait screen. Each accepted tap fills its target
// (solid = hit, checkered = miss), marks where the touch landed, and logs raw
// and mapped coordinates with timing over USB CDC. After the fifth tap the
// screen says whether the FreeInk touch mapping fits, and which swap/flip
// combinations fit all five taps. A bring-up probe, not an application. It
// builds as its own firmware: `pio run -e x4pro-probe` (see docs/build.md).
//
// Touch goes through FreeInk's InputManager GT911 driver. Before begin() the
// probe sets the touch profile to identity (kIdentity) so getTouchPoint()
// returns raw controller values; it then applies the saved FreeInk profile
// itself (probe::rawToPanel, a tested copy of the driver's transform).

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <Wire.h>
#include <XteinkDetect.h>

#include "geometry.h"
#include "render.h"

namespace {

// Pins come from BoardConfig::ACTIVE in begin(); the constructor arguments are
// kept by the SDK only for source compatibility.
EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;

probe::TouchMapping sdkMapping;  // the FreeInk profile, saved before the identity override
int sdkCandidate = -1;           // its index among probe::candidate(), or -1
probe::Session session;
uint32_t sessionNumber = 0;

// A press is accepted only if the finger has been up since the last refresh
// ended, so one contact gives at most one refresh, and a contact that began
// while the panel was refreshing is not accepted.
bool armed = false;
uint32_t pressSeq = 0;
uint32_t lastHeartbeatMs = 0;
uint32_t refreshCount = 0;

constexpr uint32_t kPollMs = 5;
constexpr uint32_t kHeartbeatMs = 10000;

probe::TouchMapping fromProfile(const BoardConfig::TouchConfig& t) {
  return {t.swapXY, t.flipX, t.flipY, t.rawMinX, t.rawMaxX, t.rawMinY, t.rawMaxY};
}

void installIdentityMapping() {
  auto& t = BoardConfig::ACTIVE.touch;
  t.swapXY = probe::kIdentity.swapXY;
  t.flipX = probe::kIdentity.flipX;
  t.flipY = probe::kIdentity.flipY;
  t.rawMinX = probe::kIdentity.rawMinX;
  t.rawMaxX = probe::kIdentity.rawMaxX;
  t.rawMinY = probe::kIdentity.rawMinY;
  t.rawMaxY = probe::kIdentity.rawMaxY;
}

void maskNames(uint8_t mask, char* out, size_t len) {
  out[0] = '\0';
  for (int i = 0; i < probe::kCandidateCount; ++i) {
    if (!(mask & (1u << i))) continue;
    char code[4];
    probe::candidateCode(i, code);
    if (out[0]) strlcat(out, ",", len);
    strlcat(out, code, len);
  }
  if (!out[0]) strlcpy(out, "none", len);
}

// Draws the session and refreshes the panel. Returns the refresh call's
// duration: the time until the controller reports done, not the time until
// the change is visible.
uint32_t show(EInkDisplay::RefreshMode mode) {
  probe::Canvas canvas(display.getFrameBuffer(), display.getDisplayWidthBytes());
  probe::renderSession(canvas, session, sdkCandidate);
  const uint32_t start = millis();
  display.displayBuffer(mode);
  ++refreshCount;
  return millis() - start;
}

void startSession(const char* why) {
  session = probe::Session{};
  ++sessionNumber;
  const uint32_t t0 = millis();
  const uint32_t refreshMs = show(EInkDisplay::FULL_REFRESH);
  armed = false;
  Serial.printf("probe: session n=%lu why=%s t=%lu refresh=full refresh_call_ms=%lu\n",
                static_cast<unsigned long>(sessionNumber), why, static_cast<unsigned long>(t0),
                static_cast<unsigned long>(refreshMs));
}

void logSummary() {
  char fits[48];
  maskNames(session.candidateMask, fits, sizeof(fits));
  const bool sdkFits = sdkCandidate >= 0 && (session.candidateMask & (1u << sdkCandidate));
  Serial.printf(
      "probe: summary n=%lu hits=%d/%d sdk_fits=%d fits=%s raw_x=%d..%d raw_y=%d..%d\n",
      static_cast<unsigned long>(sessionNumber), session.hits(), probe::kTargetCount, sdkFits ? 1 : 0, fits,
      session.rawMin.x, session.rawMax.x, session.rawMin.y, session.rawMax.y);
}

void onAcceptedPress(uint32_t downMs, probe::Point raw, uint8_t contacts) {
  if (session.complete()) {
    startSession("tap_after_done");
    return;
  }
  const int i = probe::recordTap(session, raw, sdkMapping);
  const probe::Tap& tap = session.taps[i];
  const probe::Point panel = probe::rawToPanel(raw, sdkMapping);

  // Render and refresh first, log after: a USB host that is attached but not
  // reading can hold a print for up to 100 ms.
  const uint32_t refreshStart = millis();
  const uint32_t refreshMs = show(EInkDisplay::FAST_REFRESH);
  armed = false;

  char fits[48];
  maskNames(session.candidateMask, fits, sizeof(fits));
  Serial.printf(
      "probe: tap n=%lu seq=%lu expect=%d raw=%d,%d panel=%d,%d portrait=%d,%d hit=%d result=%s contacts=%u "
      "fits=%s down_ms=%lu down_to_refresh_ms=%lu refresh_call_ms=%lu\n",
      static_cast<unsigned long>(sessionNumber), static_cast<unsigned long>(pressSeq), i + 1, raw.x, raw.y, panel.x,
      panel.y, tap.portrait.x, tap.portrait.y, tap.hitTarget + 1,
      session.results[i] == probe::Result::Hit ? "hit" : "miss", contacts, fits, static_cast<unsigned long>(downMs),
      static_cast<unsigned long>(refreshStart - downMs), static_cast<unsigned long>(refreshMs));
  if (session.complete()) logSummary();
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);

  // X4 Pro batches carry SSD1677, UC8179, or UC8279 controllers. The probe
  // promotes ACTIVE.displayController before begin() picks the driver.
  const bool promoted = freeink::applyXteinkDisplayController();
  display.begin();

  sdkMapping = fromProfile(BoardConfig::ACTIVE.touch);
  sdkCandidate = probe::candidateIndexOf(sdkMapping);
  installIdentityMapping();
  input.begin();

  // Report whether a GT911 answers at either address. An ACK probe only.
  int gt911 = 0;
  for (uint8_t a : {BoardConfig::ACTIVE.touch.i2cAddress, BoardConfig::ACTIVE.touch.i2cAddressAlt}) {
    if (a == 0) continue;
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      gt911 = a;
      break;
    }
  }

  char code[4] = "?";
  if (sdkCandidate >= 0) probe::candidateCode(sdkCandidate, code);
  Serial.printf("probe: boot board=%s controller=%u promoted=%d panel=%ux%u portrait=%dx%d\n",
                BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
                promoted ? 1 : 0, display.getDisplayWidth(), display.getDisplayHeight(), probe::kPortraitW,
                probe::kPortraitH);
  Serial.printf(
      "probe: touch gt911_ack=0x%02x sdk_map=%s swap=%d flipx=%d flipy=%d x=%u..%u y=%u..%u matches_de19f15=%d "
      "input=raw_identity poll_ms=%lu\n",
      gt911, code, sdkMapping.swapXY, sdkMapping.flipX, sdkMapping.flipY, sdkMapping.rawMinX, sdkMapping.rawMaxX,
      sdkMapping.rawMinY, sdkMapping.rawMaxY, sdkMapping == probe::kSdkX4Pro ? 1 : 0,
      static_cast<unsigned long>(kPollMs));

  startSession("boot");
}

void loop() {
  input.update();
  const uint32_t now = millis();

  if (input.wasHomeKeyTapped()) {
    Serial.printf("probe: home t=%lu\n", static_cast<unsigned long>(now));
    startSession("home_key");
    return;
  }

  if (input.wasTouchPressed()) {
    ++pressSeq;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const uint8_t contacts = input.getTouchSnapshot().reportedCount;
    const probe::Point raw = {p.x, p.y};
    if (armed) {
      onAcceptedPress(now, raw, contacts);
    } else {
      Serial.printf("probe: ignored seq=%lu reason=not_released_since_refresh raw=%d,%d t=%lu\n",
                    static_cast<unsigned long>(pressSeq), raw.x, raw.y, static_cast<unsigned long>(now));
    }
  }

  if (input.wasTouchReleased()) {
    // pollGt911 only clears `valid` on release, so x/y still hold the last
    // sample of the contact.
    const InputManager::TouchPoint last = input.getTouchPoint();
    Serial.printf("probe: up seq=%lu t=%lu held_ms=%lu last_raw=%u,%u\n", static_cast<unsigned long>(pressSeq),
                  static_cast<unsigned long>(now), input.lastTouchHeldMs(), last.x, last.y);
  }

  if (!input.isTouchPressed()) armed = true;

  if (now - lastHeartbeatMs >= kHeartbeatMs) {
    lastHeartbeatMs = now;
    Serial.printf("probe: alive t=%lu presses=%lu refreshes=%lu next=%d\n", static_cast<unsigned long>(now),
                  static_cast<unsigned long>(pressSeq), static_cast<unsigned long>(refreshCount), session.next + 1);
  }

  delay(kPollMs);
}
