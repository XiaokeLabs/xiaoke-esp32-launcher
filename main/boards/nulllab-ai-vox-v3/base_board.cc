#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 nulllab-ai-vox-v3；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "nulllab-ai-vox-v3",
    .width = 240,
    .height = 240,
    .mosi = 21,
    .sclk = 17,
    .cs = 15,
    .dc = 14,
    .reset = -1,
    .backlight = 16,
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
    .up = 46,
    .down = 45,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 13;
    c.scl = 12;
    c.mclk = 11;
    c.bclk = 10;
    c.ws = 8;
    c.dout = 7;
    c.din = 9;
    c.pa = -1;
    c.address = 48;
    c.use_mclk = true;
    c.mclk_multiple = 128;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
