#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 mixgo-nova；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "mixgo-nova",
    .width = 128,
    .height = 160,
    .mosi = 40,
    .sclk = 41,
    .cs = 45,
    .dc = 18,
    .reset = -1,
    .backlight = 14,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 2,
    .offset_y = 1,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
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
    c.codec = VoiceAudioConfig::Codec::Es8374;
    c.sda = 37;
    c.scl = 36;
    c.mclk = 35;
    c.bclk = 34;
    c.ws = 47;
    c.dout = 48;
    c.din = 33;
    c.pa = -1;
    c.address = 32;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
