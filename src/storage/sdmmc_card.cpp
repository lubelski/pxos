// Device only: the X4 Pro's microSD slot, through ESP-IDF's SDMMC host and
// FatFs as Arduino-ESP32 ships them. That is the stack Arduino's SD_MMC
// library wraps; this file uses it one layer down so that it can:
//   - power the slot the way the stock firmware does, and retry the whole
//     sequence, which SD_MMC.begin() cannot;
//   - tell a card that does not answer, a failed block read, an exFAT or
//     NTFS card and a card with no FAT apart, where SD_MMC.begin() returns
//     false for all of them;
//   - never format: there is no format_if_mount_failed to get wrong, and no
//     f_mkfs anywhere in this project;
//   - give up at the boot check's time limit, whatever the card does
//     (limitedTransaction below).
//
// Pins and power come from FreeInk's X4 Pro profile (BoardConfig.h,
// XTEINK_X4_PRO): 1-bit SDMMC on slot 1, CLK 41, CMD 42, DAT0 40, internal
// pull-ups, 40 MHz, and the card's enable on GPIO5, active-low. The mount
// sequence follows FreeInk's SdmmcBlockDevice::begin (libs/hardware/
// SDCardManager upstream, not vendored here), which the SDK reports
// working on hardware: before each attempt drive the enable off for 80 ms
// and on for 120 ms, then initialize the card and read sector 0, and run
// with the enable left on.
//
// Every path this driver writes goes through cardPath(), which refuses any
// path outside storage::kCardFolder. The one exception is renameOldFolder(),
// which renames storage::kOldCardFolder to kCardFolder and nothing else.
// readFolder() (card_folders.h) lists any folder, and only lists.
// test/host/test_sdmmc_card.cpp holds this file to that.
//
// lastError(): an esp_err_t from the SDMMC host, or 0xF000 + FRESULT from
// FatFs.

#include "sdmmc_card.h"

#include <Arduino.h>
#include <BoardConfig.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "ff.h"
#include "diskio_impl.h"
#include "diskio_sdmmc.h"
#include "sdmmc_cmd.h"

