#include "voice/audio.hpp"
// 屏幕、按键及供电配置取自锁定小智上游 magiclick/c3。
// Base 不链接音频、聊天或电机；仅编译本板实际使用的屏幕与输入驱动。
#include "spi_board.hpp"
#include "esp_lcd_nv3023.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "magiclick-c3",
    .width = 128,
    .height = 128,
    .mosi = 12,
    .sclk = 13,
    .cs = 20,
    .dc = 21,
    .reset = -1,
    .backlight = 9,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
    .backlight_active_low = true,
    .action = 2,
    .up = -1,
    .down = -1,
    .back = -1,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 3, 4, 5, 6, 8, 10, 7, 11, 0x30, true};
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_nv3023) {}
};

DECLARE_BOARD(HardwareBoard)
