#include "voice/audio.hpp"
#include <cstring>
// 微雪 C5 3.5：ST7796 / FT6336 / CH32 / AXP2101，仅编译 Base 所需能力。
#include "touch_spi_board.hpp"
#include "ch32v003.hpp"
#include "esp_lcd_touch_ft5x06.h"
#include "st7796_init.hpp"
#include "power.hpp"
#include <optional>
namespace {
const SpiBoardConfig kConfig{
 .type = "esp32-c5-touch-lcd-3.5",
 .width = 320,
 .height = 480,
 .mosi = 7,
 .sclk = 6,
 .cs = 8,
 .dc = 5,
 .reset = -1,
 .backlight = -1,
 .spi_mode = 0,
 .clock_hz = 60000000,
 .offset_x = 0,
 .offset_y = 0,
 .mirror_x = true,
 .mirror_y = false,
 .swap_xy = false,
 .invert = true,
 .bgr = true,
 .backlight_active_low = false,
 .action = 28,
 .up = -1,
 .down = -1,
 .vendor_config = &c5_lcd35::kVendor,
};
const TouchConfig kTouch{
 .sda = 27,
 .scl = 26,
 .reset = -1,
 .interrupt = 3,
 .x_max = 320,
 .y_max = 480,
 .address = 56,
 .command_bits = 8,
 .clock_hz = 400000,
 .swap_xy = false,
 .mirror_x = false,
 .mirror_y = false,
};
esp_err_t CreateTouch(esp_lcd_panel_io_handle_t io, const esp_lcd_touch_config_t *config,
                      esp_lcd_touch_handle_t *touch) {
 const esp_err_t created = esp_lcd_touch_new_i2c_ft5x06(io, config, touch);
 if (created != ESP_OK) return created;
 const uint8_t disabled = 0;
 const esp_err_t result = esp_lcd_panel_io_tx_param(io, 0xd0, &disabled, 1);
 if (result != ESP_OK) {
  esp_lcd_touch_del(*touch);
  *touch = nullptr;
 }
 return result;
}
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 27;
    c.scl = 26;
    c.mclk = -1;
    c.bclk = 23;
    c.ws = 10;
    c.dout = 25;
    c.din = 24;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    c.switches[0] = {27, 26, 36, 3, 32, 32, 0, true};
    return true;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7796, kTouch, CreateTouch) {}
protected:
 void InitializePower() override {
  SetOutput(9, true); // SD 卡共用 SPI，保持未选中；Base 不初始化 SD/摄像头。
  I2cRegisters pmic(I2cBus(), 0x34);
  InitializeC5Lcd35Power(pmic);
  expander_.emplace(I2cBus(), false);
  expander_->SetBrightness(0);
  expander_->ConfigureOutputs(0x23, 0x03); // EXIO5 PA 关闭，EXIO6 保留输入。
  vTaskDelay(pdMS_TO_TICKS(50));
  expander_->Set(3, false); vTaskDelay(pdMS_TO_TICKS(50));
  expander_->Set(3, true); vTaskDelay(pdMS_TO_TICKS(100));
 }
 void ConfigurePanel() override { expander_->SetBrightness(80); }
private:
 std::optional<Ch32v003> expander_;
};
DECLARE_BOARD(HardwareBoard)
