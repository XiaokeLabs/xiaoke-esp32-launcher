#include "voice/audio.hpp"
#include <cstring>
// ST7701 命令/供电仅属于本板；连续 RGB 与触控生命周期使用公共能力。
#include "rgb_board.hpp"
#include "tca9554_three_wire.hpp"
#include "esp_lcd_touch_gt911.h"
#include "st7701_init.hpp"
namespace {
esp_lcd_rgb_panel_config_t Screen() {
    esp_lcd_rgb_panel_config_t config{};
    config.clk_src = LCD_CLK_SRC_DEFAULT;
    config.timings.pclk_hz = 16000000;
    config.timings.h_res = 480;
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
    config.bounce_buffer_size_px = 480 * 20;
    config.dma_burst_size = 64;
    config.hsync_gpio_num = static_cast<gpio_num_t>(46);
    config.vsync_gpio_num = static_cast<gpio_num_t>(3);
    config.de_gpio_num = static_cast<gpio_num_t>(17);
    config.pclk_gpio_num = static_cast<gpio_num_t>(9);
    config.disp_gpio_num = static_cast<gpio_num_t>(-1);
    const int pins[] = {40, 41, 42, 2, 1, 21, 8, 18, 45, 38, 39, 10, 11, 12, 13, 14};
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
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {47, 48, 32, 1, 1, 1, 0, true};
    return true;
  }

    HardwareBoard() : RgbBoard("esp32-s3-touch-lcd-4b", Screen(),
        TouchConfig{47, 48, -1, -1, 480, 480, 0x5d, 16, 400000, false, false, false},
        esp_lcd_touch_new_i2c_gt911, 0) {}
protected:
    void InitializePower() override {
        SetOutput(4, true); // 低有效背光，初始化完成前熄灭。
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(1, 0x68, 0x08);
        io.Update(3, 0x68, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
        io.Update(1, 0x20, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
        io.Update(1, 0x20, 0x20);
        vTaskDelay(pdMS_TO_TICKS(200));
        io.Update(3, 0x50, 0x50);
        I2cRegisters pmic(I2cBus(), 0x34);
        pmic.Write(0x22, 0x06); pmic.Write(0x27, 0x10);
        pmic.Write(0x80, 0x01); // 仅保留 DC1；Base 不开启麦克风 ALDO1。
        pmic.Write(0x90, 0); pmic.Write(0x91, 0);
        pmic.Write(0x82, 18); // DC1 3.3V
        pmic.Write(0x64, 0x02); pmic.Write(0x61, 0x02);
        pmic.Write(0x62, 0x08); pmic.Write(0x63, 0x01);
    }
    void EnableBacklight() override { SetOutput(4, false); }
    esp_err_t CreatePanel(const esp_lcd_rgb_panel_config_t &config, esp_lcd_panel_handle_t *panel) override {
        {
            Tca9554ThreeWire command(I2cBus(), 0x20, 1, 4, 2);
            command.Send(false, 0x36); command.Send(true, 0x00);
            command.Send(false, 0x3a); command.Send(true, 0x60);
            for (const auto &entry : lcd_4b::kInit) {
                command.Send(false, entry.command);
                for (uint8_t i = 0; i < entry.size; ++i) command.Send(true, entry.data[i]);
                if (entry.delay_ms) vTaskDelay(pdMS_TO_TICKS(entry.delay_ms));
            }
        }
        return esp_lcd_new_rgb_panel(&config, panel);
    }
};
DECLARE_BOARD(HardwareBoard)
