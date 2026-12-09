#include "voice/audio.hpp"
#include <cstring>
// CHD ESP32-S3 BOX 2.8 寸变体：引脚来自锁定的小智上游配置。
// Base 只使用显示和物理按键；音频、摄像头和聊天逻辑仍属于独立 App。
#include "../touch_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "chd-esp32s3-box",
    .width = 320,
    .height = 240,
    .mosi = 6,
    .sclk = 7,
    .cs = 5,
    .dc = 4,
    .reset = -1,
    .backlight = 47,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = false,
    .bgr = false,
    .backlight_active_low = false,
    .action = 1,
    .up = -1,
    .down = -1,
    .back = 0,
};
}

class HardwareBoard final : public ChdTouchBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 18;
    c.mclk = 2;
    c.bclk = 17;
    c.ws = 45;
    c.dout = 15;
    c.din = 16;
    c.pa = 46;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : ChdTouchBoard(kConfig, esp_lcd_new_panel_st7789) {}
};

DECLARE_BOARD(HardwareBoard)