namespace storage {

namespace {

constexpr size_t kChunk = 4096;  // one transfer: 8 sectors through the DMA buffer
// A path to a book: its name may be long, up to FatFs's 255 characters, in
// /pxos/books. The Reader lists a book by its size (fileSize) and reads it
// with readAt, so both take one this long; a name past the 96 the other
// paths take was left out of the library.
constexpr size_t kBookPath = 300;
constexpr int kFatFsError = 0xF000;

// The check's deadline (CardDriver::setDeadline). Every SD command, from
// sdmmc_card_init, sdmmc_read_sectors or FatFs, goes through the host's
// do_transaction, so this one function bounds them all: past the deadline
// a command fails at once with ESP_ERR_TIMEOUT, and before it no command
// waits longer than the time left (IDF's default is 1 s per command, 5 s
// for a write). IDF's own loops end too: the card's power-up poll
// (ACMD41) stops after 3 failed commands, and the ready-for-data polls at
// the first (sdmmc_cmd.c and sdmmc_sd.c at IDF v5.5.5).
bool deadlineSet = false;
uint32_t deadlineMs = 0;

esp_err_t limitedTransaction(int slot, sdmmc_command_t* cmd) {
  if (deadlineSet) {
    const int32_t left = static_cast<int32_t>(deadlineMs - millis());
    if (left <= 0) return ESP_ERR_TIMEOUT;
    if (cmd->timeout_ms == 0 || cmd->timeout_ms > static_cast<uint32_t>(left))
      cmd->timeout_ms = static_cast<uint32_t>(left);
  }
  return sdmmc_host_do_transaction(slot, cmd);
}

class SdmmcCard : public CardDriver, public CardFolders {
 public:
  bool begin() override {
    const BoardConfig::SdmmcPins& pins = BoardConfig::ACTIVE.sdmmc;
    if (pins.busWidth == 0) return false;
    power_ = BoardConfig::ACTIVE.sd.powerEnable;
    for (const int8_t pin : {pins.clk, pins.cmd, pins.d0, pins.d1, pins.d2, pins.d3})
      if (pin >= 0) gpio_hold_dis(static_cast<gpio_num_t>(pin));
    if (power_ >= 0) {
      gpio_hold_dis(static_cast<gpio_num_t>(power_));
      pinMode(power_, OUTPUT);
      powerPinSet_ = true;
    }

    // The host's full default capabilities, the width set by the slot only,
    // and 40 MHz, as the stock firmware's mountSD (FreeInk's notes).
    host_ = SDMMC_HOST_DEFAULT();
    host_.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
    // sdmmc_card_init copies the host into card_, so every later command
    // (FatFs's too) goes through the deadline.
    host_.do_transaction = &limitedTransaction;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = pins.busWidth;
    slot.clk = static_cast<gpio_num_t>(pins.clk);
    slot.cmd = static_cast<gpio_num_t>(pins.cmd);
    slot.d0 = static_cast<gpio_num_t>(pins.d0);
    slot.d1 = static_cast<gpio_num_t>(pins.d1);
    slot.d2 = static_cast<gpio_num_t>(pins.d2);
    slot.d3 = static_cast<gpio_num_t>(pins.d3);
    // The default slot names other pins for D4 to D7 (GPIO5, the card's
    // enable, among them). A 1-bit slot does not touch them; clear them anyway.
    slot.d4 = slot.d5 = slot.d6 = slot.d7 = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    err_ = sdmmc_host_init();
    if (err_ != ESP_OK) return false;
    err_ = sdmmc_host_init_slot(host_.slot, &slot);
    if (err_ != ESP_OK) {
      sdmmc_host_deinit();
      return false;
    }
    hostUp_ = true;
    dma_ = static_cast<uint8_t*>(heap_caps_malloc(kChunk, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!dma_) {
      err_ = ESP_ERR_NO_MEM;
      end();
      return false;
    }
    return true;
  }

  void powerCycle() override {
    if (power_ < 0) return;
    const bool activeHigh = BoardConfig::ACTIVE.sd.powerActiveHigh;
    if (BoardConfig::ACTIVE.sd.powerCycleOnMount) {
      digitalWrite(power_, activeHigh ? LOW : HIGH);  // off
      delay(80);
    }
    digitalWrite(power_, activeHigh ? HIGH : LOW);  // on, and left on
    delay(120);
  }

  bool initCard() override {
    std::memset(&card_, 0, sizeof(card_));
    err_ = sdmmc_card_init(&host_, &card_);
    // As FreeInk does: a card whose CSD was read answered, even if a later
    // step of the init failed; the sector-0 read decides.
    return err_ == ESP_OK || card_.csd.capacity != 0;
  }

  bool readSector(uint32_t lba, uint8_t out[kSectorBytes]) override {
    if (!hostUp_ || !dma_) return false;
    err_ = sdmmc_read_sectors(&card_, dma_, lba, 1);
    if (err_ != ESP_OK) return false;
    std::memcpy(out, dma_, kSectorBytes);
    return true;
  }

  uint64_t cardBytes() const override {
    return static_cast<uint64_t>(card_.csd.capacity) * static_cast<uint64_t>(card_.csd.sector_size);
  }

  FsType mount() override {
    if (!hostUp_) return FsType::Unknown;
    BYTE pdrv = 0xFF;
    if (ff_diskio_get_drive(&pdrv) != ESP_OK || pdrv == 0xFF) {
      err_ = ESP_ERR_NO_MEM;
      return FsType::Unknown;
    }
    pdrv_ = pdrv;
    ff_diskio_register_sdmmc(pdrv_, &card_);
    std::snprintf(drive_, sizeof(drive_), "%u:", static_cast<unsigned>(pdrv_));
    const FRESULT r = f_mount(&fs_, drive_, 1);  // 1: mount now, which reads the boot sector
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      f_mount(nullptr, drive_, 0);  // f_mount keeps the work area registered even when it fails
      unregister();
      return FsType::Unknown;
    }
    mounted_ = true;
    switch (fs_.fs_type) {
      case FS_FAT12:
        return FsType::Fat12;
      case FS_FAT16:
        return FsType::Fat16;
      case FS_FAT32:
        return FsType::Fat32;
      default:
        return FsType::Unknown;
    }
  }

