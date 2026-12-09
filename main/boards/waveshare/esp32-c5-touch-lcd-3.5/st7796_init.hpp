// MIT: pinned Xiaozhi factory ST7796 command sequence; see UPSTREAM.json.
#pragma once
#include "esp_lcd_st7796.h"
namespace c5_lcd35 {
inline const st7796_lcd_init_cmd_t kInit[] = {
    {0x11, nullptr, 0, 100},
    {0x36, "\x08", 1, 0},
    {0x3A, "\x55", 1, 0},
    {0x11, nullptr, 0, 120},
    {0x3A, "\x05", 1, 0},
    {0xF0, "\xC3", 1, 0},
    {0xF0, "\x96", 1, 0},
    {0xB4, "\x01", 1, 0},
    {0xB7, "\xC6", 1, 0},
    {0xC0, "\x80\x45", 2, 0},
    {0xC1, "\x13", 1, 0},
    {0xC2, "\xA7", 1, 0},
    {0xC5, "\x0A", 1, 0},
    {0xE8, "\x40\x8A\x00\x00\x29\x19\xA5\x33", 8, 0},
    {0xE0, "\xD0\x08\x0F\x06\x06\x33\x30\x33\x47\x17\x13\x13\x2B\x31", 14, 0},
    {0xE1, "\xD0\x0A\x11\x0B\x09\x07\x2F\x33\x47\x38\x15\x16\x2C\x32", 14, 0},
    {0xF0, "\x3C", 1, 0},
    {0xF0, "\x69", 1, 120},
    {0x21, nullptr, 0, 0},
    {0x29, nullptr, 0, 0},
};
inline const st7796_vendor_config_t kVendor{.init_cmds=kInit,.init_cmds_size=sizeof(kInit)/sizeof(kInit[0]),.flags={.use_mipi_interface=0}};
}
