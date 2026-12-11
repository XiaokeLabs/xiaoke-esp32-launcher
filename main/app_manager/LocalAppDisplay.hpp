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
bool save_icon(const InstalledAppRecord &app, const CardIcon &icon);
bool summary(const InstalledAppRecord &app, char *out, size_t size,
             char *publisher, size_t publisher_size);
bool icon(const InstalledAppRecord &app, CardIcon &out);
}
