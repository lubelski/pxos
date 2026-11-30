// X4 Pro storage and clock probe: scan and write timing on littlefs and the
// card, crash safety of saves under resets, and the clock chip. A measurement
// firmware, not an application. It builds as its own env, x4pro-storage-probe
// (see docs/storage-probe.md); the screen, commands and tests are pure C++
// in probe_app.cpp, store_tests.cpp, fat_check.cpp and rtc.cpp.
//
// This file is the device side of sprobe::Device:
//   - littlefs in a scratch area at the end of app0, mounted by offset and
//     size through esp_littlefs's VFS (probe_app.h has the range). It is
//     refused unless the probe runs from app1 and app0 is where the OEM
//     table puts it, so on the organizer's layout (partitions.csv) it is
//     always refused: the card and clock tests still run.
//   - The card through the organizer's own driver (src/storage/): Card::check()
//     to power and mount it, then FatFs calls on paths the driver builds and
//     checks (sdmmcFatPath), inside /x4-pro-organizer/probe only.
//   - The clock chip over Wire, which FreeInk's InputManager has already
//     started on the touch bus.
//   - NVS namespace "sprobe" for the crash test's counter and the clock's
//     reset check.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <Preferences.h>
#include <Wire.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>  // X4_BUILD_ID: generated at build time

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "esp_littlefs.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "ff.h"

#include "probe/geometry.h"
#include "storage/card.h"
#include "storage/sdmmc_card.h"
#include "storage_probe/probe_app.h"

namespace {

using sprobe::kApp0Offset;
using sprobe::kApp0Size;
using sprobe::kApp1Offset;
using sprobe::kScratchOffset;
using sprobe::kScratchSize;

EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;
Preferences nvs;
sprobe::Probe* app = nullptr;

constexpr const char* kLfsBase = "/sprobe";
// The probe's own folder on the card, inside the project's folder.
constexpr const char* kProbeFolder = "/x4-pro-organizer/probe";
constexpr uint32_t kPollMs = 5;

// "ui: sd ..." from storage::Card becomes "sprobe: sd ...".
void cardLog(const char* line) {
  if (std::strncmp(line, "ui: ", 4) == 0) line += 4;
  Serial.printf("sprobe: %s\n", line);
}
storage::Card card(storage::sdmmcCard(), cardLog);

// ---- littlefs in the scratch area -------------------------------------------------

class LfsVolume : public sprobe::Volume {
 public:
  // Checks where the probe runs and where app0 is, and builds the scratch
  // area's partition record from app0's. Nothing is written here.
  sprobe::ScratchState prepare() {
    sprobe::ScratchState s;
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* app0 =
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    // The table first: on the organizer's layout (partitions.csv since the
    // repartition) app0 is 2 MB and the scratch range lies in app1 and the
    // data partition, so the probe refuses it there whatever slot it runs from.
    if (!app0 || app0->address != kApp0Offset || app0->size != kApp0Size) {
      s.reason = "app0_not_as_expected";
    } else if (!running || running->address != kApp1Offset) {
      s.reason = "not_running_from_app1";
    } else if (app0->encrypted) {
      s.reason = "app0_encrypted";
    } else {
      part_ = *app0;
      part_.type = ESP_PARTITION_TYPE_DATA;
      part_.subtype = ESP_PARTITION_SUBTYPE_DATA_LITTLEFS;
      part_.address = kScratchOffset;
      part_.size = kScratchSize;
      part_.readonly = false;
      std::snprintf(part_.label, sizeof(part_.label), "sprobe");
      s.allowed = true;
    }
    allowed_ = s.allowed;
    return s;
  }

  bool format() {
    if (!allowed_) return false;
    unmount();
    const uint32_t t0 = millis();
    const esp_err_t e = esp_littlefs_format_partition(&part_);
    err_ = e;
    Serial.printf("sprobe: lfs format offset=0x%06lx size=0x%06lx ok=%d err=0x%x ms=%lu\n",
                  static_cast<unsigned long>(part_.address), static_cast<unsigned long>(part_.size), e == ESP_OK ? 1 : 0,
                  static_cast<unsigned>(e), static_cast<unsigned long>(millis() - t0));
    return e == ESP_OK;
  }

