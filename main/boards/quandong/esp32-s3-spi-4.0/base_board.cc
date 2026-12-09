#include "voice/audio.hpp"
#include <cstring>
// 屏幕、按键及供电配置取自锁定小智上游 quandong/esp32-s3-spi-4.0。
// Base 不链接音频、聊天或电机；仅编译本板实际使用的屏幕与输入驱动。
#include "touch_spi_board.hpp"
#include "esp_lcd_st7796.h"
#include "esp_lcd_touch_ft5x06.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-spi-4.0",
    .width = 320,
    .height = 480,
    .mosi = 11,
    .sclk = 12,
    .cs = 10,
    .dc = 46,
    .reset = -1,
    .backlight = 45,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
    .back = -1,
};
const TouchConfig kTouch{
    .sda = 16,
    .scl = 15,
    .reset = 18,
    .interrupt = 17,
    .x_max = 320,
    .y_max = 480,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 400000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}

class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 16;
    c.scl = 15;
    c.mclk = 4;
    c.bclk = 5;
    c.ws = 7;
    c.dout = 8;
    c.din = 6;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = true;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7796, kTouch, esp_lcd_touch_new_i2c_ft5x06) {}
};

DECLARE_BOARD(HardwareBoard)
