#pragma once

#include "AppRegistry.hpp"
#include "card_icon.hpp"
#include "esp_partition.h"

namespace local_display {
// Each installed image owns two sector-aligned records beyond its verified image.
uint32_t required_space(const ManifestApp &app, const CardIcon *icon);
bool save(const esp_partition_t *partition, const ManifestApp &app,
          const uint8_t *install_id, const CardIcon *icon, bool repair);
bool summary(const InstalledAppRecord &app, char *out, size_t size,
             char *publisher, size_t publisher_size);
bool icon(const InstalledAppRecord &app, CardIcon &out);
}
