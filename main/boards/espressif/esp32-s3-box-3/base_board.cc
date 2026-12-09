#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 espressif/esp32-s3-box-3；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"
#include "esp_lcd_ili9341.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp-box-3",
    .width = 320,
    .height = 240,
    .mosi = 6,
    .sclk = 7,
    .cs = 5,
    .dc = 4,
    .reset = 48,
    .backlight = 47,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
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
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 18;
    c.mclk = 2;
    c.bclk = 17;
    c.ws = 45;
    c.dout = 15;
    c.din = 16;
    c.pa = 46;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_ili9341) {}
};
DECLARE_BOARD(HardwareBoard)
