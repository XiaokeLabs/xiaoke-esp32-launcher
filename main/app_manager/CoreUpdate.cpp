#include "CoreUpdate.hpp"
#include "PartitionImageDigest.hpp"
#include "PartitionTableRead.hpp"
#include "esp_app_desc.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "nvs.h"
#include "psa/crypto.h"
#include "sdkconfig.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <strings.h>

struct LauncherImageIdentity {
  char magic[8];
  uint8_t version;
  char code[65];
#if XIAOKE_OTA_IMAGE_IDENTITY == 1
  char cleanup[8];
#endif
};
static constexpr char kIdentityMagic[] = "XKOTA001";
#ifdef ESP_PLATFORM
extern "C" __attribute__((section(".rodata_custom_desc"), used))
const LauncherImageIdentity xiaoke_ota_image_identity = {
    {'X', 'K', 'O', 'T', 'A', '0', '0', '1'}, XIAOKE_OTA_IMAGE_IDENTITY, CONFIG_XIAOKE_BASE_CODE
#if XIAOKE_OTA_IMAGE_IDENTITY == 1
    , {'X', 'K', 'C', 'L', 'N', '0', '0', '1'}
#endif
};
#endif

namespace {
constexpr char kNamespace[] = "xiaoke_core";
constexpr char kKey[] = "update_v1";
enum class ReadResult { Absent, Present, Failed };

bool text(const char *s, size_t size) {
  return s && s[0] && memchr(s, 0, size);
}

bool valid(const CoreUpdateRecord &r) {
  if ((r.version != XIAOKE_OTA_LEGACY && r.version != XIAOKE_OTA_LAUNCHER_CODE) ||
      !text(r.label, sizeof(r.label)) ||
      !text(r.release, sizeof(r.release)) ||
      !text(r.sha256, sizeof(r.sha256)) || strlen(r.sha256) != 64 ||
      !strcmp(r.label, "factory") || !r.image_size ||
      r.image_size > r.partition_size || r.address < 0x120000 ||
      (r.address & 0xffff) || (r.partition_size & 0xfff) ||
      r.partition_size > UINT32_MAX - r.address)
    return false;
  for (unsigned i = 0; i < 64; ++i)
    if (!((r.sha256[i] >= '0' && r.sha256[i] <= '9') ||
          (r.sha256[i] >= 'a' && r.sha256[i] <= 'f') ||
          (r.sha256[i] >= 'A' && r.sha256[i] <= 'F')))
      return false;
  return true;
}

ReadResult read_record(CoreUpdateRecord *record) {
  nvs_handle_t handle = 0;
  esp_err_t error = nvs_open(kNamespace, NVS_READONLY, &handle);
  if (error == ESP_ERR_NVS_NOT_FOUND)
    return ReadResult::Absent;
  if (error != ESP_OK)
    return ReadResult::Failed;
  size_t size = sizeof(*record);
  error = nvs_get_blob(handle, kKey, record, &size);
  nvs_close(handle);
  if (error == ESP_ERR_NVS_NOT_FOUND)
    return ReadResult::Absent;
  return error == ESP_OK && size == sizeof(*record) && valid(*record)
             ? ReadResult::Present
             : ReadResult::Failed;
}

bool save(const CoreUpdateRecord &record) {
  if (!valid(record))
    return false;
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK)
    return false;
  esp_err_t error = nvs_set_blob(handle, kKey, &record, sizeof(record));
  if (error == ESP_OK)
    error = nvs_commit(handle);
  nvs_close(handle);
  return error == ESP_OK;
}

bool image(const esp_partition_t *partition, const CoreUpdateRecord &record) {
  esp_app_desc_t description{};
  esp_image_metadata_t metadata{};
  if (!partition || record.image_size > partition->size ||
      esp_ota_get_partition_description(partition, &description) != ESP_OK ||
      !text(description.version, sizeof(description.version)) ||
      strcmp(description.version, record.release))
    return false;
  if (record.version == XIAOKE_OTA_LEGACY) {
    if (!text(description.project_name, sizeof(description.project_name)) ||
        strcmp(description.project_name, esp_app_get_description()->project_name)) return false;
  } else {
    constexpr size_t offset = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t);
    LauncherImageIdentity identity{};
    if (record.image_size < offset + sizeof(identity) ||
        esp_partition_read(partition, offset, &identity, sizeof(identity)) != ESP_OK ||
        memcmp(identity.magic, kIdentityMagic, sizeof(identity.magic)) ||
        identity.version != XIAOKE_OTA_LAUNCHER_CODE ||
        !text(identity.code, sizeof(identity.code)) || strcmp(identity.code, CONFIG_XIAOKE_BASE_CODE)) return false;
  }
  const esp_partition_pos_t position{partition->address, partition->size};
  char actual[65] = {};
  return esp_image_verify(ESP_IMAGE_VERIFY, &position, &metadata) == ESP_OK &&
         metadata.image_len > 0 && metadata.image_len <= record.image_size &&
         partition_image_digest(partition, record.image_size, actual) &&
         !strcasecmp(actual, record.sha256);
}

