#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 nologo/xingzhi-metal-1.54-wifi；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_cst816s.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "xingzhi-metal-1.54-wifi",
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
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 41,
    .scl = 42,
    .reset = -1,
    .interrupt = -1,
    .x_max = 240,
    .y_max = 240,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 100000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}
class HardwareBoard final : public TouchSpiBoard {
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

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    void InitializePower() override { SetOutput(48, true); }
};
DECLARE_BOARD(HardwareBoard)
