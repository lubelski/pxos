// The Drive image (docs/drive.md): the microSD card shared with a computer
// as a USB drive. A firmware image of its own, env x4pro-drive, flashed in
// the second app slot (app1) beside PxOS in app0, so that PxOS's image
// carries none of TinyUSB's buffers (32 KB of internal RAM at every boot
// when it was linked in, the drive mode probe found).
//
// PxOS's Drive app checks, saves everything, writes a handoff record in
// NVS, sets the boot partition to app1 and restarts (src/main.cpp). This
// image then:
//   1. sets the boot partition back to app0 before anything else, so any
//      reset, crash, watchdog or power loss from here lands in PxOS;
//   2. reads the handoff (drive/drive_records.h): PxOS's session number,
//      and how PxOS was held and its font, for its screens;
//   3. opens the card as raw sectors, reads the volume's clean mark, moves
//      the USB PHY to OTG and shows the card as a USB drive
//      (drive/usb_drive.h), with its own screens (drive/drive_screens.h);
//   4. when the session ends (drive/drive_session.h), lets the computer see
//      the drive go, reads the clean mark again, writes a result record in
//      NVS, gives the PHY back to USB Serial/JTAG and restarts into PxOS,
//      which shows how the share went.
// The serial log names this build ("drive: boot build=...") until the PHY
// moves; the result record carries it too, and PxOS logs it.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Preferences.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>  // X4_BUILD_ID: generated at build time (scripts/pio_build_id.py)

#include <cstdarg>
#include <cstdio>

#include "esp_heap_caps.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"

#include "../drive/drive_records.h"
#include "../drive/drive_screens.h"
#include "../drive/drive_session.h"
#include "../drive/fat_volume.h"
#include "../drive/usb_drive.h"
#include "../ui/fonts.h"
#include "../ui/gfx.h"
#include "../ui/settings.h"

// The Drive image's identity, right after ESP-IDF's app description in the
// image file (drive_records.h, kImageIdOffset), where PxOS reads it before
// restarting into app1. setup() reads it too, which keeps the linker from
// dropping it.
extern "C" {
__attribute__((section(".rodata_custom_desc"), used)) const drive::ImageIdBytes kDriveImageId = {
    "PXOSDRV", drive::kRecordFormat, X4_BUILD_ID, {}};
}

namespace {

EInkDisplay display(-1, -1, -1, -1, -1, -1);
Preferences nvs;
uint8_t* tones = nullptr;
ui::Orientation held = ui::Orientation::Upright;
bool nvsOpen = false;

// Lines on USB Serial/JTAG while it is there. Never waits on the port: a
// computer that is not reading drops them.
void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logf(const char* fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0) Serial.write(reinterpret_cast<const uint8_t*>(buf), std::min<size_t>(n, sizeof(buf) - 1));
}

bool powerButtonDown() {
  const BoardConfig::InputPins& in = BoardConfig::ACTIVE.input;
  if (in.power < 0) return false;
  return digitalRead(in.power) == (in.powerActiveHigh ? HIGH : LOW);
}

void show(const drive::ScreenState& st, bool full) {
  if (!tones) return;
  ui::Surface s(tones, ui::RenderMode::Mono, held);
  drive::drawScreen(s, st);
  ui::presentMono(s, display.getFrameBuffer(), display.getDisplayWidthBytes());
  display.displayBuffer(full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH);
  logf("drive: shown phase=%s notice=%d full=%d\n", drive::phaseName(st.phase), static_cast<int>(st.notice),
       full ? 1 : 0);
}

drive::FatState fatState() {
  static uint8_t sector[512];
  return drive::fatVolumeState([](uint32_t lba, uint8_t* out) { return usb_drive::readSector(lba, out); }, sector);
}

// The result to NVS, the last screen, and back to PxOS. Does not return.
[[noreturn]] void finish(drive::Result& r, uint32_t startedMs) {
  r.seconds = drive::elapsedMs(millis(), startedMs) / 1000u;
  uint8_t bytes[drive::kResultBytes];
  drive::encodeResult(r, bytes);
  const size_t put = nvsOpen ? nvs.putBytes(drive::kResultKey, bytes, sizeof(bytes)) : 0;
  nvs.end();
  logf("drive: end end=%s started=%d host=%d forced=%d seconds=%lu read_kb=%llu write_kb=%llu errors=%lu "
       "fat_before=%s fat_after=%s result=%d\n",
       drive::endName(r.end), r.started ? 1 : 0, r.hostSetUp ? 1 : 0, r.forced ? 1 : 0,
       static_cast<unsigned long>(r.seconds), static_cast<unsigned long long>(r.readBytes / 1024),
       static_cast<unsigned long long>(r.writtenBytes / 1024), static_cast<unsigned long>(r.errors),
       drive::fatStateName(r.fatBefore), drive::fatStateName(r.fatAfter), put == sizeof(bytes) ? 1 : 0);
  drive::ScreenState st;
  st.phase = drive::Phase::Ending;
  st.end = r.end;
  st.readBytes = r.readBytes;
  st.writtenBytes = r.writtenBytes;
  show(st, false);
  Serial.flush();
  delay(100);
  usb_drive::handBackAndRestart();
}

}  // namespace

