#include "voice/audio.hpp"
#include <cstring>
// 只移植本板显示、原生输入与供电；不启动聊天、音频、摄像或动作控制。
#include "touch_spi_board.hpp"
#include "esp_lcd_touch_cst816s.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-touch-lcd-1.54",
    .width = 240,
    .height = 240,
    .mosi = 39,
    .sclk = 38,
    .cs = 21,
    .dc = 45,
    .reset = 40,
    .backlight = 46,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 5,
    .up = 4,
    .down = 0,
};
const TouchConfig kTouch{
    .sda = 42,
    .scl = 41,
    .reset = 47,
    .interrupt = 48,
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
    c.sda = 42;
    c.scl = 41;
    c.mclk = 8;
    c.bclk = 9;
    c.ws = 10;
    c.dout = 12;
    c.din = 11;
    c.pa = 7;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    // 原生电源自保持脚，必须在亮屏/联网前拉高。
    void InitializePower() override { SetOutput(2, true); }
};
DECLARE_BOARD(HardwareBoard)
