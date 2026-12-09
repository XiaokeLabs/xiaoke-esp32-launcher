#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 lckfb/szpi-esp32c3；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "lichuang-c3-dev",
    .width = 320,
    .height = 240,
    .mosi = 5,
    .sclk = 3,
    .cs = 4,
    .dc = 6,
    .reset = -1,
    .backlight = 2,
    .spi_mode = 2,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 9,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 0;
    c.scl = 1;
    c.mclk = 10;
    c.bclk = 8;
    c.ws = 12;
    c.dout = 11;
    c.din = 7;
    c.pa = 13;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
