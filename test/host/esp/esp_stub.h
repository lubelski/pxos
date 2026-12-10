// The little of Arduino, ESP-IDF and FatFs that src/storage/sdmmc_card.cpp
// uses, so that test_sdmmc_card.cpp can run the device's own card driver on a
// computer. Every FatFs call writes what it was asked into fatfs_stub::calls.
// The headers that file includes are each this one.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// --- Arduino ---
constexpr int LOW = 0, HIGH = 1, OUTPUT = 3;
namespace fatfs_stub {
inline uint32_t now = 1000;
}
inline uint32_t millis() { return fatfs_stub::now; }
inline void delay(uint32_t ms) { fatfs_stub::now += ms; }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}

namespace BoardConfig {
struct SdmmcPins {
  int busWidth;
  int8_t clk, cmd, d0, d1, d2, d3;
};
struct SdPins {
  int8_t powerEnable;
  bool powerActiveHigh, powerCycleOnMount;
};
struct Profile {
  SdmmcPins sdmmc;
  SdPins sd;
};
inline const Profile ACTIVE = {{1, 41, 42, 40, -1, -1, -1}, {5, false, true}};
}  // namespace BoardConfig

// --- ESP-IDF ---
using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0, ESP_ERR_NO_MEM = 0x101, ESP_ERR_TIMEOUT = 0x107;
using gpio_num_t = int;
constexpr gpio_num_t GPIO_NUM_NC = -1;
inline esp_err_t gpio_hold_dis(gpio_num_t) { return ESP_OK; }

constexpr unsigned MALLOC_CAP_DMA = 1, MALLOC_CAP_INTERNAL = 2, MALLOC_CAP_8BIT = 4;
inline void* heap_caps_malloc(size_t n, unsigned) { return std::malloc(n); }
inline void heap_caps_free(void* p) { std::free(p); }

struct sdmmc_command_t {
  uint32_t timeout_ms = 0;
};
struct sdmmc_host_t {
  int slot = 1, max_freq_khz = 0;
  esp_err_t (*do_transaction)(int, sdmmc_command_t*) = nullptr;
};
struct sdmmc_slot_config_t {
  int width, clk, cmd, d0, d1, d2, d3, d4, d5, d6, d7;
  unsigned flags;
};
struct sdmmc_card_t {
  sdmmc_host_t host;
  struct {
    int capacity, sector_size;
  } csd;
};
#define SDMMC_HOST_DEFAULT() sdmmc_host_t()
#define SDMMC_SLOT_CONFIG_DEFAULT() sdmmc_slot_config_t()
constexpr int SDMMC_FREQ_HIGHSPEED = 40000;
constexpr unsigned SDMMC_SLOT_FLAG_INTERNAL_PULLUP = 1;
inline esp_err_t sdmmc_host_init() { return ESP_OK; }
inline esp_err_t sdmmc_host_deinit() { return ESP_OK; }
inline esp_err_t sdmmc_host_init_slot(int, const sdmmc_slot_config_t*) { return ESP_OK; }
inline esp_err_t sdmmc_host_do_transaction(int, sdmmc_command_t*) { return ESP_OK; }
namespace fatfs_stub {
inline sdmmc_host_t host;  // the driver's: its do_transaction is every command's way to the card
}
inline esp_err_t sdmmc_card_init(const sdmmc_host_t* h, sdmmc_card_t* c) {
  c->host = fatfs_stub::host = *h;
  c->csd.capacity = 62333952;
  c->csd.sector_size = 512;
  return ESP_OK;
}
inline esp_err_t sdmmc_read_sectors(sdmmc_card_t*, void* out, size_t, size_t n) {
  std::memset(out, 0, n * 512);
  return ESP_OK;
}
inline esp_err_t sdmmc_write_sectors(sdmmc_card_t*, const void*, size_t, size_t) { return ESP_OK; }

