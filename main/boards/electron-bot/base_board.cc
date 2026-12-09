#include "voice/audio.hpp"
#include <cstring>
// 精确硬件参数源自锁定上游；机器人、舵机、音频与聊天均不链接到 Base。
#include "spi_board.hpp"
#include "esp_lcd_gc9a01.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "electron-bot",
    .width = 240,
    .height = 240,
    .mosi = 10,
    .sclk = 11,
    .cs = 12,
    .dc = 13,
    .reset = 9,
    .backlight = 46,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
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
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 18;
    c.ws = 8;
    c.dout = 17;
    c.mic_bclk = 42;
    c.mic_ws = 40;
    c.din = 41;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9a01) {}
    bool RoundDisplay() const override { return true; }
};
DECLARE_BOARD(HardwareBoard)
