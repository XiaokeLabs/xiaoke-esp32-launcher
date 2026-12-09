#pragma once
#include "AppRegistry.hpp"
#include "PartitionTableRead.hpp"
#include "PartitionTableWrite.hpp"
#include "../../bootloader_components/native_boot/handoff.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "psa/crypto.h"

namespace native_boot {
// Publish the descriptor only after verifying the snapshot. The bootloader consumes it once.
inline bool launch(const InstalledAppRecord &app) {
    using partition_table::RawTable;
    auto core = std::unique_ptr<RawTable>(new (std::nothrow) RawTable);
    auto view = std::unique_ptr<RawTable>(new (std::nothrow) RawTable);
    if (!core || !view || !app.source_app_label[0]) return false;
    const std::lock_guard<std::mutex> guard(partition_table::write_mutex);
    int count = 0;
    if (!partition_table::ReadChecksummed(*core, count)) return false;
    memset(view->data(), 0xff, sizeof(*view));
    size_t used = 0;
    const auto expose = [&](const char *physical, const char *original, bool executable) {
        for (int i = 0; i < count; ++i) {
            auto entry = (*core)[i];
            if (strncmp(reinterpret_cast<const char *>(entry.label), physical, sizeof(entry.label))) continue;
            if (!original[0] || entry.pos.offset < 0x20000 || entry.flags ||
                entry.type != (executable ? ESP_PARTITION_TYPE_APP : ESP_PARTITION_TYPE_DATA)) return false;
            if (executable) {
                if (entry.pos.offset != app.address || entry.pos.size != app.size) return false;
                entry.subtype = ESP_PARTITION_SUBTYPE_APP_OTA_0;
            }
            memset(entry.label, 0, sizeof(entry.label));
            strncpy(reinterpret_cast<char *>(entry.label), original, sizeof(entry.label) - 1);
            (*view)[used++] = entry;
            return true;
        }
        return false;
    };
    if (!expose(app.label, app.source_app_label, true)) return false;
    for (size_t i = 0; i < app.data_count; ++i)
        if (!expose(app.data_labels[i], app.source_labels[i], false)) return false;
    auto &md5 = (*view)[used];
    md5.magic = ESP_PARTITION_MAGIC_MD5;
    size_t written = 0;
    auto *bytes = reinterpret_cast<uint8_t *>(view->data());
    if (psa_hash_compute(PSA_ALG_MD5, bytes, used * sizeof(md5),
                         reinterpret_cast<uint8_t *>(&md5) + ESP_PARTITION_MD5_OFFSET, 16, &written) != PSA_SUCCESS ||
        written != 16 || esp_partition_table_verify(view->data(), true, &count) != ESP_OK ||
        size_t(count) != used) return false;

    const auto *core_bytes = reinterpret_cast<const uint8_t *>(core->data());
    xk_boot_handoff_t state{XK_BOOT_MAGIC, esp_rom_crc32_le(0, core_bytes, sizeof(*core)),
                            esp_rom_crc32_le(0, bytes, sizeof(*view)), UINT32_MAX};
    // The two sectors are outside every partition in the canonical table.
    for (const auto &entry : *core) {
        if (entry.magic != ESP_PARTITION_MAGIC) break;
        if (entry.pos.offset < XK_HANDOFF + XK_SECTOR && uint64_t(entry.pos.offset) + entry.pos.size > XK_BACKUP)
            return false;
    }
    xk_boot_handoff_t check{};
    if (esp_flash_erase_region(nullptr, XK_HANDOFF, XK_SECTOR) != ESP_OK ||
        esp_flash_erase_region(nullptr, XK_BACKUP, XK_SECTOR) != ESP_OK ||
        esp_flash_write(nullptr, core_bytes, XK_BACKUP, sizeof(*core)) != ESP_OK ||
        esp_flash_read(nullptr, core->data(), XK_BACKUP, sizeof(*core)) != ESP_OK ||
        esp_rom_crc32_le(0, core_bytes, sizeof(*core)) != state.core_crc ||
        esp_flash_write(nullptr, &state.core_crc, XK_HANDOFF + offsetof(xk_boot_handoff_t, core_crc),
                        sizeof(state) - sizeof(state.magic)) != ESP_OK ||
        esp_flash_read(nullptr, &check, XK_HANDOFF, sizeof(check)) != ESP_OK ||
        check.core_crc != state.core_crc || check.app_crc != state.app_crc || check.used != UINT32_MAX ||
        esp_flash_write(nullptr, &state.magic, XK_HANDOFF, sizeof(state.magic)) != ESP_OK ||
        esp_flash_read(nullptr, &check, XK_HANDOFF, sizeof(check)) != ESP_OK ||
        memcmp(&state, &check, sizeof(state))) return false;
    // Once armed, reboot even on a partial table write so the bootloader restores Core.
    partition_table::WriteLocked(bytes, sizeof(*view));
    esp_restart();
    return true;
}
} // namespace native_boot
