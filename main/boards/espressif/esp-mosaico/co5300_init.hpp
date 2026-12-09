#pragma once
#include "esp_lcd_co5300.h"
namespace mosaico_lcd {
constexpr uint8_t data0[] = {0x20};
constexpr uint8_t data1[] = {0x10};
constexpr uint8_t data2[] = {0xA0};
constexpr uint8_t data3[] = {0x00};
constexpr uint8_t data4[] = {0x80};
constexpr uint8_t data5[] = {0x55};
constexpr uint8_t data6[] = {0x00};
constexpr uint8_t data7[] = {0x20};
constexpr uint8_t data8[] = {0xFF};
constexpr uint8_t data9[] = {0xFF};
constexpr uint8_t data10[] = {0x00, 0x00, 0x01, 0xDF};
constexpr uint8_t data11[] = {0x00, 0x00, 0x01, 0xDF};
static const co5300_lcd_init_cmd_t kCo5300InitCommands[] = {
    {0x11, nullptr, 0, 600}, {0xFE, data0, 1, 0},     {0x19, data1, 1, 0},
    {0x1C, data2, 1, 0},     {0xFE, data3, 1, 0},     {0xC4, data4, 1, 0},
    {0x3A, data5, 1, 0},     {0x35, data6, 1, 0},     {0x53, data7, 1, 0},
    {0x51, data8, 1, 0},     {0x63, data9, 1, 0},     {0x2A, data10, 4, 0},
    {0x2B, data11, 4, 0},    {0x29, nullptr, 0, 600},
};
static const co5300_vendor_config_t kVendor = [] {
  co5300_vendor_config_t config{};
  config.init_cmds = kCo5300InitCommands;
  config.init_cmds_size =
      sizeof(kCo5300InitCommands) / sizeof(kCo5300InitCommands[0]);
  config.flags.use_qspi_interface = true;
  return config;
}();
} // namespace mosaico_lcd