  bool space(uint64_t& totalBytes, uint64_t& freeBytes) override {
    if (!mounted_) return false;
    DWORD freeClusters = 0;
    FATFS* fs = nullptr;
    // On FAT32 this trusts the free count in the volume's FSINFO sector
    // when it is valid, and otherwise reads the whole FAT once.
    const FRESULT r = f_getfree(drive_, &freeClusters, &fs);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return false;
    }
#if FF_MAX_SS != FF_MIN_SS
    const uint64_t sector = fs->ssize;
#else
    const uint64_t sector = FF_MAX_SS;
#endif
    const uint64_t cluster = static_cast<uint64_t>(fs->csize) * sector;
    totalBytes = static_cast<uint64_t>(fs->n_fatent - 2) * cluster;
    freeBytes = static_cast<uint64_t>(freeClusters) * cluster;
    return true;
  }

  int rootEntries() override {
    if (!mounted_) return -1;
    char root[8];
    std::snprintf(root, sizeof(root), "%s/", drive_);
    FF_DIR dir;
    FRESULT r = f_opendir(&dir, root);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return -1;
    }
    int n = 0;
    FILINFO info;
    while ((r = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') ++n;
    f_closedir(&dir);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return -1;
    }
    return n;
  }

  bool makeFolder(const char* path) override {
    char full[96];
    if (!cardPath(path, full, sizeof(full))) return false;
    FILINFO info;
    FRESULT r = f_stat(full, &info);
    if (r == FR_OK) return (info.fattrib & AM_DIR) != 0;
    if (r != FR_NO_FILE) {
      err_ = kFatFsError + r;
      return false;
    }
    r = f_mkdir(full);
    if (r != FR_OK) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  bool writeFile(const char* path, const uint8_t* data, size_t len) override {
    char full[96];
    if (!cardPath(path, full, sizeof(full)) || !dma_) return false;
    FRESULT r = f_open(&file_, full, FA_WRITE | FA_CREATE_ALWAYS);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return false;
    }
    // Whole sectors from the DMA buffer, so FatFs hands them straight to
    // the card in 4 KB transfers.
    for (size_t off = 0; off < len && r == FR_OK;) {
      const size_t n = len - off < kChunk ? len - off : kChunk;
      std::memcpy(dma_, data + off, n);
      UINT written = 0;
      r = f_write(&file_, dma_, static_cast<UINT>(n), &written);
      if (r == FR_OK && written != n) r = FR_DENIED;  // the volume is full
      off += n;
    }
    if (r == FR_OK) r = f_sync(&file_);
    const FRESULT c = f_close(&file_);
    if (r == FR_OK) r = c;
    if (r != FR_OK) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  bool readFile(const char* path, uint8_t* data, size_t len) override {
    char full[96];
    if (!cardPath(path, full, sizeof(full)) || !dma_) return false;
    FRESULT r = f_open(&file_, full, FA_READ);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return false;
    }
    bool ok = f_size(&file_) == len;
    for (size_t off = 0; ok && off < len;) {
      const size_t n = len - off < kChunk ? len - off : kChunk;
      UINT got = 0;
      r = f_read(&file_, dma_, static_cast<UINT>(n), &got);
      ok = r == FR_OK && got == n;
      if (ok) std::memcpy(data + off, dma_, n);
      off += n;
    }
    f_close(&file_);
    if (r != FR_OK) err_ = kFatFsError + r;
    return ok;
  }

