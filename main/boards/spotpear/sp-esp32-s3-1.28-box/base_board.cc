#include "voice/audio.hpp"
#include <cstring>
// 精确硬件参数源自锁定上游；机器人、舵机、音频与聊天均不链接到 Base。
#include "touch_spi_board.hpp"
#include "esp_lcd_gc9a01.h"
#include "esp_lcd_touch_cst816s.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "sp-esp32-s3-1.28-box",
    .width = 240,
    .height = 240,
    .mosi = 2,
    .sclk = 4,
    .cs = 5,
    .dc = 47,
    .reset = 38,
    .backlight = 42,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 11,
    .scl = 7,
    .reset = 6,
    .interrupt = 12,
    .x_max = 240,
    .y_max = 240,
    .address = 0x15,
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
    c.sda = 15;
    c.scl = 14;
    c.mclk = 16;
    c.bclk = 9;
    c.ws = 45;
    c.dout = 8;
    c.din = 10;
    c.pa = 46;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_gc9a01, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
    bool RoundDisplay() const override { return true; }
protected:
    void InitializePower() override { SetOutput(3, true); }
};
DECLARE_BOARD(HardwareBoard)
