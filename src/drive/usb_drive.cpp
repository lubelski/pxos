// Drive mode (usb_drive.h). Device only.
//
// Read in the toolchain's framework (Arduino-ESP32 3.3.11 on ESP-IDF
// 5.5.5): TinyUSB and its MSC class are built into the precompiled
// framework (CONFIG_TINYUSB_ENABLED and CONFIG_TINYUSB_MSC_ENABLED in the
// esp32s3 sdkconfig), and the core compiles USBMSC.cpp and
// esp32-hal-tinyusb.c whatever ARDUINO_USB_MODE is. tinyusb_init() (in
// esp32-hal-tinyusb.c) calls ESP-IDF's usb_new_phy() for the OTG
// controller on the internal PHY, which sets RTC_CNTL_SW_HW_USB_PHY_SEL and
// RTC_CNTL_SW_USB_PHY_SEL (usb_wrap_ll_phy_enable_external in
// hal/esp32s3/include/hal/usb_wrap_ll.h): that is the move from USB
// Serial/JTAG to OTG. Arduino's own way back for a jump to the ROM loader
// (usb_switch_to_cdc_jtag in esp32-hal-tinyusb.c) clears the same bits.
//
// This file uses tinyusb_init() directly, not Arduino's USB object: that
// object's constructor starts an event task at every boot, drive mode or
// not.
//
// CrossPoint (MIT) does the same on the X4 Pro with FreeInk's
// UsbMassStorage library, not vendored here: MSC only while its USB Drive
// screen is open, then a restart. The I/O gate, the error latch, ending on
// a long suspend and the hand-back before the restart follow what it does;
// the code is this project's own.

#include "usb_drive.h"

#include <Arduino.h>
#include <USBMSC.h>
#include <esp32-hal-tinyusb.h>

#include <atomic>
#include <cstdio>
#include <mutex>

#include "esp_attr.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "hal/clk_gate_ll.h"
#include "soc/io_mux_reg.h"
#include "soc/periph_defs.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/usb_serial_jtag_reg.h"

extern "C" esp_err_t deinit_usb_hal();  // esp32-hal-tinyusb.c: usb_del_phy()

#include "../storage/card.h"
#include "../storage/sdmmc_card.h"

