#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 waveshare/esp32-c6-lcd-1.69；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-c6-lcd-1.69",
    .width = 240,
    .height = 280,
    .mosi = 2,
    .sclk = 1,
    .cs = 5,
    .dc = 3,
    .reset = 4,
    .backlight = 6,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 20,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 9,
    .up = -1,
    .down = 18,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 7;
    c.mclk = 19;
    c.bclk = 20;
    c.ws = 22;
    c.dout = 23;
    c.din = 21;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    // 电池自保持供电；未拉高 GPIO15 时拔掉 USB 会立即掉电。
    void InitializePower() override { SetOutput(15, true); }
};
DECLARE_BOARD(HardwareBoard)
