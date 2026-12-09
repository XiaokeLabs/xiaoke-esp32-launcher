#include "voice/audio.hpp"
#include <cstring>
// 精确硬件变体，公共 RGB/GC9503 只编译一次。
#include "../lcd-ev-common/hardware.hpp"
#include "esp_lcd_touch_gt1151.h"
namespace {
esp_lcd_rgb_panel_config_t Screen() {
    esp_lcd_rgb_panel_config_t config{};
    config.clk_src = LCD_CLK_SRC_PLL160M;
    config.timings.pclk_hz = 16000000;
    config.timings.h_res = 800;
    config.timings.v_res = 480;
    config.timings.hsync_pulse_width = 10;
    config.timings.hsync_back_porch = 10;
    config.timings.hsync_front_porch = 20;
    config.timings.vsync_pulse_width = 10;
    config.timings.vsync_back_porch = 10;
    config.timings.vsync_front_porch = 10;
    config.timings.flags.pclk_active_neg = false;
    config.data_width = 16;
    config.in_color_format = LCD_COLOR_FMT_RGB565;
    config.out_color_format = LCD_COLOR_FMT_RGB565;
    config.num_fbs = 2;
    config.bounce_buffer_size_px = 800 * 10;
    config.dma_burst_size = 64;
    config.hsync_gpio_num = static_cast<gpio_num_t>(46);
    config.vsync_gpio_num = static_cast<gpio_num_t>(3);
    config.de_gpio_num = static_cast<gpio_num_t>(17);
    config.pclk_gpio_num = static_cast<gpio_num_t>(9);
    config.disp_gpio_num = static_cast<gpio_num_t>(-1);
    const int pins[] = {10, 11, 12, 13, 14, 21, 8, 18, 45, 38, 39, 40, 41, 42, 2, 1};
    for (int i = 0; i < 16; ++i) config.data_gpio_nums[i] = static_cast<gpio_num_t>(pins[i]);
    config.flags.fb_in_psram = true;
    return config;
}
}
class HardwareBoard final : public LcdEvBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 5;
    c.bclk = 16;
    c.ws = 7;
    c.dout = 6;
    c.din = 15;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 130;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {47, 48, 32, 1, 1, 1, 0, true};
    return true;
  }

    HardwareBoard() : LcdEvBoard("esp-s3-lcd-ev-board-2", Screen(),
        TouchConfig{47,48,-1,-1,800,480,ESP_LCD_TOUCH_IO_I2C_GT1151_ADDRESS,16,400000,false,false,false},
        esp_lcd_touch_new_i2c_gt1151) {}
};
DECLARE_BOARD(HardwareBoard)
