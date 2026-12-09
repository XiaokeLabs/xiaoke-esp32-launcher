#include "voice/audio.hpp"
#include <cstring>
// 两版 T-Circle 显示/触控/旋钮相同，音频差异不属于 Base。
#include "rotary_touch_spi_board.hpp"
#include "esp_lcd_gc9d01n.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
const SpiBoardConfig kConfig{
 .type = "lilygo-t-circle-s3",
 .width = 160,
 .height = 160,
 .mosi = 17,
 .sclk = 15,
 .cs = 13,
 .dc = 16,
 .reset = -1,
 .backlight = 18,
 .spi_mode = 0,
 .clock_hz = 40000000,
 .offset_x = 0,
 .offset_y = 0,
 .mirror_x = false,
 .mirror_y = false,
 .swap_xy = false,
 .invert = false,
 .bgr = false,
 .backlight_active_low = false,
 .action = 0,
 .up = -1,
 .down = -1,
};
const TouchConfig kTouch{
 .sda=11, .scl=14, .reset=-1, .interrupt=12,
 .x_max=160, .y_max=160, .address=0x15, .command_bits=8,
 .clock_hz=400000, .swap_xy=false, .mirror_x=false, .mirror_y=false,
};
}
class HardwareBoard final : public RotaryTouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.raw_bits = 16;
    c.tx_port = 1;
    c.rx_port = 0;
    c.raw_input_slots = 2;
    c.microphone_slot_mask = 3;
    c.speaker_slot_mask = 3;
    c.mic_bclk = 7;
    c.mic_ws = 9;
    c.din = 8;
    c.bclk = 5;
    c.ws = 4;
    c.dout = 6;
    c.pa = 45;
    return true;
  }

 HardwareBoard() : RotaryTouchSpiBoard(kConfig, esp_lcd_new_panel_gc9d01n, kTouch, esp_lcd_touch_new_i2c_cst816s, 47, 48) {}
 bool RoundDisplay() const override { return true; }
protected:
 void InitializePower() override { SetOutput(45, false); }

};
DECLARE_BOARD(HardwareBoard)
