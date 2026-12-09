#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 kevin/sp-v4-dev；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "kevin-sp-v4-dev",
    .width = 240,
    .height = 280,
    .mosi = 47,
    .sclk = 21,
    .cs = 14,
    .dc = 45,
    .reset = -1,
    .backlight = 48,
    .spi_mode = 3,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 20,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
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
    c.sda = 4;
    c.scl = 5;
    c.mclk = 42;
    c.bclk = 46;
    c.ws = 1;
    c.dout = 3;
    c.din = 2;
    c.pa = 41;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
