#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 lceda-course-examples/eda-tv-pro；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "eda-tv-pro",
    .width = 240,
    .height = 240,
    .mosi = 11,
    .sclk = 12,
    .cs = -1,
    .dc = 47,
    .reset = 48,
    .backlight = 38,
    .spi_mode = 2,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 21,
    .up = -1,
    .down = 40,
    .back = 0,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