  const char* name() const override { return "lfs"; }

  bool mount() override {
    if (!allowed_) {
      err_ = EPERM;
      return false;
    }
    if (mounted_) return true;
    esp_vfs_littlefs_conf_t conf = {};
    conf.base_path = kLfsBase;
    conf.partition_label = nullptr;
    conf.partition = &part_;
    conf.format_if_mount_failed = 0;  // a failed mount is reported, never formatted here
    conf.read_only = 0;
    conf.dont_mount = 0;
    conf.grow_on_mount = 0;
    const esp_err_t e = esp_vfs_littlefs_register(&conf);
    mounted_ = e == ESP_OK;
    err_ = mounted_ ? 0 : e;
    return mounted_;
  }

  void unmount() override {
    if (!mounted_) return;
    esp_vfs_littlefs_unregister_partition(&part_);
    mounted_ = false;
  }

  bool mounted() const override { return mounted_; }

  bool makeDir(const char* rel) override {
    char p[96];
    if (!path(rel, p, sizeof(p))) return false;
    struct stat st;
    if (::stat(p, &st) == 0) return S_ISDIR(st.st_mode);
    return ok(::mkdir(p, 0755) == 0);
  }

  bool removeDir(const char* rel) override {
    char p[96];
    return path(rel, p, sizeof(p)) && ok(::rmdir(p) == 0);
  }

  bool writeFile(const char* rel, const uint8_t* data, size_t len) override {
    char p[96];
    if (!path(rel, p, sizeof(p))) return false;
    const int fd = ::open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return ok(false);
    const ssize_t n = len ? ::write(fd, data, len) : 0;
    bool good = n == static_cast<ssize_t>(len);
    good = ::fsync(fd) == 0 && good;
    good = ::close(fd) == 0 && good;
    return ok(good);
  }

  long readFile(const char* rel, uint8_t* buf, size_t cap, long& size) override {
    char p[96];
    size = -1;
    if (!path(rel, p, sizeof(p))) return -1;
    const int fd = ::open(p, O_RDONLY);
    if (fd < 0) {
      ok(false);
      return -1;
    }
    struct stat st;
    if (::fstat(fd, &st) == 0) size = static_cast<long>(st.st_size);
    size_t got = 0;
    while (got < cap) {
      const ssize_t n = ::read(fd, buf + got, cap - got);
      if (n <= 0) break;
      got += static_cast<size_t>(n);
    }
    ::close(fd);
    return static_cast<long>(got);
  }

  bool exists(const char* rel) override {
    char p[96];
    struct stat st;
    return path(rel, p, sizeof(p)) && ::stat(p, &st) == 0;
  }

  bool list(const char* rel, std::vector<std::string>& names) override {
    names.clear();
    char p[96];
    if (!path(rel, p, sizeof(p))) return false;
    DIR* d = ::opendir(p);
    if (!d) return ok(false);
    for (struct dirent* e; (e = ::readdir(d)) != nullptr;) {
      if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
      names.emplace_back(e->d_name);
    }
    ::closedir(d);
    return true;
  }

  bool rename(const char* from, const char* to) override {
    char a[96], b[96];
    return path(from, a, sizeof(a)) && path(to, b, sizeof(b)) && ok(::rename(a, b) == 0);
  }
  // littlefs's lfs_rename replaces an existing file in one commit.
  bool renameReplaces() const override { return true; }

  bool removeFile(const char* rel) override {
    char p[96];
    return path(rel, p, sizeof(p)) && ok(::unlink(p) == 0);
  }

  bool space(uint64_t& used, uint64_t& total) override {
    size_t t = 0, u = 0;
    if (!mounted_ || esp_littlefs_partition_info(&part_, &t, &u) != ESP_OK) return false;
    used = u;
    total = t;
    return true;
  }

  int lastError() const override { return err_; }

