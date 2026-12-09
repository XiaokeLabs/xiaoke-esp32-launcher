#pragma once

#include "esp_flash.h"
#include "esp_flash_partitions.h"
#include <array>
#include <memory>
#include <new>

namespace partition_table {
constexpr uint32_t kOffset = 0x8000;
constexpr uint32_t kSectorSize = 0x1000;
using RawTable = std::array<esp_partition_info_t, kSectorSize / sizeof(esp_partition_info_t)>;
static_assert(sizeof(RawTable) == kSectorSize);

inline bool ReadChecksummed(RawTable &table, int &count) {
  if (esp_flash_read(nullptr, table.data(), kOffset, kSectorSize) != ESP_OK ||
      esp_partition_table_verify(table.data(), true, &count) != ESP_OK ||
      count <= 0 || static_cast<size_t>(count) >= table.size())
    return false;
  // The SDK accepts checksum-free tables, including some interrupted writes
  // whose erased suffix resembles the end of a complete table.
  return table[count].magic == ESP_PARTITION_MAGIC_MD5;
}

inline bool CurrentChecksummed() {
  std::unique_ptr<RawTable> table(new (std::nothrow) RawTable);
  int count = 0;
  return table && ReadChecksummed(*table, count);
}
} // namespace partition_table
