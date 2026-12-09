#include "voice/audio.hpp"
// 引脚和屏幕参数来自锁定上游 du-chatx；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "du-chatx",
    .width = 128,
    .height = 160,
    .mosi = 18,
    .sclk = 17,
    .cs = 16,
    .dc = 8,
    .reset = 20,
    .backlight = 9,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 2,
    .offset_y = 1,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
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
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 42;
    c.ws = 2;
    c.dout = 40;
    c.mic_bclk = 38;
    c.mic_ws = 39;
    c.din = 7;
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        SetOutput(1, true);
    }
};
DECLARE_BOARD(HardwareBoard)
