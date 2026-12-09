#include "voice/audio.hpp"
#include <cstring>
// AtomS3 + Echo Base 的 Base 适配。
// 这里只保留 128x128 GC9A01 显示、GPIO41 原生按键、背光和 Wi-Fi；
// 小智的音频/聊天逻辑仍属于独立 xiaozhi App，不进入 Core。
#include "spi_board.hpp"
#include "esp_lcd_gc9a01.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "atoms3-echo-base",
    .width = 128,
    .height = 128,
    .mosi = 21,
    .sclk = 17,
    .cs = 15,
    .dc = 33,
    .reset = 34,
    .backlight = 16,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 32,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
    .backlight_active_low = false,
    .action = 41,
    .up = -1,
    .down = -1,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 38;
    c.scl = 39;
    c.mclk = -1;
    c.bclk = 8;
    c.ws = 6;
    c.dout = 5;
    c.din = 7;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 1;
    c.use_mclk = false;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9a01) {}
};

DECLARE_BOARD(HardwareBoard)
