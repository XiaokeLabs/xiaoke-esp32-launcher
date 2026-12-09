// SPDX-License-Identifier: MIT
// ST7735 power/gamma values follow the pinned 78/xiaozhi-esp32 ESP-HI port
// (a78ca19d5bc9a12ee0853b9f509530276d36aa03). Display address offsets belong
// to this reviewed 0.96-inch module, not to the ESP-HI board pin map.
#pragma once
#include "esp_lcd_ili9341.h"
#include <cstdint>

namespace xiaoke_st7735 {
constexpr int kWidth = 160, kHeight = 80;
constexpr int kOffsetX = 0, kOffsetY = 24;
constexpr int kClockHz = 4000000;
constexpr bool kSwapXY = true, kMirrorX = true, kMirrorY = false;
constexpr bool kInvert = true, kBgr = true;
// Normal scan timing confirmed on the exact module without changing SPI.
constexpr uint8_t kNormalScan[] = {0x01, 0x2c, 0x2d};

inline esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,
                             const esp_lcd_panel_dev_config_t *original,
                             esp_lcd_panel_handle_t *result) {
  static const uint8_t b2[] = {0x05, 0x3a, 0x3a};
  static const uint8_t b3[] = {0x05, 0x3a, 0x3a, 0x05, 0x3a, 0x3a};
  static const uint8_t b4[] = {0x03};
  static const uint8_t c0[] = {0x44, 0x04, 0x04};
  static const uint8_t c1[] = {0xc0};
  static const uint8_t c2[] = {0x0d, 0x00};
  static const uint8_t c3[] = {0x8d, 0x6a};
  static const uint8_t c4[] = {0x8d, 0xee};
  static const uint8_t c5[] = {0x08};
  static const uint8_t e0[] = {0x0f, 0x10, 0x03, 0x03, 0x07, 0x02, 0x00, 0x02,
                               0x07, 0x0c, 0x13, 0x38, 0x0a, 0x0e, 0x03, 0x10};
  static const uint8_t e1[] = {0x10, 0x0b, 0x04, 0x04, 0x10, 0x03, 0x00, 0x03,
                               0x03, 0x09, 0x17, 0x33, 0x0b, 0x0c, 0x06, 0x10};
  static const uint8_t color[] = {0x05}; // ST7735 RGB565, not ILI9341's 0x55.
  static const ili9341_lcd_init_cmd_t commands[] = {
      {0xb1, kNormalScan, sizeof(kNormalScan), 0}, {0xb2, b2, sizeof(b2), 0},
      {0xb3, b3, sizeof(b3), 0},       {0xb4, b4, sizeof(b4), 0},
      {0xc0, c0, sizeof(c0), 0},       {0xc1, c1, sizeof(c1), 0},
      {0xc2, c2, sizeof(c2), 0},       {0xc3, c3, sizeof(c3), 0},
      {0xc4, c4, sizeof(c4), 0},       {0xc5, c5, sizeof(c5), 0},
      {0xe0, e0, sizeof(e0), 0},       {0xe1, e1, sizeof(e1), 0},
      {0x3a, color, sizeof(color), 0},
  };
  // Use the SDK-compatible MIPI panel operations with this complete ST7735
  // sequence. No ILI9341 power/gamma defaults are sent to the ST7735.
  static const ili9341_vendor_config_t vendor{
      commands, sizeof(commands) / sizeof(commands[0])};
  auto config = *original;
  config.vendor_config = const_cast<ili9341_vendor_config_t *>(&vendor);
  return esp_lcd_new_panel_ili9341(io, &config, result);
}
} // namespace xiaoke_st7735