  bool removeFile(const char* path) override {
    char full[96];
    if (!cardPath(path, full, sizeof(full))) return false;
    const FRESULT r = f_unlink(full);
    if (r != FR_OK && r != FR_NO_FILE) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  bool listFolder(const char* path, std::vector<std::string>& names) override {
    names.clear();
    char full[96];
    if (!cardPath(path, full, sizeof(full))) return false;
    FF_DIR dir;
    FRESULT r = f_opendir(&dir, full);
    if (r != FR_OK) {
      if (r != FR_NO_PATH && r != FR_NO_FILE) err_ = kFatFsError + r;
      return false;
    }
    FILINFO info;
    while ((r = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') names.push_back(info.fname);
    f_closedir(&dir);
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return false;
    }
    return true;
  }

  // Any folder on the card (card_folders.h). f_opendir, f_readdir and
  // f_closedir, and no other call of FatFs's.
  FolderRead readFolder(const char* path, FolderEntries& to) override {
    if (!mounted_) return FolderRead::Failed;
    if (!cardFolderPath(path)) return FolderRead::Missing;
    const std::string full = std::string(drive_) + path;
    setDeadline(nowMs() + kFolderLimitMs);
    FF_DIR dir;
    FRESULT r = f_opendir(&dir, full.c_str());
    const bool opened = r == FR_OK;
    while (opened && (r = f_readdir(&dir, &entry_)) == FR_OK && entry_.fname[0] != '\0') {
      const bool folder = (entry_.fattrib & AM_DIR) != 0;
      if (!to.take({entry_.fname, folder, (entry_.fattrib & (AM_HID | AM_SYS)) != 0,
                    folder ? 0 : static_cast<uint32_t>(entry_.fsize), entry_.fdate, entry_.ftime}))
        break;
    }
    if (opened) f_closedir(&dir);
    clearDeadline();
    if (r == FR_OK) return FolderRead::Read;
    if (!opened && (r == FR_NO_PATH || r == FR_NO_FILE || r == FR_INVALID_NAME)) return FolderRead::Missing;
    err_ = kFatFsError + r;
    return FolderRead::Failed;
  }

  bool readWhole(const char* path, std::vector<uint8_t>& out, size_t max) override {
    out.clear();
    char full[96];
    if (!cardPath(path, full, sizeof(full)) || !dma_) return false;
    FRESULT r = f_open(&file_, full, FA_READ);
    if (r != FR_OK) {
      if (r != FR_NO_FILE && r != FR_NO_PATH) err_ = kFatFsError + r;
      return false;
    }
    const size_t len = f_size(&file_);
    bool ok = len <= max;
    if (ok) out.resize(len);
    for (size_t off = 0; ok && off < len;) {
      const size_t n = len - off < kChunk ? len - off : kChunk;
      UINT got = 0;
      r = f_read(&file_, dma_, static_cast<UINT>(n), &got);
      ok = r == FR_OK && got == n;
      if (ok) std::memcpy(out.data() + off, dma_, n);
      off += n;
    }
    f_close(&file_);
    if (r != FR_OK) err_ = kFatFsError + r;
    if (!ok) out.clear();
    return ok;
  }

  bool readStart(const char* path, std::vector<uint8_t>& out, size_t max) override {
    out.clear();
    char full[96];
    if (!cardPath(path, full, sizeof(full)) || !dma_) return false;
    FRESULT r = f_open(&file_, full, FA_READ);
    if (r != FR_OK) {
      if (r != FR_NO_FILE && r != FR_NO_PATH) err_ = kFatFsError + r;
      return false;
    }
    const size_t size = f_size(&file_);
    const size_t len = size < max ? size : max;
    const size_t n = len < kChunk ? len : kChunk;
    UINT got = 0;
    r = n ? f_read(&file_, dma_, static_cast<UINT>(n), &got) : FR_OK;
    const bool ok = r == FR_OK && got == n;
    if (ok) out.assign(dma_, dma_ + n);
    f_close(&file_);
    if (r != FR_OK) err_ = kFatFsError + r;
    return ok;
  }

  bool readAt(const char* path, uint64_t offset, uint8_t* out, size_t len) override {
    char full[kBookPath];
    if (!cardPath(path, full, sizeof(full)) || !dma_) return false;
    FRESULT r = f_open(&file_, full, FA_READ);
    if (r != FR_OK) {
      if (r != FR_NO_FILE && r != FR_NO_PATH) err_ = kFatFsError + r;
      return false;
    }
    bool ok = offset <= f_size(&file_) && len <= f_size(&file_) - offset;
    if (ok) {
      r = f_lseek(&file_, static_cast<FSIZE_t>(offset));
      ok = r == FR_OK;
    }
    for (size_t off = 0; ok && off < len;) {
      const size_t n = len - off < kChunk ? len - off : kChunk;
      UINT got = 0;
      r = f_read(&file_, dma_, static_cast<UINT>(n), &got);
      ok = r == FR_OK && got == n;
      if (ok) std::memcpy(out + off, dma_, n);
      off += n;
    }
    f_close(&file_);
    if (r != FR_OK) err_ = kFatFsError + r;
    return ok;
  }

  bool fileSize(const char* path, size_t& bytes) override {
    char full[kBookPath];
    if (!cardPath(path, full, sizeof(full))) return false;
    FILINFO info;
    const FRESULT r = f_stat(full, &info);
    if (r != FR_OK) {
      if (r != FR_NO_FILE && r != FR_NO_PATH) err_ = kFatFsError + r;
      return false;
    }
    if (info.fattrib & AM_DIR) return false;
    bytes = static_cast<size_t>(info.fsize);
    return true;
  }

  bool renameFile(const char* from, const char* to) override {
    char a[96], b[96];
    if (!cardPath(from, a, sizeof(a)) || !cardPath(to, b, sizeof(b))) return false;
    // FatFs ignores the drive in the new name and uses the old one's. It
    // fails with FR_EXIST when the new name is taken.
    const FRESULT r = f_rename(a, b);
    if (r != FR_OK) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  bool removeFolder(const char* path) override {
    // Never the project's folder itself.
    if (!insideCardFolder(path) || std::strcmp(path, kCardFolder) == 0) return false;
    char full[96];
    if (!cardPath(path, full, sizeof(full))) return false;
    // f_unlink removes a folder only when it is empty.
    const FRESULT r = f_unlink(full);
    if (r != FR_OK && r != FR_NO_FILE && r != FR_NO_PATH) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  bool rootFolderThere(const char* path, bool& there) override {
    there = false;
    char full[96];
    if (!rootFolderPath(path, full, sizeof(full))) return false;
    FILINFO info;
    const FRESULT r = f_stat(full, &info);
    if (r == FR_NO_FILE || r == FR_NO_PATH) return true;
    if (r != FR_OK) {
      err_ = kFatFsError + r;
      return false;
    }
    there = (info.fattrib & AM_DIR) != 0;
    return true;
  }

  bool renameOldFolder() override {
    char a[96], b[96];
    if (!rootFolderPath(kOldCardFolder, a, sizeof(a)) || !rootFolderPath(kCardFolder, b, sizeof(b))) return false;
    // One f_rename: the new entry is written, then the old one is marked
    // deleted, in the root folder; the folder's clusters stay where they
    // are. FR_EXIST when the new name is taken.
    const FRESULT r = f_rename(a, b);
    if (r != FR_OK) err_ = kFatFsError + r;
    return r == FR_OK;
  }

  void end() override {
    if (mounted_) {
      f_mount(nullptr, drive_, 0);
      mounted_ = false;
    }
    unregister();
    if (hostUp_) {
      sdmmc_host_deinit();
      hostUp_ = false;
    }
    if (dma_) {
      heap_caps_free(dma_);
      dma_ = nullptr;
    }
    // Power the slot off. Only once begin() has made the pin an output.
    if (powerPinSet_) digitalWrite(power_, BoardConfig::ACTIVE.sd.powerActiveHigh ? LOW : HIGH);
  }

  int lastError() const override { return err_; }
  uint32_t nowMs() const override { return millis(); }

#if X4_STORAGE_PROBE
  bool fatPath(const char* path, char* out, size_t len) const { return cardPath(path, out, len); }
#endif

  // Drive (src/drive/usb_drive.h): the card as numbered sectors, with
  // no FatFs mount, for a computer that mounts it over USB. Only the Drive
  // image calls them, where nothing else uses the card.
  bool rawOpen(uint32_t& sectors) {
    end();
    clearDeadline();
    if (!begin()) return false;
    for (int attempt = 0; attempt < kMountAttempts; ++attempt) {
      powerCycle();
      uint8_t sector[kSectorBytes];
      if (initCard() && readSector(0, sector)) {
        if (card_.csd.sector_size != static_cast<int>(kSectorBytes) || card_.csd.capacity <= 0) return false;
        sectors = static_cast<uint32_t>(card_.csd.capacity);
        return true;
      }
    }
    return false;
  }

  // At most kChunk bytes a call, through the DMA buffer.
  bool rawRead(uint32_t lba, uint8_t* out, uint32_t count) {
    if (!hostUp_ || !dma_ || count == 0 || count * kSectorBytes > kChunk) return false;
    err_ = sdmmc_read_sectors(&card_, dma_, lba, count);
    if (err_ != ESP_OK) return false;
    std::memcpy(out, dma_, count * kSectorBytes);
    return true;
  }

  bool rawWrite(uint32_t lba, const uint8_t* in, uint32_t count) {
    if (!hostUp_ || !dma_ || count == 0 || count * kSectorBytes > kChunk) return false;
    std::memcpy(dma_, in, count * kSectorBytes);
    err_ = sdmmc_write_sectors(&card_, dma_, lba, count);
    return err_ == ESP_OK;
  }

  void setDeadline(uint32_t atMs) override {
    deadlineMs = atMs;
    deadlineSet = true;
  }
  void clearDeadline() override { deadlineSet = false; }

 private:
  // "<drive>:" + path, for a mounted volume and a path inside the
  // project's folder only.
  bool cardPath(const char* path, char* out, size_t len) const {
    if (!mounted_ || !insideCardFolder(path)) return false;
    const int n = std::snprintf(out, len, "%s%s", drive_, path);
    return n > 0 && static_cast<size_t>(n) < len;
  }

  // "<drive>:" + path, for a mounted volume and the two root folders
  // rootFolderThere and renameOldFolder may name only.
  bool rootFolderPath(const char* path, char* out, size_t len) const {
    if (!mounted_ || !path || (std::strcmp(path, kCardFolder) != 0 && std::strcmp(path, kOldCardFolder) != 0))
      return false;
    const int n = std::snprintf(out, len, "%s%s", drive_, path);
    return n > 0 && static_cast<size_t>(n) < len;
  }

  void unregister() {
    if (pdrv_ != 0xFF) {
      ff_diskio_unregister(pdrv_);
      pdrv_ = 0xFF;
    }
  }

  sdmmc_host_t host_ = SDMMC_HOST_DEFAULT();
  sdmmc_card_t card_ = {};
  int8_t power_ = -1;
  bool powerPinSet_ = false;
  bool hostUp_ = false;
  bool mounted_ = false;
  BYTE pdrv_ = 0xFF;
  char drive_[4] = "";
  uint8_t* dma_ = nullptr;
  int err_ = 0;
  // Static storage: each holds a 4 KB sector buffer, too much for the stack.
  // Static members, zeroed, so they sit in .bss: as members of theCard,
  // whose other fields have non-zero initialisers, they made all of it
  // (8.6 KB) initialised data carried in the firmware image.
  static FATFS fs_;
  static FIL file_;
  // Holds a name of the owner's, so not on a stack for another reason too: a
  // crash saves the stacks in flash, in the chip's core dump.
  static FILINFO entry_;
};

FATFS SdmmcCard::fs_;
FIL SdmmcCard::file_;
FILINFO SdmmcCard::entry_;
SdmmcCard theCard;  // the one instance, so the static members are its own

}  // namespace

CardDriver& sdmmcCard() { return theCard; }
CardFolders& sdmmcCardFolders() { return theCard; }

#if X4_STORAGE_PROBE
bool sdmmcFatPath(const char* path, char* out, size_t len) { return theCard.fatPath(path, out, len); }
#endif

bool sdmmcRawOpen(uint32_t& sectors) { return theCard.rawOpen(sectors); }
bool sdmmcRawRead(uint32_t lba, uint8_t* out, uint32_t count) { return theCard.rawRead(lba, out, count); }
bool sdmmcRawWrite(uint32_t lba, const uint8_t* in, uint32_t count) { return theCard.rawWrite(lba, in, count); }

}  // namespace storage
