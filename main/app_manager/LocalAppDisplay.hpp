#pragma once

#include "AppRegistry.hpp"
#include "card_icon.hpp"
#include "esp_partition.h"

namespace local_display {
// Display records use the image's reserved tail or its own data partition.
uint32_t required_space(const ManifestApp &app, const CardIcon *icon);
// Called only for storage reserved in the newly committed partition table.
bool stage_icon(const esp_partition_t *storage, const ManifestApp &app,
                const uint8_t *install_id, const CardIcon &icon);
bool save(const esp_partition_t *partition, const ManifestApp &app,
          const uint8_t *install_id, const CardIcon *icon, bool repair);
bool read(const InstalledAppRecord &app, InstalledDisplay &out);
// Only a verified image with unavailable display storage may use the NVS fallback.
enum class WriteResult { Invalid, Unavailable, Saved };
WriteResult repair(const InstalledAppRecord &app, const InstalledDisplay &display, uint32_t image_size);
}