bool geometry(const esp_partition_t *factory, const esp_partition_t *staging,
              const CoreUpdateRecord &record) {
  return factory && staging && factory != staging &&
         factory->address == 0x20000 && factory->size >= 0x100000 &&
         !(factory->size & 0xffff) &&
         factory->size <= UINT32_MAX - factory->address &&
         staging->type == ESP_PARTITION_TYPE_APP &&
         staging->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN &&
         staging->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MAX &&
         staging->address == record.address &&
         staging->size == record.partition_size &&
         staging->address >= factory->address + factory->size &&
         record.image_size <= factory->size;
}
} // namespace

bool core_update_active() {
  CoreUpdateRecord record;
  return read_record(&record) != ReadResult::Absent;
}

bool core_update_prepare(const ManifestApp &manifest,
                         const esp_partition_t *staging) {
  if (!manifest.is_base || manifest.install_partition_count ||
      !staging)
    return false;
  CoreUpdateRecord record;
  record.version = manifest.ota_identity ? manifest.ota_identity : XIAOKE_OTA_LEGACY;
  if (record.version == XIAOKE_OTA_LEGACY && XIAOKE_OTA_IMAGE_IDENTITY != XIAOKE_OTA_LEGACY) return false;
  record.address = staging->address;
  record.partition_size = staging->size;
  record.image_size = manifest.app_image_size;
  if (!text(staging->label, sizeof(staging->label)) ||
      !text(manifest.version, sizeof(manifest.version)) ||
      !text(manifest.app_sha256, sizeof(manifest.app_sha256)))
    return false;
  memcpy(record.label, staging->label, sizeof(record.label));
  memcpy(record.release, manifest.version, sizeof(record.release));
  memcpy(record.sha256, manifest.app_sha256, sizeof(record.sha256));
  const auto *factory = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
  return valid(record) && geometry(factory, staging, record) &&
         image(staging, record) && save(record);
}

CoreUpdateAction core_update_resume(CoreUpdateRecord *completed) {
  CoreUpdateRecord record;
  const auto status = read_record(&record);
  if (status == ReadResult::Failed)
    return CoreUpdateAction::Failed;
  const auto *running = esp_ota_get_running_partition();
  const auto *factory = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
  if (!running || !factory)
    return CoreUpdateAction::Failed;
  if (status == ReadResult::Absent &&
      running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY)
    return CoreUpdateAction::None;
  // Only a prepared, durable update record authorizes factory promotion.
  // An ordinary App registry entry cannot supply that authority.
  if (status == ReadResult::Absent || !partition_table::CurrentChecksummed() ||
      psa_crypto_init() != PSA_SUCCESS)
    return CoreUpdateAction::Failed;
  if (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY &&
      image(factory, record)) {
    if (completed)
      *completed = record;
    return CoreUpdateAction::Reclaim;
  }
  const auto *staging = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, record.label);
  if (!geometry(factory, staging, record) || !image(staging, record))
    return CoreUpdateAction::Failed;
  if (running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY &&
      (running->address != staging->address || running->size != staging->size))
    return CoreUpdateAction::Failed;
  // Persist the staging boot choice before factory is ever erased. Reset
  // during copying boots this untouched source and repeats the whole copy.
  if (esp_ota_set_boot_partition(staging) != ESP_OK)
    return CoreUpdateAction::Failed;
  if (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY)
    return CoreUpdateAction::Restart;
  const uint32_t copy_size = (record.image_size + 15u) & ~15u;
  const uint32_t sector = factory->erase_size;
  if (!sector || copy_size < record.image_size || copy_size > staging->size ||
      copy_size > factory->size) return CoreUpdateAction::Failed;
  const uint32_t tail = copy_size + (sector - copy_size % sector) % sector;
  if (tail < copy_size || tail > factory->size ||
      (tail < factory->size && esp_partition_erase_range(factory, tail, factory->size - tail) != ESP_OK) ||
      esp_partition_copy(factory, 0, staging, 0, copy_size) != ESP_OK ||
      !image(factory, record) || esp_ota_set_boot_partition(factory) != ESP_OK)
    return CoreUpdateAction::Failed;
  return CoreUpdateAction::Restart;
}

bool core_update_clear() {
  nvs_handle_t handle = 0;
  const esp_err_t opened = nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle);
  if (opened != ESP_OK)
    return false;
  esp_err_t error = nvs_erase_key(handle, kKey);
  if (error == ESP_ERR_NVS_NOT_FOUND)
    error = ESP_OK;
  if (error == ESP_OK)
    error = nvs_commit(handle);
  nvs_close(handle);
  return error == ESP_OK;
}
