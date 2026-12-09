#include "voice/audio.hpp"
#include <cstring>
// 屏幕、按键及供电配置取自锁定小智上游 magiclick/2p4。
// Base 不链接音频、聊天或电机；仅编译本板实际使用的屏幕与输入驱动。
#include "spi_board.hpp"
#include "esp_lcd_nv3023.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "magiclick-2p4",
    .width = 128,
    .height = 128,
    .mosi = 15,
    .sclk = 16,
    .cs = 17,
    .dc = 18,
    .reset = 14,
    .backlight = 13,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
    .backlight_active_low = false,
    .action = 21,
    .up = 0,
    .down = 47,
    .back = -1,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 5;
    c.scl = 6;
    c.mclk = 8;
    c.bclk = 9;
    c.ws = 11;
    c.dout = 12;
    c.din = 10;
    c.pa = 4;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_nv3023) {}
protected:
    void InitializePower() override {
        SetOutput(39, false);
    }
};

DECLARE_BOARD(HardwareBoard)
