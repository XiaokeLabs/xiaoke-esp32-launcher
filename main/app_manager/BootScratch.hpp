#pragma once
#include "PartitionTableRead.hpp"
#include "PartitionTableWrite.hpp"
#include "../../bootloader_components/native_boot/handoff.h"

namespace native_boot {
// Caller holds write_mutex and has verified the live table, including its MD5.
// An armed handoff still belongs to the bootloader, even on a failed launch.
inline bool clear_retired_locked(const partition_table::RawTable &table, int count) {
    const auto *running = esp_ota_get_running_partition();
    if (!running || running->type != ESP_PARTITION_TYPE_APP ||
        running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY ||
        running->address != 0x20000 || !running->size) return false;
    bool factory = false;
    for (int i = 0; i < count; ++i) {
        const auto &entry = table[i];
        if (entry.pos.offset < XK_HANDOFF + XK_SECTOR &&
            uint64_t(entry.pos.offset) + entry.pos.size > XK_BACKUP) return false;
        if (entry.type == running->type && entry.subtype == running->subtype &&
            entry.pos.offset == running->address && entry.pos.size == running->size) factory = true;
    }
    xk_boot_handoff_t ticket{};
    if (!factory || esp_flash_read(nullptr, &ticket, XK_HANDOFF, sizeof(ticket)) != ESP_OK ||
        ticket.magic == XK_BOOT_MAGIC) return false;

    // A reset during erase can leave any prefix blank. Check the whole sector
    // and verify the ticket sector before touching the recovery copy.
    for (uint32_t address : {XK_HANDOFF, XK_BACKUP}) {
        for (int pass = 0; ; ++pass) {
            uint32_t block[64];
            bool blank = true;
            for (size_t at = 0; at < XK_SECTOR; at += sizeof(block)) {
                if (esp_flash_read(nullptr, block, address + at, sizeof(block)) != ESP_OK) return false;
                if (std::any_of(std::begin(block), std::end(block),
                                [](uint32_t word) { return word != UINT32_MAX; })) {
                    blank = false;
                    break;
                }
            }
            if (blank) break;
            if (pass || esp_flash_erase_region(nullptr, address, XK_SECTOR) != ESP_OK) return false;
        }
    }
    return true;
}

inline bool clear_retired() {
    auto table = std::unique_ptr<partition_table::RawTable>(new (std::nothrow) partition_table::RawTable);
    const std::lock_guard<std::mutex> guard(partition_table::write_mutex);
    int count = 0;
    return table && partition_table::ReadChecksummed(*table, count) && clear_retired_locked(*table, count);
}
} // namespace native_boot
