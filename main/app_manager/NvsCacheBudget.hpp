#pragma once

#include "nvs.h"
#include <cstddef>

namespace nvs_cache {
inline constexpr char display_namespace[] = "xk_display";
// An install must be able to stage its manifest, layout and a replacement
// registry/receipt while previous values are still live. IDF excludes its
// garbage-collection page only from available_entries.
inline bool can_cache(size_t bytes) {
    constexpr size_t install_reserve = 200;
    const size_t blob_entries = 2 + (bytes + 31) / 32;
    nvs_stats_t stats{};
    return nvs_get_stats(nullptr, &stats) == ESP_OK &&
           stats.available_entries >= install_reserve + blob_entries;
}

// Retry only a storage-capacity error. Both namespaces contain downloadable
// display assets. An empty namespace need not be created for eviction.
template<class Write> esp_err_t with_cache_reclaim(Write write) {
    auto err = write();
    constexpr const char *caches[] = {display_namespace, "xk_title_v1"};
    for (const char *name : caches) {
        if (err != ESP_ERR_NVS_NOT_ENOUGH_SPACE) break;
        nvs_handle_t cache;
        if (nvs_open(name, NVS_READONLY, &cache) != ESP_OK) continue;
        nvs_close(cache);
        if (nvs_open(name, NVS_READWRITE_PURGE, &cache) != ESP_OK) continue;
        auto reclaimed = nvs_erase_all(cache);
        if (reclaimed == ESP_OK) reclaimed = nvs_commit(cache);
        nvs_close(cache);
        if (reclaimed == ESP_OK) err = write();
    }
    return err;
}
inline esp_err_t write_required(nvs_handle_t handle, const char *key, const void *value, size_t bytes) {
    return with_cache_reclaim([&] { return nvs_set_blob(handle, key, value, bytes); });
}
} // namespace nvs_cache