// --- FatFs ---
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using UINT = unsigned;
using FSIZE_t = uint32_t;
#define FF_MAX_SS 4096
#define FF_MIN_SS 512
enum FRESULT {
  FR_OK, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE, FR_NO_PATH, FR_INVALID_NAME, FR_DENIED, FR_EXIST,
  FR_INVALID_OBJECT, FR_WRITE_PROTECTED, FR_INVALID_DRIVE, FR_NOT_ENABLED, FR_NO_FILESYSTEM, FR_MKFS_ABORTED,
  FR_TIMEOUT
};
constexpr BYTE FS_FAT12 = 1, FS_FAT16 = 2, FS_FAT32 = 3;
constexpr BYTE FA_READ = 1, FA_WRITE = 2, FA_CREATE_ALWAYS = 8;
constexpr BYTE AM_RDO = 1, AM_HID = 2, AM_SYS = 4, AM_DIR = 16, AM_ARC = 32;
struct FATFS {
  BYTE fs_type;
  WORD csize, ssize;
  DWORD n_fatent;
};
struct FIL {
  FSIZE_t size;
};
struct FF_DIR {
  size_t at;
};
struct FILINFO {
  FSIZE_t fsize;
  WORD fdate, ftime;
  BYTE fattrib;
  char altname[13];
  char fname[256];
};
#define f_size(f) ((f)->size)

namespace fatfs_stub {
inline std::vector<std::string> calls;
struct Entry {
  std::string name;
  BYTE attributes = 0;
  FSIZE_t size = 0;
  WORD date = 0, time = 0;
};
inline std::vector<Entry> entries;   // what any folder holds
inline FRESULT openResult = FR_OK;   // f_opendir's
inline FRESULT readResult = FR_OK;   // f_readdir's, past the entries
inline esp_err_t lastCommand = ESP_OK;
inline uint32_t msPerEntry = 0;      // each, a command to the card
inline FRESULT called(const char* what, const std::string& path) {
  calls.push_back(std::string(what) + " " + path);
  return FR_OK;
}
}  // namespace fatfs_stub

inline esp_err_t ff_diskio_get_drive(BYTE* d) {
  *d = 0;
  return ESP_OK;
}
inline void ff_diskio_register_sdmmc(BYTE, sdmmc_card_t*) {}
inline void ff_diskio_unregister(BYTE) {}
inline FRESULT f_mount(FATFS* fs, const char* path, BYTE) {
  if (fs) *fs = {FS_FAT32, 64, 512, 1000};
  return fatfs_stub::called("f_mount", path);
}
inline FRESULT f_getfree(const char* path, DWORD* n, FATFS**) {
  *n = 10;
  return fatfs_stub::called("f_getfree", path);
}
inline FRESULT f_opendir(FF_DIR* d, const char* path) {
  d->at = 0;
  fatfs_stub::called("f_opendir", path);
  return fatfs_stub::openResult;
}
inline FRESULT f_readdir(FF_DIR* d, FILINFO* info) {
  using namespace fatfs_stub;
  called("f_readdir", "");
  now += msPerEntry;
  sdmmc_command_t c;
  lastCommand = host.do_transaction(1, &c);
  if (lastCommand != ESP_OK) return FR_DISK_ERR;
  *info = {};
  if (d->at >= entries.size()) return readResult;
  const Entry& e = entries[d->at++];
  std::strncpy(info->fname, e.name.c_str(), sizeof(info->fname) - 1);
  info->fattrib = e.attributes;
  info->fsize = e.size;
  info->fdate = e.date;
  info->ftime = e.time;
  return FR_OK;
}
inline FRESULT f_closedir(FF_DIR*) { return fatfs_stub::called("f_closedir", ""); }
inline FRESULT f_stat(const char* path, FILINFO* info) {
  *info = {};
  info->fattrib = AM_DIR;
  return fatfs_stub::called("f_stat", path);
}
inline FRESULT f_mkdir(const char* path) { return fatfs_stub::called("f_mkdir", path); }
inline FRESULT f_unlink(const char* path) { return fatfs_stub::called("f_unlink", path); }
inline FRESULT f_rename(const char* from, const char* to) {
  return fatfs_stub::called("f_rename", std::string(from) + " " + to);
}
inline FRESULT f_open(FIL* f, const char* path, BYTE) {
  f->size = 0;
  return fatfs_stub::called("f_open", path);
}
inline FRESULT f_close(FIL*) { return fatfs_stub::called("f_close", ""); }
inline FRESULT f_sync(FIL*) { return fatfs_stub::called("f_sync", ""); }
inline FRESULT f_lseek(FIL*, FSIZE_t) { return fatfs_stub::called("f_lseek", ""); }
inline FRESULT f_read(FIL*, void*, UINT, UINT* got) {
  *got = 0;
  return fatfs_stub::called("f_read", "");
}
inline FRESULT f_write(FIL*, const void*, UINT n, UINT* wrote) {
  *wrote = n;
  return fatfs_stub::called("f_write", "");
}