 private:
  bool path(const char* rel, char* out, size_t len) {
    if (!mounted_ || !sprobe::relativePathOk(rel)) return false;
    const int n = rel[0] ? std::snprintf(out, len, "%s/%s", kLfsBase, rel) : std::snprintf(out, len, "%s", kLfsBase);
    return n > 0 && static_cast<size_t>(n) < len;
  }
  bool ok(bool good) {
    err_ = good ? 0 : errno;
    return good;
  }

  esp_partition_t part_ = {};
  bool allowed_ = false;
  bool mounted_ = false;
  int err_ = 0;
};

// ---- The card's FAT, in /x4-pro-organizer/probe -----------------------------------

class CardVolume : public sprobe::Volume {
 public:
  const char* name() const override { return "card"; }

  // Card::check() powers the slot, mounts the card if it can and logs the
  // "sprobe: sd" line. It never formats.
  bool mount() override {
    card.check();
    mounted_ = card.status().mounted;
    if (mounted_) {
      storage::CardDriver& d = storage::sdmmcCard();
      if (!d.makeFolder(storage::kCardFolder) || !d.makeFolder(kProbeFolder)) {
        err_ = d.lastError();
        Serial.printf("sprobe: card folder ok=0 err=0x%x\n", static_cast<unsigned>(err_));
      }
    }
    return mounted_;
  }

  void unmount() override {
    storage::sdmmcCard().end();
    mounted_ = false;
  }

  bool mounted() const override { return mounted_; }

  bool makeDir(const char* rel) override {
    char p[128];
    if (!path(rel, p, sizeof(p))) return false;
    FILINFO info;
    FRESULT r = f_stat(p, &info);
    if (r == FR_OK) return (info.fattrib & AM_DIR) != 0;
    return ok(f_mkdir(p));
  }

  bool removeDir(const char* rel) override {
    char p[128];
    return path(rel, p, sizeof(p)) && ok(f_unlink(p));
  }

  bool writeFile(const char* rel, const uint8_t* data, size_t len) override {
    char p[128];
    if (!path(rel, p, sizeof(p)) || len > sizeof(io_)) return false;
    FRESULT r = f_open(&file_, p, FA_WRITE | FA_CREATE_ALWAYS);
    if (r != FR_OK) return ok(r);
    std::memcpy(io_, data, len);  // a DMA-capable, word-aligned copy
    UINT written = 0;
    r = f_write(&file_, io_, static_cast<UINT>(len), &written);
    if (r == FR_OK && written != len) r = FR_DENIED;  // the volume is full
    if (r == FR_OK) r = f_sync(&file_);
    const FRESULT c = f_close(&file_);
    return ok(r != FR_OK ? r : c);
  }

  long readFile(const char* rel, uint8_t* buf, size_t cap, long& size) override {
    char p[128];
    size = -1;
    if (!path(rel, p, sizeof(p))) return -1;
    FRESULT r = f_open(&file_, p, FA_READ);
    if (r != FR_OK) {
      ok(r);
      return -1;
    }
    size = static_cast<long>(f_size(&file_));
    const size_t want = cap < sizeof(io_) ? cap : sizeof(io_);
    UINT got = 0;
    r = f_read(&file_, io_, static_cast<UINT>(want), &got);
    f_close(&file_);
    ok(r);
    std::memcpy(buf, io_, got);
    return r == FR_OK ? static_cast<long>(got) : -1;
  }

  bool exists(const char* rel) override {
    char p[128];
    FILINFO info;
    return path(rel, p, sizeof(p)) && f_stat(p, &info) == FR_OK;
  }

  bool list(const char* rel, std::vector<std::string>& names) override {
    names.clear();
    char p[128];
    if (!path(rel, p, sizeof(p))) return false;
    FRESULT r = f_opendir(&dir_, p);
    if (r != FR_OK) return ok(r);
    FILINFO info;
    while ((r = f_readdir(&dir_, &info)) == FR_OK && info.fname[0] != '\0') names.emplace_back(info.fname);
    f_closedir(&dir_);
    return ok(r);
  }

  // FatFs's f_rename returns FR_EXIST when `to` exists; it never replaces.
  bool rename(const char* from, const char* to) override {
    char a[128], b[128];
    return path(from, a, sizeof(a)) && path(to, b, sizeof(b)) && ok(f_rename(a, b));
  }
  bool renameReplaces() const override { return false; }

