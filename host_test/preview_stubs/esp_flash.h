#pragma once
#include <cstdint>
constexpr int ESP_OK = 0;
inline int esp_flash_get_size(void *, uint32_t *size) {
  *size = CONFIG_ESPTOOLPY_FLASHSIZE_4MB ? 4 << 20 : 16 << 20;
  return ESP_OK;
}
