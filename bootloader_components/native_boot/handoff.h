#pragma once
#include <stdint.h>

// Reserved alignment gap between Core phy_init (ends at 0x12000) and factory (0x20000).
enum { XK_TABLE = 0x8000, XK_BACKUP = 0x12000, XK_HANDOFF = 0x13000, XK_SECTOR = 4096 };
#define XK_BOOT_MAGIC UINT32_C(0x584b4231)
typedef struct {
    uint32_t magic, core_crc, app_crc, used;
} xk_boot_handoff_t;
