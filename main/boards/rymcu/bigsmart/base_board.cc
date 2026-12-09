#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 rymcu/bigsmart；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_gt911.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "bigsmart",
    .width = 320,
    .height = 240,
    .mosi = 40,
    .sclk = 41,
    .cs = -1,
    .dc = 39,
    .reset = -1,
    .backlight = 42,
    .spi_mode = 2,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 1,
    .scl = 2,
    .reset = -1,
    .interrupt = -1,
    .x_max = 240,
    .y_max = 320,
    .address = 93,
    .command_bits = 16,
    .clock_hz = 400000,
    .swap_xy = true,
    .mirror_x = true,
    .mirror_y = false,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 1;
    c.scl = 2;
    c.mclk = 38;
    c.bclk = 14;
    c.ws = 13;
    c.dout = 45;
    c.din = 12;
    c.pa = -1;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {1, 2, 25, 1, 2, 2, 0, true};
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_gt911) {}
protected:
    void InitializePower() override {
        // 本板与显示共用的 PCA9557 必须显式配置；不启动音频或摄像。
        I2cRegisters io(I2cBus(), 0x19);
        io.Write(0x01, 0x04);  // LCD bit0=0，功放 bit1=0，摄像电源 bit2=1。
        io.Write(0x03, 0xf8);
    }
};
DECLARE_BOARD(HardwareBoard)
