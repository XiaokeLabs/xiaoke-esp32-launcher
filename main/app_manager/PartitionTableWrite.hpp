#pragma once
#include "esp_flash.h"
#include "esp_ota_ops.h"
#include "esp_private/esp_flash_internal.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>

namespace partition_table {
// The pinned IDF SDK protects the table by default. Only this validated table
// commit temporarily opts out; all normal writes retain SDK protection.
inline std::mutex write_mutex;
inline bool WriteLocked(const uint8_t *bytes, size_t length) {
  constexpr uint32_t offset = 0x8000, sector = 0x1000;
  const auto *running = esp_ota_get_running_partition();
  if (!bytes || length != sector || !esp_flash_default_chip || !running ||
      running->type != ESP_PARTITION_TYPE_APP ||
      running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY)
    return false;
  if (esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false) !=
      ESP_OK)
    return false;
  const bool written =
      esp_flash_erase_region(esp_flash_default_chip, offset, sector) ==
          ESP_OK &&
      esp_flash_write(esp_flash_default_chip, bytes, offset, length) == ESP_OK;
  // No return/throwing allocation between disabling and restoring protection.
  const bool protected_again = esp_flash_set_dangerous_write_protection(
                                   esp_flash_default_chip, true) == ESP_OK;
  if (!written || !protected_again)
    return false;
  std::array<uint8_t, 64> check{};
  for (size_t at = 0; at < length; at += check.size()) {
    if (esp_flash_read(esp_flash_default_chip, check.data(), offset + at,
                       check.size()) != ESP_OK ||
        std::memcmp(check.data(), bytes + at, check.size()))
      return false;
  }
  return true;
}
inline bool Write(const uint8_t *bytes, size_t length) {
  const std::lock_guard<std::mutex> guard(write_mutex);
  return WriteLocked(bytes, length);
}
} // namespace partition_table