  bool removeFile(const char* rel) override {
    char p[128];
    return path(rel, p, sizeof(p)) && ok(f_unlink(p));
  }

  bool space(uint64_t& used, uint64_t& total) override {
    char p[128];
    if (!path("", p, sizeof(p))) return false;
    DWORD freeClusters = 0;
    FATFS* fs = nullptr;
    if (!ok(f_getfree(p, &freeClusters, &fs)) || !fs) return false;
#if FF_MAX_SS != FF_MIN_SS
    const uint64_t sector = fs->ssize;
#else
    const uint64_t sector = FF_MAX_SS;
#endif
    const uint64_t cluster = static_cast<uint64_t>(fs->csize) * sector;
    total = static_cast<uint64_t>(fs->n_fatent - 2) * cluster;
    used = total - static_cast<uint64_t>(freeClusters) * cluster;
    return true;
  }

  int lastError() const override { return err_; }

 private:
  // The FatFs path of a path in the probe's folder. sdmmcFatPath() applies
  // the driver's own rule (inside /x4-pro-organizer, no "..") on top.
  bool path(const char* rel, char* out, size_t len) {
    if (!mounted_ || !sprobe::relativePathOk(rel)) return false;
    char full[96];
    const int n = rel[0] ? std::snprintf(full, sizeof(full), "%s/%s", kProbeFolder, rel)
                         : std::snprintf(full, sizeof(full), "%s", kProbeFolder);
    return n > 0 && static_cast<size_t>(n) < sizeof(full) && storage::sdmmcFatPath(full, out, len);
  }
  bool ok(FRESULT r) {
    err_ = static_cast<int>(r);
    return r == FR_OK;
  }

  bool mounted_ = false;
  int err_ = 0;
  // Static storage: FatFs's file and folder objects, and a word-aligned
  // buffer in internal RAM for the SDMMC DMA.
  FIL file_ = {};
  FF_DIR dir_ = {};
  alignas(4) uint8_t io_[sprobe::kRecordMax] = {};
};

LfsVolume lfsVolume;
CardVolume cardVolume;
sprobe::ScratchState scratchState;

const char* resetReasonText() {
  static char text[24];
  const char* n;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
      n = "poweron";
      break;
    case ESP_RST_EXT:
      n = "external";
      break;
    case ESP_RST_SW:
      n = "software";
      break;
    case ESP_RST_PANIC:
      n = "panic";
      break;
    case ESP_RST_INT_WDT:
      n = "int_wdt";
      break;
    case ESP_RST_TASK_WDT:
      n = "task_wdt";
      break;
    case ESP_RST_WDT:
      n = "wdt";
      break;
    case ESP_RST_DEEPSLEEP:
      n = "deepsleep";
      break;
    case ESP_RST_BROWNOUT:
      n = "brownout";
      break;
    case ESP_RST_USB:
      n = "usb";
      break;
    case ESP_RST_JTAG:
      n = "jtag";
      break;
    default:
      n = "other";
      break;
  }
  // The ROM's own code tells a USB chip reset (21) from a core reset.
  std::snprintf(text, sizeof(text), "%s/%d", n, static_cast<int>(esp_rom_get_reset_reason(0)));
  return text;
}

class FirmwareDevice : public sprobe::Device {
 public:
  uint64_t nowUs() override { return static_cast<uint64_t>(esp_timer_get_time()); }
  void log(const char* line) override { Serial.printf("%s\n", line); }
  uint32_t nowMs() override { return millis(); }
  uint8_t* frameBuffer() override { return display.getFrameBuffer(); }
  int widthBytes() override { return display.getDisplayWidthBytes(); }
  void refresh(bool full) override {
    const uint32_t t0 = millis();
    display.displayBuffer(full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH);
    Serial.printf("sprobe: refresh kind=%s call_ms=%lu\n", full ? "full" : "fast",
                  static_cast<unsigned long>(millis() - t0));
  }

