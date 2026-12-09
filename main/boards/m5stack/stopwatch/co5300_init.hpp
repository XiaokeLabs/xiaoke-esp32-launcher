// SPDX-License-Identifier: MIT
// 原厂 CO5300 表，不替换成其它 AMOLED 的参数。
#pragma once
#include "esp_lcd_co5300.h"
namespace stopwatch_lcd {
constexpr uint8_t data0[] = {0x00};
constexpr uint8_t data1[] = {0x80};
constexpr uint8_t data2[] = {0x55};
constexpr uint8_t data3[] = {0x00};
constexpr uint8_t data4[] = {0x20};
constexpr uint8_t data5[] = {0xFF};
constexpr uint8_t data6[] = {0xFF};
constexpr uint8_t data7[] = {0x00, 0x00, 0x01, 0xD1};
constexpr uint8_t data8[] = {0x00, 0x00, 0x01, 0xD1};
constexpr uint8_t data9[] = {0x00};
constexpr uint8_t data10[] = {0x00};
const co5300_lcd_init_cmd_t kInit[] = {
    {0xFE, data0, 0, 0},
    {0xC4, data1, 1, 0},
    {0x3A, data2, 0, 10},
    {0x35, data3, 0, 10},
    {0x53, data4, 1, 10},
    {0x51, data5, 1, 10},
    {0x63, data6, 1, 10},
    {0x2A, data7, 4, 0},
    {0x2B, data8, 4, 0},
    {0x11, data9, 0, 120},
    {0x29, data10, 0, 20},
};
const co5300_vendor_config_t kVendor = [] {
    co5300_vendor_config_t config{}; config.init_cmds = kInit;
    config.init_cmds_size = sizeof(kInit)/sizeof(kInit[0]);
    config.flags.use_qspi_interface = 1; return config;
}();
}
