#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 freenove-esp32s3-display-2.8-lcd；只保留 Base
// 显示、输入和电源。
#include "esp_lcd_ili9341.h"
#include "esp_lcd_touch_ft5x06.h"
#include "i2c_registers.hpp"
#include "touch_spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "freenove-esp32s3-display-2.8-lcd",
    .width = 320,
    .height = 240,
    .mosi = 11,
    .sclk = 12,
    .cs = 10,
    .dc = 46,
    .reset = -1,
    .backlight = 45,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = true,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 16,
    .scl = 15,
    .reset = -1,
    .interrupt = -1,
    .x_max = 320,
    .y_max = 240,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 100000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
} // namespace
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 16, 15, 4, 5, 7, 8, 6, 1, 48, true, true};
    return true;
  }

  HardwareBoard()
      : TouchSpiBoard(kConfig, esp_lcd_new_panel_ili9341, kTouch,
                      esp_lcd_touch_new_i2c_ft5x06) {}
};
DECLARE_BOARD(HardwareBoard)