namespace usb_drive {

namespace {

constexpr uint32_t kSector = storage::kSectorBytes;
// When the session ends is drive_session.h's. On the unplug rule
// (SessionTiming::goneMs): Arduino starts the OTG core with no VBUS pin, so
// ESP-IDF holds the session valid and TinyUSB never sees a disconnect; a
// pulled cable shows only as a suspend (FreeInk's UsbMassStorage.h says the
// same). A computer suspending an idle drive looks the same, which is why
// it waits 3 s; CrossPoint ends after 2 s.

// The session's record, kept through the restart in RTC memory that no
// boot sets. Raw words with a check, so a power-on's leftovers read as
// nothing.
struct Record {
  uint32_t magic;
  uint32_t check;
  uint8_t end;
  uint8_t hostSetUp;
  uint8_t started;
  uint8_t pad;
  uint32_t seconds;
  uint32_t sectors;
  uint32_t readSectors;
  uint32_t writtenSectors;
  uint32_t readUs;   // time inside card reads
  uint32_t writeUs;  // time inside card writes
  uint32_t errors;
  int32_t lastError;
  uint32_t ejects;    // START STOP UNIT with LoEj and not Start
  uint32_t suspends;  // times the bus was suspended
};
constexpr uint32_t kMagic = 0x44525631;  // "DRV1"
RTC_NOINIT_ATTR Record record;

uint32_t checkOf(const Record& r) {
  const auto* w = reinterpret_cast<const uint32_t*>(&r);
  uint32_t c = 0x9E3779B9;
  for (size_t i = 2; i < sizeof(Record) / 4; ++i) c = (c ^ w[i]) * 16777619u;
  return c ^ r.magic;
}

// The session, shared with TinyUSB's task, which runs the callbacks. The
// callbacks keep no times of their own clock for the poll to compare: they
// count (ioStarted, ioFinished), and Session turns a change into activity
// on the polling task's clock (drive_session.h).
Session session;
uint32_t cardSectors = 0;
uint32_t startedMs = 0;
std::atomic<uint32_t> readSectors{0}, writtenSectors{0}, readUs{0}, writeUs{0}, errors{0}, ejects{0};
std::atomic<uint32_t> ioStarted{0}, ioFinished{0};
std::atomic<int32_t> lastError{0};
std::atomic<bool> ejected{false};
// Card I/O is allowed: false after the eject, the first failed read or
// write, and in finish(). Every read and write holds `io`, so finish()
// waits for one in progress.
std::atomic<bool> accepting{false};
std::atomic<bool> failed{false};
std::mutex io;
bool started = false;
bool mediaHidden = false;
USBMSC* msc = nullptr;

// Counts a read or write as running from its first line, before it waits
// for `io`, to its return, whatever it returns.
struct Counted {
  Counted() { ++ioStarted; }
  ~Counted() { ++ioFinished; }
};

// A failed read or write stops all card I/O until the restart, as
// CrossPoint's does: a card that refuses one may be going, and the
// computer should not go on writing a file system over it.
int32_t refuse() {
  ++errors;
  accepting = false;
  failed = true;
  return -1;
}

int32_t onRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
  const Counted counted;
  std::lock_guard<std::mutex> g(io);
  if (!accepting) return -1;
  // TinyUSB asks for whole sectors from offset 0 when its buffer (4 KB) is
  // a multiple of the sector size, as it is here.
  if (offset != 0 || bufsize % kSector != 0 || bufsize == 0) return refuse();
  const uint32_t count = bufsize / kSector;
  if (lba >= cardSectors || count > cardSectors - lba) return refuse();
  const int64_t t0 = esp_timer_get_time();
  const bool ok = storage::sdmmcRawRead(lba, static_cast<uint8_t*>(buffer), count);
  readUs += static_cast<uint32_t>(esp_timer_get_time() - t0);
  if (!ok) {
    lastError = storage::sdmmcCard().lastError();
    return refuse();
  }
  readSectors += count;
  return static_cast<int32_t>(bufsize);
}

int32_t onWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
  const Counted counted;
  std::lock_guard<std::mutex> g(io);
  if (!accepting) return -1;
  if (offset != 0 || bufsize % kSector != 0 || bufsize == 0) return refuse();
  const uint32_t count = bufsize / kSector;
  if (lba >= cardSectors || count > cardSectors - lba) return refuse();
  const int64_t t0 = esp_timer_get_time();
  const bool ok = storage::sdmmcRawWrite(lba, buffer, count);
  writeUs += static_cast<uint32_t>(esp_timer_get_time() - t0);
  if (!ok) {
    lastError = storage::sdmmcCard().lastError();
    return refuse();
  }
  writtenSectors += count;
  return static_cast<int32_t>(bufsize);
}

bool onStartStop(uint8_t /*powerCondition*/, bool start, bool loadEject) {
  std::lock_guard<std::mutex> g(io);
  if (loadEject && !start) {
    // Every write before it has been waited for (onWrite); none after it
    // reaches the card.
    ++ejects;
    accepting = false;
    ejected = true;
  }
  return true;
}

