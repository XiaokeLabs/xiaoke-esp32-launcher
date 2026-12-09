#include "voice/audio.hpp"
#include <cstring>
// 微雪 2.8 英寸板：共用 CH32V003 与 CST3530，保留本板总线和复位延时。
#include "touch_spi_board.hpp"
#include "ch32v003.hpp"
#include "esp_lcd_touch_cst3530.h"
#include <optional>
namespace {
const SpiBoardConfig kConfig{
 .type = "esp32-c5-touch-lcd-2.8",
 .width = 240,
 .height = 320,
 .mosi = 7,
 .sclk = 6,
 .cs = 10,
 .dc = 9,
 .reset = -1,
 .backlight = -1,
 .spi_mode = 0,
 .clock_hz = 80000000,
 .offset_x = 0,
 .offset_y = 0,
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
 .sda = 0,
 .scl = 1,
 .reset = -1,
 .interrupt = 5,
 .x_max = 240,
 .y_max = 320,
 .address = 88,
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
    c.sda = 0;
    c.scl = 1;
    c.mclk = -1;
    c.bclk = 24;
    c.ws = 25;
    c.dout = 26;
    c.din = 27;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    c.switches[0] = {0, 1, 36, 3, 8, 8, 0, true};
    return true;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst3530) {}
protected:
 void InitializePower() override {
  SetOutput(23, true); // SD 与显示共享 SPI 时保持 SD CS 不选中。
  expander_.emplace(I2cBus(), false); // 本板 PWM 高有效。
  expander_->SetBrightness(0);
  expander_->ConfigureOutputs(0x0b, 0x03); // 扬声器功放停用。
  expander_->Set(0x02, false); vTaskDelay(pdMS_TO_TICKS(200));
  expander_->Set(0x02, true); vTaskDelay(pdMS_TO_TICKS(200));
 }
 void ConfigurePanel() override { expander_->SetBrightness(80); }
 void InitializeInputs() override {
  expander_->Set(0x01, false); vTaskDelay(pdMS_TO_TICKS(10));
  expander_->Set(0x01, true); vTaskDelay(pdMS_TO_TICKS(10));
  TouchSpiBoard::InitializeInputs();
 }
 void ConfigureTouch(esp_lcd_touch_config_t &config, uint8_t) override {
  // 32-bit CST3530 命令需直接 I2C 设备；驱动内部自行持有/释放设备。
  config.driver_data = I2cBus();
 }
private:
 std::optional<Ch32v003> expander_;
};
DECLARE_BOARD(HardwareBoard)
