#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 surfer-c3-1.14tft；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "surfer-c3-1.14tft",
    .width = 240,
    .height = 135,
    .mosi = 5,
    .sclk = 3,
    .cs = 4,
    .dc = 6,
    .reset = -1,
    .backlight = 13,
    .spi_mode = 0,
    .clock_hz = 80000000,
    .offset_x = 40,
    .offset_y = 53,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 9,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 0, 1, 10, 8, 12, 11, 7, -1, 0x30, true};
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