// Hands the PHY back to USB Serial/JTAG and makes the computer see the
// device leave and come back, as Arduino's usb_switch_to_cdc_jtag() and
// CrossPoint's handoffUsbOtgToSerialJtag() do: stop the OTG controller,
// clear the PHY's selection, hold D- and D+ low, then turn the Serial/JTAG
// pads on. The restart after it starts Serial/JTAG afresh.
void handBack() {
  Serial.end();
  (void)deinit_usb_hal();
  periph_ll_reset(PERIPH_USB_MODULE);
  periph_ll_disable_clk_set_rst(PERIPH_USB_MODULE);
  restoreSerialJtag();
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PHY_SEL | USB_SERIAL_JTAG_USB_PAD_ENABLE);
  pinMode(USB_INT_PHY0_DM_GPIO_NUM, OUTPUT_OPEN_DRAIN);
  pinMode(USB_INT_PHY0_DP_GPIO_NUM, OUTPUT_OPEN_DRAIN);
  digitalWrite(USB_INT_PHY0_DM_GPIO_NUM, LOW);
  digitalWrite(USB_INT_PHY0_DP_GPIO_NUM, LOW);
  delay(20);
  SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);
  delay(20);
}

void saveRecord(End why) {
  record.end = static_cast<uint8_t>(why);
  record.hostSetUp = session.hostSetUp() ? 1 : 0;
  record.started = started ? 1 : 0;
  record.pad = 0;
  record.seconds = elapsedMs(millis(), startedMs) / 1000u;
  record.sectors = cardSectors;
  record.readSectors = readSectors;
  record.writtenSectors = writtenSectors;
  record.readUs = readUs;
  record.writeUs = writeUs;
  record.errors = errors;
  record.lastError = lastError;
  record.ejects = ejects;
  record.suspends = session.suspends();
  record.magic = kMagic;
  record.check = checkOf(record);
}

uint32_t kbps(uint32_t sectors, uint32_t us) {
  if (us == 0) return 0;
  return static_cast<uint32_t>(static_cast<uint64_t>(sectors) * kSector * 1000000ull / 1024ull / us);
}

}  // namespace

bool restoreSerialJtag() {
  if ((REG_READ(RTC_CNTL_USB_CONF_REG) & RTC_CNTL_SW_HW_USB_PHY_SEL) == 0) return false;
  // Back to the reset value: the hardware's choice, which on this chip
  // (no eFuse set) is USB Serial/JTAG. The same bits Arduino's
  // usb_switch_to_cdc_jtag() clears.
  CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG,
                      RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL | RTC_CNTL_USB_PAD_ENABLE);
  return true;
}

bool lastLine(char* out, size_t len) {
  if (record.magic != kMagic || record.check != checkOf(record)) return false;
  const Record r = record;
  const uint32_t readKb = static_cast<uint32_t>(static_cast<uint64_t>(r.readSectors) * kSector / 1024u);
  const uint32_t writeKb = static_cast<uint32_t>(static_cast<uint64_t>(r.writtenSectors) * kSector / 1024u);
  std::snprintf(out, len,
                "ui: drive last end=%s started=%d host=%d seconds=%lu card_mb=%lu read_kb=%lu write_kb=%lu "
                "card_read_ms=%lu card_write_ms=%lu card_read_kbps=%lu card_write_kbps=%lu errors=%lu err=0x%lx "
                "ejects=%lu suspends=%lu",
                endName(static_cast<End>(r.end)), r.started, r.hostSetUp, static_cast<unsigned long>(r.seconds),
                static_cast<unsigned long>(static_cast<uint64_t>(r.sectors) * kSector >> 20),
                static_cast<unsigned long>(readKb), static_cast<unsigned long>(writeKb),
                static_cast<unsigned long>(r.readUs / 1000u), static_cast<unsigned long>(r.writeUs / 1000u),
                static_cast<unsigned long>(kbps(r.readSectors, r.readUs)),
                static_cast<unsigned long>(kbps(r.writtenSectors, r.writeUs)), static_cast<unsigned long>(r.errors),
                static_cast<unsigned long>(r.lastError), static_cast<unsigned long>(r.ejects),
                static_cast<unsigned long>(r.suspends));
  return true;
}

bool openCard(const char*& reason, uint32_t& sectors) {
  sectors = 0;
  if (!storage::sdmmcRawOpen(sectors)) {
    storage::sdmmcCard().end();  // powered off again, as Eject left it
    reason = "no_card";
    return false;
  }
  reason = "none";
  return true;
}