  sprobe::Volume& lfs() override { return lfsVolume; }
  sprobe::Volume& card() override { return cardVolume; }
  sprobe::ScratchState scratch() override { return scratchState; }
  bool formatLfs() override { return lfsVolume.format(); }
  const storage::CardStatus& cardStatus() override { return ::card.status(); }
  bool readCardSector(uint32_t lba, uint8_t* out) override {
    return cardVolume.mounted() && storage::sdmmcCard().readSector(lba, out);
  }

  bool nvsGet(const char* key, uint32_t& value) override {
    if (!nvs.isKey(key)) return false;
    value = nvs.getUInt(key, 0);
    return true;
  }
  bool nvsSet(const char* key, uint32_t value) override { return nvs.putUInt(key, value) == sizeof(uint32_t); }
  void nvsErase(const char* key) override {
    if (nvs.isKey(key)) nvs.remove(key);
  }

  bool i2cProbe(uint8_t addr) override {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
  }
  bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) override {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    const size_t got = Wire.requestFrom(addr, static_cast<uint8_t>(n), static_cast<uint8_t>(true));
    if (got != n) {
      while (Wire.available()) Wire.read();
      return false;
    }
    for (size_t i = 0; i < n; ++i) buf[i] = static_cast<uint8_t>(Wire.read());
    return true;
  }
  bool i2cWrite(uint8_t addr, uint8_t reg, const uint8_t* buf, size_t n) override {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(buf, n);
    return Wire.endTransmission() == 0;
  }

  const char* resetReason() override { return resetReasonText(); }
  void restart() override {
    Serial.flush();
    delay(100);
    esp_restart();
  }
};

FirmwareDevice device;

char lineBuf[128];
size_t lineLen = 0;

void pollSerial() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\n' || c == '\r') {
      if (lineLen > 0) {
        lineBuf[lineLen] = '\0';
        lineLen = 0;
        app->command(lineBuf);
      }
    } else if (lineLen + 1 < sizeof(lineBuf)) {
      lineBuf[lineLen++] = static_cast<char>(c);
    }
  }
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  // Lines written before a host opens the port wait here, up to this much.
  Serial.setTxBufferSize(8192);
  Serial.begin(115200);

  const bool promoted = freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();
  nvs.begin("sprobe", false);

  // InputManager has started Wire on the touch bus for the GT911. Begin it
  // again with the same pins and speed in case touch did not.
  const BoardConfig::SensorsConfig& sensors = BoardConfig::ACTIVE.sensors;
  const BoardConfig::TouchConfig& touch = BoardConfig::ACTIVE.touch;
  Wire.begin(sensors.i2cSda, sensors.i2cScl, sensors.i2cHz);
  Wire.setTimeOut(10);

  scratchState = lfsVolume.prepare();

  sprobe::BusInfo bus;
  bus.sda = sensors.i2cSda;
  bus.scl = sensors.i2cScl;
  bus.rtcAddr = sensors.rtcAddr;
  bus.touchAddr = touch.i2cAddress;
  bus.touchAlt = touch.i2cAddressAlt;
  bus.gaugeAddr = BoardConfig::ACTIVE.batteryGauge.gaugeAddr;

  sprobe::RtcTime built;
  sprobe::parseBuildTime(__DATE__, __TIME__, built);

  Serial.printf("sprobe: firmware board=%s controller=%u promoted=%d rtc_type=%u build=\"%s\" built=\"%s %s\"\n",
                BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
                promoted ? 1 : 0, static_cast<unsigned>(sensors.rtcType), X4_BUILD_ID, __DATE__, __TIME__);

  static sprobe::Probe probeApp(device, X4_BUILD_ID, bus, built);
  app = &probeApp;
  app->boot();
}

void loop() {
  input.update();
  if (input.wasHomeKeyTapped()) app->bottomButton();
  if (input.wasTouchPressed()) {
    const InputManager::TouchPoint p = input.getTouchPoint();
    app->tap(probe::panelToPortrait({p.x, p.y}));
  }
  pollSerial();
  app->tick();
  // The crash test saves back to back; otherwise poll every few ms.
  if (!app->crashArmed()) delay(kPollMs);
}
