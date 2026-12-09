#include "voice/audio.hpp"
#include <cstring>
// 锁定上游 alientek/atk-dnesp32s3-box0 的 Base 专用适配。
// 只保留供电、显示和输入；传输/商店/网络使用公共实现。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "atk-dnesp32s3-box0",
    .width = 240,
    .height = 240,
    .mosi = 40,
    .sclk = 39,
    .cs = 41,
    .dc = 38,
    .reset = -1,
    .backlight = 42,
    .spi_mode = 0,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 4,
    .up = 3,
    .down = 0,
    .back = -1,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 11;
    c.scl = 12;
    c.mclk = -1;
    c.bclk = 5;
    c.ws = 10;
    c.dout = 9;
    c.din = 6;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        SetOutput(2, true);
    }
};

DECLARE_BOARD(HardwareBoard)
