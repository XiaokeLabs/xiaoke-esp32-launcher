#include "voice/audio.hpp"
#include <cstring>
// 只移植本板显示、原生输入与供电；不启动聊天、音频、摄像或动作控制。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-lcd-0.85",
    .width = 128,
    .height = 128,
    .mosi = 39,
    .sclk = 38,
    .cs = 21,
    .dc = 45,
    .reset = 40,
    .backlight = 46,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 2,
    .offset_y = 1,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
    .backlight_active_low = false,
    .action = 5,
    .up = 4,
    .down = 0,
};
}
class HardwareBoard final : public SpiBoard {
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

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    // 原生电源自保持脚，必须在亮屏/联网前拉高。
    void InitializePower() override { SetOutput(2, true); }
};
DECLARE_BOARD(HardwareBoard)
