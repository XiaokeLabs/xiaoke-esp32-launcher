#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 waveshare/esp32-c5-touch-lcd-1.69；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_cst816s.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-c5-touch-lcd-1.69",
    .width = 240,
    .height = 280,
    .mosi = 7,
    .sclk = 23,
    .cs = 27,
    .dc = 24,
    .reset = -1,
    .backlight = 26,
    .spi_mode = 0,
    .clock_hz = 24000000,
    .offset_x = 0,
    .offset_y = 20,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 28,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 8,
    .scl = 9,
    .reset = -1,
    .interrupt = 5,
    .x_max = 240,
    .y_max = 280,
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
    c.sda = 8;
    c.scl = 9;
    c.mclk = 0;
    c.bclk = 1;
    c.ws = 3;
    c.dout = 10;
    c.din = 2;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    void InitializePower() override {
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(3, 0x02, 0);
        io.Update(1, 0x02, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        io.Update(1, 0x02, 0x02);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
};
DECLARE_BOARD(HardwareBoard)
