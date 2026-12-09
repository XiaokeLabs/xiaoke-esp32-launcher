#include "voice/audio.hpp"
// 精确硬件参数源自锁定上游；机器人、舵机、音频与聊天均不链接到 Base。
#include "spi_board.hpp"
#include "esp_lcd_gc9a01.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "movecall-cuican-esp32s3",
    .width = 240,
    .height = 240,
    .mosi = 10,
    .sclk = 12,
    .cs = 13,
    .dc = 14,
    .reset = 11,
    .backlight = 16,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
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
    c = {VoiceAudioConfig::Codec::Es8311, 6, 7, 45, 39, 41, 42, 40, 17, 0x30, true};
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9a01) {}
    bool RoundDisplay() const override { return true; }
};
DECLARE_BOARD(HardwareBoard)
