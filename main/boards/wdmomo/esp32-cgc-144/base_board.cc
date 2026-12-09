#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 wdmomo/esp32-cgc-144；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-cgc-144",
    .width = 128,
    .height = 128,
    .mosi = 23,
    .sclk = 18,
    .cs = 5,
    .dc = 2,
    .reset = -1,
    .backlight = 4,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 2,
    .offset_y = 3,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = 13,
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
