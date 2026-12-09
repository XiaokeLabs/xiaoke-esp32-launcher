#include "voice/audio.hpp"
#include <cstring>
// 显示/电源参数来自锁定上游 esp32-s3-touch-lcd-4.3c，不初始化音频或电量业务。
#include "../rgb-ch32v003/hardware.hpp"

namespace {
esp_lcd_rgb_panel_config_t Screen() {
    esp_lcd_rgb_panel_config_t config{};
    config.clk_src = LCD_CLK_SRC_DEFAULT;
    config.timings.pclk_hz = 16000000;
    config.timings.h_res = 800;
    config.timings.v_res = 480;
    config.timings.hsync_pulse_width = 4;
    config.timings.hsync_back_porch = 4;
    config.timings.hsync_front_porch = 8;
    config.timings.vsync_pulse_width = 4;
    config.timings.vsync_back_porch = 4;
    config.timings.vsync_front_porch = 8;
    config.timings.flags.pclk_active_neg = true;
    config.data_width = 16;
    config.in_color_format = LCD_COLOR_FMT_RGB565;
    config.out_color_format = LCD_COLOR_FMT_RGB565;
    config.num_fbs = 2;
    config.bounce_buffer_size_px = 800 * 10;
    config.dma_burst_size = 64;
    config.hsync_gpio_num = static_cast<gpio_num_t>(46);
    config.vsync_gpio_num = static_cast<gpio_num_t>(3);
    config.de_gpio_num = static_cast<gpio_num_t>(5);
    config.pclk_gpio_num = static_cast<gpio_num_t>(7);
    config.disp_gpio_num = static_cast<gpio_num_t>(-1);
    const int pins[] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};
    for (int i = 0; i < 16; ++i) config.data_gpio_nums[i] = static_cast<gpio_num_t>(pins[i]);
    config.flags.fb_in_psram = true;
    return config;
}
const TouchConfig kTouch{8, 9, -1, -1, 800, 480, 0x5d, 16, 400000, false, false, false};
}
class HardwareBoard final : public WaveshareCh32RgbBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 9;
    c.mclk = 6;
    c.bclk = 44;
    c.ws = 16;
    c.dout = 15;
    c.din = 43;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_slot = 0;
    c.input_gain = 30;
    c.switches[0] = {8, 9, 36, 3, 8, 8, 0, true};
    return true;
  }

    HardwareBoard() : WaveshareCh32RgbBoard("esp32-s3-touch-lcd-4.3c", Screen(), kTouch, false) {}
};
DECLARE_BOARD(HardwareBoard)
