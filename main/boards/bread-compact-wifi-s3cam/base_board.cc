#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 bread-compact-wifi-s3cam；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "bread-compact-wifi-s3cam",
    .width = 240,
    .height = 320,
    .mosi = 20,
    .sclk = 19,
    .cs = 45,
    .dc = 47,
    .reset = 21,
    .backlight = 38,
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
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 40;
    c.ws = 41;
    c.dout = 39;
    c.mic_bclk = 2;
    c.mic_ws = 1;
    c.din = 42;
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
