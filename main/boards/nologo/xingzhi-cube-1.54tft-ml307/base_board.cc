#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 nologo/xingzhi-cube-1.54tft-ml307；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"
#include "ml307_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "xingzhi-cube-1.54tft-ml307",
    .width = 240,
    .height = 240,
    .mosi = 10,
    .sclk = 9,
    .cs = 14,
    .dc = 8,
    .reset = 18,
    .backlight = 13,
    .spi_mode = 3,
    .clock_hz = 80000000,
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
class HardwareBoard final : public Ml307Board<SpiBoard> {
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

    HardwareBoard() : Ml307Board(12, 11, -1, kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        SetOutput(21, true);
    }
};
DECLARE_BOARD(HardwareBoard)