bool start(const Options& options, uint32_t sectors) {
  SessionTiming timing;
  timing.idleMs = options.idleMs;
  timing.noHostMs = options.noHostMs;
  session = Session(timing);
  cardSectors = sectors;
  startedMs = millis();
  session.start(startedMs);
  static USBMSC theMsc;  // made here, so nothing of it runs at boot
  msc = &theMsc;
  msc->vendorID("PxOS");
  msc->productID("microSD card");
  msc->productRevision("1.0");
  msc->onRead(onRead);
  msc->onWrite(onWrite);
  msc->onStartStop(onStartStop);
  msc->isWritable(true);
  msc->mediaPresent(true);
  if (!msc->begin(sectors, kSector)) return false;
  tinyusb_device_config_t config = {};
  config.vid = USB_ESPRESSIF_VID;
  config.pid = 0x0002;  // Arduino's default for a TinyUSB device
  config.product_name = "PxOS Drive";
  config.manufacturer_name = "PxOS";
  config.serial_number = "0";  // not the chip's MAC, which is the default
  config.fw_version = 0x0100;
  config.usb_version = 0x0200;
  config.usb_class = TUSB_CLASS_MISC;
  config.usb_subclass = MISC_SUBCLASS_COMMON;
  config.usb_protocol = MISC_PROTOCOL_IAD;
  config.usb_attributes = TUSB_DESC_CONFIG_ATT_SELF_POWERED;
  config.usb_power_ma = 500;
  config.webusb_enabled = false;
  config.webusb_url = "";
  // The loop that polls is watched from here on: if it ever stops, the task
  // watchdog's panic restarts the chip, and the boot gives the PHY back
  // (restoreSerialJtag), since the X4 Pro has no reset a person can reach.
  esp_task_wdt_add(nullptr);
  accepting = true;
  started = tinyusb_init(&config) == ESP_OK;
  if (!started) accepting = false;
  return started;
}

Progress progress() {
  Progress p;
  p.hostSetUp = session.hostSetUp();
  p.ejected = ejected;
  p.readBytes = static_cast<uint64_t>(readSectors.load()) * kSector;
  p.writtenBytes = static_cast<uint64_t>(writtenSectors.load()) * kSector;
  p.errors = errors;
  return p;
}

End poll(uint32_t nowMs, bool buttonDown) {
  esp_task_wdt_reset();
  if (!started) return End::Error;
  SessionInputs in;
  in.mounted = tud_mounted();
  in.suspended = tud_suspended();
  in.buttonDown = buttonDown;
  in.ejected = ejected;
  in.failed = failed;
  // Finished before started: a read or write that starts between the two
  // loads then counts as running, never as missed.
  in.ioFinished = ioFinished;
  in.ioStarted = ioStarted;
  const End why = session.step(nowMs, in);
  if (session.ejectSeen() && !mediaHidden) {
    mediaHidden = true;
    msc->mediaPresent(false);
  }
  return why;
}

[[noreturn]] void finish(End why) {
  // No read or write is cut. From here a new one is refused (the computer
  // gets an error for it, as for a pulled cable), and taking `io` waits for
  // the one in progress, if any, to finish on the card: at most one 4 KB
  // transfer. Session::step() ends a session while one runs only on a card
  // error or the power button; eject, idle and unplug wait for it.
  accepting = false;
  {
    std::lock_guard<std::mutex> g(io);
    if (msc) msc->mediaPresent(false);
  }
  if (started) {
    tud_disconnect();  // the computer sees the drive go now, not at the reset
    delay(300);
  }
  // Each write was waited for: sdmmc_write_sectors() is believed to return
  // only once the card has left its programming state (not read here in
  // ESP-IDF's source). The card is powered off as Eject leaves it.
  storage::sdmmcCard().end();
  saveRecord(why);
  if (started) {
    handBack();
  } else {
    restoreSerialJtag();
  }
  esp_restart();
  for (;;) {
  }
}

}  // namespace usb_drive
