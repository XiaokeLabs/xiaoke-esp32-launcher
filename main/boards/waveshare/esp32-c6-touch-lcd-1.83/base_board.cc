#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 waveshare/esp32-c6-touch-lcd-1.83；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_cst816s.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-c6-touch-lcd-1.83",
    .width = 240,
    .height = 284,
    .mosi = 2,
    .sclk = 1,
    .cs = 5,
    .dc = 3,
    .reset = 4,
    .backlight = 6,
    .spi_mode = 0,
    .clock_hz = 24000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 9,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 7,
    .scl = 8,
    .reset = -1,
    .interrupt = 11,
    .x_max = 240,
    .y_max = 284,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 400000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 7;
    c.scl = 8;
    c.mclk = 19;
    c.bclk = 20;
    c.ws = 22;
    c.dout = 23;
    c.din = 21;
    c.pa = 0;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    void InitializePower() override {
        I2cRegisters pmic(I2cBus(), 0x34);
        pmic.Write(0x22, 0b110);
        pmic.Write(0x27, 0x10);
        pmic.Write(0x80, 0x01);
        pmic.Write(0x90, 0x00);
        pmic.Write(0x91, 0x00);
        pmic.Write(0x82, (3300 - 1500) / 100);
        pmic.Write(0x92, (3300 - 500) / 100);
        pmic.Write(0x90, 0x01);
        pmic.Write(0x64, 0x02);
        pmic.Write(0x61, 0x02);
        pmic.Write(0x62, 0x08);
        pmic.Write(0x63, 0x01);
    }
};
DECLARE_BOARD(HardwareBoard)
