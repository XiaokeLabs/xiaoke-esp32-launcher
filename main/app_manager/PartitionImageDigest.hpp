#pragma once

#include "esp_partition.h"
#include "psa/crypto.h"
#include <algorithm>
#include <array>

inline bool partition_image_digest(const esp_partition_t *partition, uint32_t size, char output[65]) {
  if (!partition || !size || size > partition->size)
    return false;
  psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
  if (psa_hash_setup(&hash, PSA_ALG_SHA_256) != PSA_SUCCESS)
    return false;
  std::array<uint8_t, 1024> buffer{};
  bool ok = true;
  for (uint32_t offset = 0; ok && offset < size;) {
    const size_t count = std::min<size_t>(buffer.size(), size - offset);
    ok =
        esp_partition_read(partition, offset, buffer.data(), count) == ESP_OK &&
        psa_hash_update(&hash, buffer.data(), count) == PSA_SUCCESS;
    offset += count;
  }
  uint8_t bytes[32] = {};
  size_t length = 0;
  ok = ok &&
       psa_hash_finish(&hash, bytes, sizeof(bytes), &length) == PSA_SUCCESS &&
       length == sizeof(bytes);
  (void)psa_hash_abort(&hash);
  if (!ok)
    return false;
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned i = 0; i < sizeof(bytes); ++i) {
    output[2 * i] = hex[bytes[i] >> 4];
    output[2 * i + 1] = hex[bytes[i] & 15];
  }
  output[64] = 0;
  return true;
}
