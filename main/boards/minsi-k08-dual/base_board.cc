#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 minsi-k08-dual；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "minsi-k08-dual",
    .width = 240,
    .height = 240,
    .mosi = 17,
    .sclk = 8,
    .cs = -1,
    .dc = 15,
    .reset = 16,
    .backlight = 7,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 80,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = 47,
    .down = 46,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 5;
    c.ws = 6;
    c.dout = 4;
    c.mic_bclk = 10;
    c.mic_ws = 9;
    c.din = 18;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
