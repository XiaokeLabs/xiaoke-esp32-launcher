#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 nologo/xingzhi-abs-2.0；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "xingzhi-abs-2.0",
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
    .up = 45,
    .down = 2,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 41;
    c.scl = 42;
    c.mclk = 5;
    c.bclk = 6;
    c.ws = 4;
    c.dout = 15;
    c.din = 17;
    c.pa = 21;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        SetOutput(47, true);  // Power_Control
        SetOutput(3, false);  // Vibration motor stays off until requested.
    }
};
DECLARE_BOARD(HardwareBoard)
