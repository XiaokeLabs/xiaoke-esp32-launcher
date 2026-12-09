#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 quandong/esp32-s3-spi-2.8；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"
#include "esp_lcd_ili9341.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "quandong-s3-dev",
    .width = 320,
    .height = 240,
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
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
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

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_ili9341) {}
};
DECLARE_BOARD(HardwareBoard)
