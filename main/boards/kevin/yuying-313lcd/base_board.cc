#include "voice/audio.hpp"
#include <cstring>
// 原生 376x960 连续 RGB；菜单采用横向 960x376，双缓冲复制时旋转。
#include "rgb_board.hpp"
#include "gpio_three_wire.hpp"
#include "gc9503_init.hpp"
namespace {
esp_lcd_rgb_panel_config_t Screen() {
    esp_lcd_rgb_panel_config_t config{};
    config.clk_src = LCD_CLK_SRC_PLL160M;
    config.timings.pclk_hz = 16000000;
    config.timings.h_res = 376;
    config.timings.v_res = 960;
    config.timings.hsync_pulse_width = 8;
    config.timings.hsync_back_porch = 30;
    config.timings.hsync_front_porch = 30;
    config.timings.vsync_pulse_width = 8;
    config.timings.vsync_back_porch = 16;
    config.timings.vsync_front_porch = 16;
    config.timings.flags.pclk_active_neg = false;
    config.data_width = 16;
    config.in_color_format = LCD_COLOR_FMT_RGB565;
    config.out_color_format = LCD_COLOR_FMT_RGB565;
    config.num_fbs = 2;
    config.bounce_buffer_size_px = 376 * 10;
    config.dma_burst_size = 64;
    config.hsync_gpio_num = static_cast<gpio_num_t>(6);
    config.vsync_gpio_num = static_cast<gpio_num_t>(5);
    config.de_gpio_num = static_cast<gpio_num_t>(15);
    config.pclk_gpio_num = static_cast<gpio_num_t>(7);
    config.disp_gpio_num = static_cast<gpio_num_t>(-1);
    const int pins[] = {47, 21, 14, 13, 12, 11, 10, 9, 46, 3, 20, 19, 8, 18, 17, 16};
    for (int i = 0; i < 16; ++i) config.data_gpio_nums[i] = static_cast<gpio_num_t>(pins[i]);
    config.flags.fb_in_psram = true;
    return config;
}
}
class HardwareBoard final : public RgbBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 1;
    c.scl = 2;
    c.mclk = 42;
    c.bclk = 41;
    c.ws = 39;
    c.dout = 38;
    c.din = 40;
    c.pa = 45;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : RgbBoard("kevin-yuying-313lcd", Screen(),
        TouchConfig{}, nullptr, 0, FramebufferTransform{true, true, false}) {}
protected:
    void InitializePower() override { SetOutput(4, false); SetOutput(45, false); }
    void EnableBacklight() override { SetOutput(4, true); }
    esp_err_t CreatePanel(const esp_lcd_rgb_panel_config_t &config, esp_lcd_panel_handle_t *panel) override {
        {
            GpioThreeWire command(48, 17, 16);
            command.Send(false, 0x01); // 原厂无 RESET 引脚，使用软件复位。
            vTaskDelay(pdMS_TO_TICKS(120));
            command.Send(false, 0xb1); command.Send(true, 0x10);
            command.Send(false, 0x3a); command.Send(true, 0x50); // 本板为 16-bit，不能用 EV 的 0x60。
            for (const auto &entry : yuying_lcd::kInit) {
                command.Send(false, entry.command);
                for (uint8_t i = 0; i < entry.size; ++i) command.Send(true, entry.data[i]);
                if (entry.delay_ms) vTaskDelay(pdMS_TO_TICKS(entry.delay_ms));
            }
        } // 17/16 改回输入后，才能交给 RGB 外设。
        return esp_lcd_new_rgb_panel(&config, panel);
    }
};
DECLARE_BOARD(HardwareBoard)
