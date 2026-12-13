#pragma once

#include "esp_partition.h"
#include "manifest_parser.h"
#include <cstdint>

// One durable copy request, not an App rollback state machine. The staging
// image remains bootable until the verified factory image has taken over.
struct CoreUpdateRecord {
  // Persist the verified launcher-code identity across the staging reboot.
  uint32_t version = XIAOKE_OTA_LAUNCHER_CODE;
  uint32_t address = 0;
  uint32_t partition_size = 0;
  uint32_t image_size = 0;
  char label[16] = {};
  char release[32] = {};
  char sha256[65] = {};
};

enum class CoreUpdateAction { None, Restart, Reclaim, Failed };

bool core_update_active();
bool core_update_prepare(const ManifestApp &manifest,
                         const esp_partition_t *staging);
CoreUpdateAction core_update_resume(CoreUpdateRecord *completed);
bool core_update_clear();
