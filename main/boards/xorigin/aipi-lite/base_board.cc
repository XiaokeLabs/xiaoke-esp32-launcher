#include "voice/audio.hpp"
#include <cstring>
// 屏幕、按键及供电配置取自锁定小智上游 xorigin/aipi-lite。
// Base 不链接音频、聊天或电机；仅编译本板实际使用的屏幕与输入驱动。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "aipi-lite",
    .width = 128,
    .height = 128,
    .mosi = 17,
    .sclk = 16,
    .cs = 15,
    .dc = 7,
    .reset = 18,
    .backlight = 3,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = false,
    .bgr = true,
    .backlight_active_low = false,
    .action = 42,
    .up = -1,
    .down = -1,
    .back = 1,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 5;
    c.scl = 4;
    c.mclk = 6;
    c.bclk = 14;
    c.ws = 12;
    c.dout = 11;
    c.din = 13;
    c.pa = 9;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        SetOutput(10, true);
    }
};

DECLARE_BOARD(HardwareBoard)
