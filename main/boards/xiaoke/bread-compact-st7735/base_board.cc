#include "board_config.h"
#include "spi_board.hpp"
#include "st7735_panel.hpp"
#include "voice/audio.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = BOARD_TYPE_STR,
    .width = BOARD_LCD_WIDTH,
    .height = BOARD_LCD_HEIGHT,
    .mosi = BOARD_DISPLAY_MOSI_GPIO,
    .sclk = BOARD_DISPLAY_CLK_GPIO,
    .cs = BOARD_DISPLAY_CS_GPIO,
    .dc = BOARD_DISPLAY_DC_GPIO,
    .reset = BOARD_DISPLAY_RST_GPIO,
    .backlight = BOARD_DISPLAY_BL_GPIO,
    .spi_mode = 0,
    .clock_hz = xiaoke_st7735::kClockHz,
    .offset_x = xiaoke_st7735::kOffsetX,
    .offset_y = xiaoke_st7735::kOffsetY,
    .mirror_x = xiaoke_st7735::kMirrorX,
    .mirror_y = xiaoke_st7735::kMirrorY,
    .swap_xy = xiaoke_st7735::kSwapXY,
    .invert = xiaoke_st7735::kInvert,
    .bgr = xiaoke_st7735::kBgr,
    .backlight_active_low = false,
    .action = BOARD_BTN_BACK_GPIO,
    .up = -1,
    .down = -1,
};
}
class BreadSt7735 final : public SpiBoard {
public:
  BreadSt7735() : SpiBoard(kConfig, xiaoke_st7735::CreatePanel) {}
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    return true;
  }
};
DECLARE_BOARD(BreadSt7735)
