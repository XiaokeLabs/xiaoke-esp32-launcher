#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 spotpear/sp-esp32-s3-1.54-muma；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "driver/gpio.h"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_cst816s.h"

namespace {
constexpr gpio_num_t kTouchPresence = GPIO_NUM_12;
const SpiBoardConfig kConfig{
    .type = "sp-esp32-s3-1.54-muma",
    .width = 240,
    .height = 240,
    .mosi = 2,
    .sclk = 4,
    .cs = 5,
    .dc = 47,
    .reset = 38,
    .backlight = 42,
    .spi_mode = 0,
    .clock_hz = 60000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 11,
    .scl = 7,
    .reset = -1,
    .interrupt = -1,
    .x_max = 240,
    .y_max = 240,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 100000,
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
    c.sda = 15;
    c.scl = 14;
    c.mclk = 16;
    c.bclk = 9;
    c.ws = 45;
    c.dout = 8;
    c.din = 10;
    c.pa = 46;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    void InitializePower() override {
        SetOutput(3, true);
    }
    void InitializeInputs() override {
        // The upstream board reads this pin before initializing the optional touch module.
        if (gpio_set_direction(kTouchPresence, GPIO_MODE_INPUT) == ESP_OK &&
            gpio_get_level(kTouchPresence) == 1)
            TouchSpiBoard::InitializeInputs();
    }
};
DECLARE_BOARD(HardwareBoard)
