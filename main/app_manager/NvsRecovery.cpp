#include "NvsRecovery.hpp"
#include "nvs_bootloader_private.h"
#include "nvs_platform.hpp"
#include <algorithm>
#include <cstring>

// IDF marks the entire span ERASED before zeroing the header and payload.
// After a reset the header may already be gone, so namespace purge alone
// cannot find the remaining payload. Only the entry bitmap owns that fact.
bool finish_interrupted_nvs_purge() {
    nvs::Lock lock;
    const auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_NVS, NVS_DEFAULT_PART_NAME);
    if (!part || part->readonly || part->encrypted || part->size % NVS_CONST_PAGE_SIZE) return false;

    constexpr size_t entry = NVS_CONST_ENTRY_SIZE;
    alignas(4) uint8_t buffer[16 * entry];
    for (size_t page = 0; page < part->size / NVS_CONST_PAGE_SIZE; ++page) {
        nvs_bootloader_page_header_t header{};
        const auto err = nvs_bootloader_read_page_header(part, page, &header);
        if (err == ESP_ERR_NVS_INVALID_STATE) continue; // Blank or invalid CRC.
        if (err != ESP_OK) return false;
        if (header.nvs_format_version != NVS_CONST_NVS_VERSION ||
            (header.page_state != NVS_CONST_PAGE_STATE_ACTIVE &&
             header.page_state != NVS_CONST_PAGE_STATE_FULL)) continue;
        nvs_bootloader_page_entry_states_t states{};
        if (nvs_bootloader_read_page_entry_states(part, page, &states) != ESP_OK) return false;
        for (size_t i = 0; i < NVS_CONST_ENTRY_COUNT;) {
            if (NVS_BOOTLOADER_GET_ENTRY_STATE((&states), i) != NVS_CONST_ENTRY_STATE_ERASED) {
                ++i;
                continue;
            }
            const size_t first = i++;
            while (i < NVS_CONST_ENTRY_COUNT && (i - first) * entry < sizeof(buffer) &&
                   NVS_BOOTLOADER_GET_ENTRY_STATE((&states), i) == NVS_CONST_ENTRY_STATE_ERASED) ++i;
            const size_t offset = page * NVS_CONST_PAGE_SIZE + NVS_CONST_PAGE_ENTRY_DATA_OFFSET + first * entry;
            const size_t bytes = (i - first) * entry;
            if (esp_partition_read_raw(part, offset, buffer, bytes) != ESP_OK) return false;
            if (std::all_of(buffer, buffer + bytes, [](uint8_t b) { return !b; })) continue;
            nvs_bootloader_page_entry_states_t check{};
            if (nvs_bootloader_read_page_entry_states(part, page, &check) != ESP_OK ||
                std::memcmp(&check, &states, sizeof(states))) return false;
            std::memset(buffer, 0, bytes);
            if (esp_partition_write_raw(part, offset, buffer, bytes) != ESP_OK ||
                esp_partition_read_raw(part, offset, buffer, bytes) != ESP_OK ||
                !std::all_of(buffer, buffer + bytes, [](uint8_t b) { return !b; })) return false;
        }
    }
    return true;
}
