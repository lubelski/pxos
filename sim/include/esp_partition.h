// Host stand-in for the parts of ESP-IDF's esp_partition.h and
// esp_ota_ops.h the organizer uses: finding a partition, reading the data
// partition's raw bytes for the mount policy's blank check
// (src/storage/data_mount.h), and the app slot it runs from. The table is
// partitions.csv's; the data partition's bytes are the LittleFS stand-in's
// (sim/littlefs.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;

enum esp_partition_type_t { ESP_PARTITION_TYPE_APP = 0x00, ESP_PARTITION_TYPE_DATA = 0x01 };
enum esp_partition_subtype_t {
  ESP_PARTITION_SUBTYPE_APP_OTA_0 = 0x10,
  ESP_PARTITION_SUBTYPE_APP_OTA_1 = 0x11,
  ESP_PARTITION_SUBTYPE_DATA_LITTLEFS = 0x83,
};

struct esp_partition_t {
  esp_partition_type_t type;
  esp_partition_subtype_t subtype;
  uint32_t address;
  uint32_t size;
  char label[17];
};

// The data partition ("data") or app0; nullptr for anything else.
const esp_partition_t* esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                const char* label);
esp_err_t esp_partition_read(const esp_partition_t* partition, size_t srcOffset, void* dst, size_t size);
// The simulator always runs from app0.
const esp_partition_t* esp_ota_get_running_partition();
