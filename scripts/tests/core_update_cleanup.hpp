#pragma once
#include "CoreUpdate.hpp"
#include "AppRegistry.hpp"
#include "esp_ota_ops.h"
#include <cstdint>
#include <vector>
#include <memory>
#include "pending_layout.inc"

struct esp_partition_info_t {
    uint16_t magic;
    uint8_t type, subtype;
    struct { uint32_t offset, size; } pos;
    uint8_t label[16];
    uint32_t flags;
};
class AppManager {
public:
    bool running_from_factory() const;
    bool clear_install_request();
    bool load_pending_layout(PendingLayout*, bool*) const;
};
int esp_flash_get_size(void*,uint32_t*);
bool read_current_table(std::vector<esp_partition_info_t>*,uint32_t);
bool write_dynamic_table(const std::vector<esp_partition_info_t>&);
bool erase_package_cache(const PendingLayout&);
bool erase_installed_partition(const esp_partition_info_t&);
bool http_finish_core_update(AppManager*);
