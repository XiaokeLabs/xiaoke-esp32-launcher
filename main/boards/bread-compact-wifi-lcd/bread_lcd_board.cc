#include "voice/audio.hpp"
#include "spi_board.hpp"
#include "board_config.h"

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
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = BOARD_BTN_BACK_GPIO,
    .up = -1,
    .down = -1,
};
}
class BreadCompactWifiLcd final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15; c.ws = 16; c.dout = 7;
    c.mic_bclk = 5; c.mic_ws = 4; c.din = 6;
    return true;
  }
    BreadCompactWifiLcd() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(BreadCompactWifiLcd)