void setup() {
  const bool phyRestored = usb_drive::restoreSerialJtag();
  // PxOS starts next, whatever happens from here: a reset, a crash, the
  // watchdog, a power loss.
  const esp_partition_t* pxos =
      esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  const esp_err_t back = pxos ? esp_ota_set_boot_partition(pxos) : ESP_ERR_NOT_FOUND;
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  const esp_partition_t* running = esp_ota_get_running_partition();
  logf("drive: boot build=\"%s\" image=%s format=%lu app=%s phy_restored=%d boot_back=0x%x\n", X4_BUILD_ID,
       kDriveImageId.magic, static_cast<unsigned long>(kDriveImageId.format), running ? running->label : "unknown",
       phyRestored ? 1 : 0, static_cast<unsigned>(back));

  nvsOpen = nvs.begin(drive::kNvsNamespace, false);
  drive::Handoff h;
  bool handed = false;
  {
    uint8_t bytes[drive::kHandoffBytes];
    const size_t len = nvsOpen ? nvs.getBytesLength(drive::kHandoffKey) : 0;
    handed = len == sizeof(bytes) && nvs.getBytes(drive::kHandoffKey, bytes, len) == len &&
             drive::decodeHandoff(bytes, len, h);
  }
  if (handed) {
    if (h.orientation < ui::kOrientationCount) held = static_cast<ui::Orientation>(h.orientation);
    if (h.fontFamily < ui::kFontFamilyCount) ui::fonts::useFamily(static_cast<ui::FontFamily>(h.fontFamily));
  }
  logf("drive: handoff found=%d session=%lu pxos=\"%s\" held=%d font=%d\n", handed ? 1 : 0,
       static_cast<unsigned long>(h.session), h.build, static_cast<int>(h.orientation), static_cast<int>(h.fontFamily));

  freeink::applyXteinkDisplayController();
  display.begin();
  const BoardConfig::InputPins& in = BoardConfig::ACTIVE.input;
  if (in.power >= 0) pinMode(in.power, in.powerActiveHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
  tones = static_cast<uint8_t*>(
      heap_caps_malloc(static_cast<size_t>(ui::kScreenW) * ui::kScreenH, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

  drive::ScreenState st;
  if (back != ESP_OK) {
    // PxOS could not be made the boot partition: a restart would come back
    // here. Say so and stay; the serial port is still there to flash.
    st.phase = drive::Phase::NoPxOS;
    show(st, true);
    for (;;) delay(1000);
  }
  if (!handed) {
    st.phase = drive::Phase::NoHandoff;
    show(st, true);
    delay(3000);
    nvs.end();
    esp_restart();
  }
  // The handoff stays in NVS: PxOS removes it with the result, and a
  // handoff with no result of its session tells PxOS this image stopped
  // without finishing (a power loss, a crash).
  const uint32_t startedMs = millis();
  st.phase = drive::Phase::Opening;
  show(st, true);

  drive::Result r;
  r.session = h.session;
  drive::copyBuild(r.build, kDriveImageId.build);
  uint32_t sectors = 0;
  if (!usb_drive::openCard(sectors)) {
    r.end = drive::End::NoCard;
    r.lastError = usb_drive::cardError();
    finish(r, startedMs);
  }
  r.cardBytes = static_cast<uint64_t>(sectors) * 512u;
  r.fatBefore = fatState();

  drive::SessionTiming timing;
  timing.noHostMs = static_cast<uint32_t>(h.noHostS) * 1000u;
  logf("drive: start card_mb=%lu no_host_s=%u fat=%s\n", static_cast<unsigned long>(r.cardBytes >> 20),
       static_cast<unsigned>(h.noHostS), drive::fatStateName(r.fatBefore));
  // The last lines the port carries: from here the PHY is the drive's.
  Serial.flush();
  delay(100);
  if (!usb_drive::start(timing, sectors)) {
    r.end = drive::End::Usb;
    finish(r, startedMs);
  }
  r.started = true;

  st.phase = drive::Phase::Waiting;
  st.noHostMinutes = (h.noHostS + 59) / 60;
  show(st, false);
  uint32_t lastDrawMs = millis(), lastActiveMs = 0;
  drive::End why;
  while ((why = usb_drive::poll(millis(), powerButtonDown())) == drive::End::None) {
    const uint32_t now = millis();
    const drive::Session& s = usb_drive::session();
    if (s.active()) lastActiveMs = now;
    const usb_drive::Progress p = usb_drive::progress();
    drive::ScreenState next = st;
    next.phase = !s.hostSetUp() ? drive::Phase::Waiting
                 : lastActiveMs != 0 && drive::elapsedMs(now, lastActiveMs) < 1500 ? drive::Phase::Copying
                                                                                  : drive::Phase::Connected;
    next.notice = s.notice(now);
    next.readBytes = p.readBytes;
    next.writtenBytes = p.writtenBytes;
    // A new phase or notice at once; a new count at most every 2 s, so the
    // panel is not refreshing all through a copy.
    const bool changed = next.phase != st.phase || next.notice != st.notice;
    if (drive::screenDiffers(next, st) && (changed || drive::elapsedMs(now, lastDrawMs) >= 2000)) {
      show(next, false);
      st = next;
      lastDrawMs = millis();
    }
    delay(20);
  }
  usb_drive::stop();
  const drive::Session& s = usb_drive::session();
  const usb_drive::Progress p = usb_drive::progress();
  r.end = why;
  r.hostSetUp = s.hostSetUp();
  r.forced = s.forced();
  r.ejectAfterMs = s.ejectAfterHostMs();
  r.readBytes = p.readBytes;
  r.writtenBytes = p.writtenBytes;
  r.readMs = p.readMs;
  r.writeMs = p.writeMs;
  r.errors = p.errors;
  r.lastError = p.lastError;
  r.ejects = static_cast<uint16_t>(p.ejects > 0xFFFF ? 0xFFFF : p.ejects);
  r.suspends = static_cast<uint16_t>(s.suspends() > 0xFFFF ? 0xFFFF : s.suspends());
  // After a card error, no more reads: the card may be going.
  r.fatAfter = why == drive::End::Error ? drive::FatState::Unknown : fatState();
  finish(r, startedMs);
}

void loop() {}
