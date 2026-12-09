#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 genjutech-s3-1.54tft；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "genjutech-s3-1.54tft",
    .width = 240,
    .height = 240,
    .mosi = 3,
    .sclk = 4,
    .cs = 6,
    .dc = 5,
    .reset = 7,
    .backlight = 2,
    .spi_mode = 3,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = 42,
    .down = 41,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 9;
    c.scl = 8;
    c.mclk = 14;
    c.bclk = 13;
    c.ws = 11;
    c.dout = 10;
    c.din = 12;
    c.pa = 21;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    c.keep_pa = true;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
