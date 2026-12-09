#include "voice/audio.hpp"
// Pins and timings from pinned upstream S31 Korvo; Base uses native RGB and
// touch.
#include "esp_lcd_touch_gt1151.h"
#include "rgb_board.hpp"
namespace {
esp_lcd_rgb_panel_config_t Screen() {
  esp_lcd_rgb_panel_config_t c{};
  c.clk_src = LCD_CLK_SRC_DEFAULT;
  c.timings.pclk_hz = 16000000;
  c.timings.h_res = 800;
  c.timings.v_res = 480;
  c.timings.hsync_pulse_width = 4;
  c.timings.hsync_back_porch = 8;
  c.timings.hsync_front_porch = 8;
  c.timings.vsync_pulse_width = 4;
  c.timings.vsync_back_porch = 8;
  c.timings.vsync_front_porch = 8;
  c.timings.flags.pclk_active_neg = true;
  c.data_width = 16;
  c.in_color_format = LCD_COLOR_FMT_RGB565;
  c.out_color_format = LCD_COLOR_FMT_RGB565;
  c.num_fbs = 2;
  c.bounce_buffer_size_px = 800 * 8;
  c.hsync_gpio_num = GPIO_NUM_44;
  c.vsync_gpio_num = GPIO_NUM_45;
  c.de_gpio_num = GPIO_NUM_43;
  c.pclk_gpio_num = GPIO_NUM_40;
  c.disp_gpio_num = GPIO_NUM_38;
  const int pins[] = {8,  9,  10, 11, 12, 13, 14, 15,
                      16, 17, 18, 19, 33, 34, 35, 36};
  for (int i = 0; i < 16; ++i)
    c.data_gpio_nums[i] = static_cast<gpio_num_t>(pins[i]);
  c.flags.fb_in_psram = true;
  return c;
}
} // namespace
class HardwareBoard final : public RgbBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8389, 0, 1, 2, 3, 4, 5, 6, 7, 32, false};
    return true;
  }

  HardwareBoard()
      : RgbBoard("esp32-s31-korvo-1", Screen(),
                 TouchConfig{0, 1, -1, -1, 800, 480,
                             ESP_LCD_TOUCH_IO_I2C_GT1151_ADDRESS, 16, 400000,
                             false, false, false},
                 esp_lcd_touch_new_i2c_gt1151, 61) {}

protected:
  void InitializePower() override { SetOutput(7, false); }
};
DECLARE_BOARD(HardwareBoard)
