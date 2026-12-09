#include "handoff.h"
#include "bootloader_flash_priv.h"
#include "bootloader_utility.h"
#include "esp_rom_crc.h"
#include "esp_rom_sys.h"
#include "esp_flash_partitions.h"
#include <stddef.h>

void bootloader_hooks_include(void) {}

// An interrupted restore retains the snapshot until the live table verifies.
static uint32_t sector[XK_SECTOR / sizeof(uint32_t)];

static bool read_matching(uint32_t address, uint32_t crc) {
    int count = 0;
    return bootloader_flash_read(address, sector, sizeof(sector), false) == ESP_OK &&
        esp_rom_crc32_le(0, (const uint8_t *)sector, sizeof(sector)) == crc &&
        esp_partition_table_verify((const esp_partition_info_t *)sector, false, &count) == ESP_OK && count > 0;
}

// During preparation the live Core table stays valid even if power is lost while
// erasing the previous ticket. Its protected factory entry never appears in an App view.
static bool live_core(void) {
    int count = 0;
    esp_partition_info_t *table = (esp_partition_info_t *)sector;
    if (bootloader_flash_read(XK_TABLE, sector, sizeof(sector), false) != ESP_OK ||
        esp_partition_table_verify(table, false, &count) != ESP_OK || count < 1 ||
        table[count].magic != ESP_PARTITION_MAGIC_MD5) return false;
    for (int i = 0; i < count; ++i)
        if (table[i].type == PART_TYPE_APP && table[i].subtype == PART_SUBTYPE_FACTORY &&
            table[i].pos.offset == 0x20000) return true;
    return false;
}

void bootloader_after_init(void) {
    xk_boot_handoff_t state;
    if (bootloader_flash_read(XK_HANDOFF, &state, sizeof(state), false) != ESP_OK) bootloader_reset();
    if (state.magic != XK_BOOT_MAGIC) return;
    const unsigned reason = esp_rom_get_reset_reason(0);
    if (state.used == UINT32_MAX && (reason == RESET_REASON_CORE_SW || reason == RESET_REASON_CPU0_SW) &&
        read_matching(XK_TABLE, state.app_crc)) {
        state.used = 0;
        uint32_t written = UINT32_MAX;
        const unsigned address = XK_HANDOFF + offsetof(xk_boot_handoff_t, used);
        if (bootloader_flash_write(address, &state.used, sizeof(written), false) != ESP_OK ||
            bootloader_flash_read(address, &written, sizeof(written), false) != ESP_OK || written) bootloader_reset();
        return;
    }
    if (!live_core()) {
        if (!read_matching(XK_BACKUP, state.core_crc) ||
            bootloader_flash_erase_sector(XK_TABLE / XK_SECTOR) != ESP_OK ||
            bootloader_flash_write(XK_TABLE, sector, sizeof(sector), false) != ESP_OK ||
            !read_matching(XK_TABLE, state.core_crc)) bootloader_reset();
    }
    uint32_t retired = 0;
    if (bootloader_flash_write(XK_HANDOFF, &retired, sizeof(retired), false) != ESP_OK) bootloader_reset();
}
