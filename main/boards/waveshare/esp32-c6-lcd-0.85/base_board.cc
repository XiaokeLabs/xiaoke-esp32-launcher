#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 waveshare/esp32-c6-lcd-0.85；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-c6-lcd-0.85",
    .width = 128,
    .height = 128,
    .mosi = 2,
    .sclk = 1,
    .cs = 5,
    .dc = 3,
    .reset = 4,
    .backlight = 6,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 2,
    .offset_y = 3,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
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
    c.pa = 15;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
