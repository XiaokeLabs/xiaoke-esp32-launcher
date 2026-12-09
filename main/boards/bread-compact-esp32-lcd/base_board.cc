#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 bread-compact-esp32-lcd；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "bread-compact-esp32-lcd",
    .width = 240,
    .height = 240,
    .mosi = 4,
    .sclk = 15,
    .cs = -1,
    .dc = 21,
    .reset = 18,
    .backlight = 22,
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
    .action = 19,
    .up = -1,
    .down = 5,
    .back = 0,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 14;
    c.ws = 27;
    c.dout = 33;
    c.mic_bclk = 26;
    c.mic_ws = 25;
    c.din = 32;
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
