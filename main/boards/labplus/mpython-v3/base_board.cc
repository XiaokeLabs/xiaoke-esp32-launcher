#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 labplus/mpython-v3；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "labplus-mpython-v3",
    .width = 320,
    .height = 172,
    .mosi = 37,
    .sclk = 36,
    .cs = 34,
    .dc = 35,
    .reset = -1,
    .backlight = 33,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 0,
    .offset_y = 34,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = true,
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
    c.codec = VoiceAudioConfig::Codec::Es8388;
    c.sda = 44;
    c.scl = 43;
    c.mclk = 39;
    c.bclk = 41;
    c.ws = 42;
    c.dout = 38;
    c.din = 40;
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
