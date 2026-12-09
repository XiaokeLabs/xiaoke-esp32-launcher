#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 lc-s3-wifi-1.54tft；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "lc-s3-wifi-1.54tft",
    .width = 240,
    .height = 240,
    .mosi = 15,
    .sclk = 14,
    .cs = 13,
    .dc = 10,
    .reset = 16,
    .backlight = 21,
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
    .up = 40,
    .down = 39,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 7, 6, 5, 4, 2, 1, 3, 8, 0x30, true};
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
