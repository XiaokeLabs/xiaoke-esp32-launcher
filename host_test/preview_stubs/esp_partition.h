#pragma once
#include <cstdint>
struct esp_partition_t { uint32_t address, size; };
using esp_partition_iterator_t = const esp_partition_t *;
constexpr int ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_TYPE_ANY = 255,
              ESP_PARTITION_SUBTYPE_APP_FACTORY = 0, ESP_PARTITION_SUBTYPE_APP_OTA_0 = 16,
              ESP_PARTITION_SUBTYPE_ANY = 255;
inline const esp_partition_t *esp_partition_find_first(int, int subtype, const char *) {
  static const esp_partition_t factory{0x20000, 0x160000};
  return subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY ? &factory : nullptr;
}
inline esp_partition_iterator_t esp_partition_find(int, int, const char *) { return nullptr; }
inline const esp_partition_t *esp_partition_get(esp_partition_iterator_t partition) {
  return partition;
}
inline esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t) { return nullptr; }
