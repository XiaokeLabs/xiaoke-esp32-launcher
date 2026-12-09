#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 espressif/esp-sparkbot；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp-sparkbot",
    .width = 240,
    .height = 240,
    .mosi = 47,
    .sclk = 21,
    .cs = 44,
    .dc = 43,
    .reset = -1,
    .backlight = 46,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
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
    c.mclk = 45;
    c.bclk = 39;
    c.ws = 41;
    c.dout = 42;
    c.din = 40;
    c.pa = 46;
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
