#include "voice/audio.hpp"
// Hardware revision is read from eFuse; unknown versions fail closed before
// GPIO setup.
#include "co5300_init.hpp"
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_lcd_touch_cst9220.h"
#include "touch_spi_board.hpp"
namespace {
bool IsV10() {
  uint16_t version = 0;
  ESP_ERROR_CHECK(esp_efuse_read_field_blob(ESP_EFUSE_USER_DATA, &version, 16));
  ESP_ERROR_CHECK(version == 0x100 || version == 0x101 || version == 0x102
                      ? ESP_OK
                      : ESP_ERR_NOT_SUPPORTED);
  return version == 0x100;
}
SpiBoardConfig Screen() {
  const bool v10 = IsV10();
  return SpiBoardConfig{.type = "esp-mosaico",
                        .width = 480,
                        .height = 480,
                        .mosi = 36,
                        .sclk = v10 ? 44 : 42,
                        .cs = 50,
                        .dc = -1,
                        .reset = v10 ? 42 : 44,
                        .backlight = -1,
                        .spi_mode = 0,
                        .clock_hz = 40000000,
                        .offset_x = 0,
                        .offset_y = 0,
                        .mirror_x = false,
                        .mirror_y = false,
                        .swap_xy = false,
                        .invert = false,
                        .bgr = false,
                        .backlight_active_low = false,
                        .action = 7,
                        .up = -1,
                        .down = -1,
                        .vendor_config = &mosaico_lcd::kVendor,
                        .quad_mode = true,
                        .data1 = 51,
                        .data2 = 35,
                        .data3 = 9};
}
void Output(int pin, int level, gpio_mode_t mode = GPIO_MODE_OUTPUT) {
  gpio_config_t c{};
  c.pin_bit_mask = 1ULL << pin;
  c.mode = mode;
  ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin), level));
  ESP_ERROR_CHECK(gpio_config(&c));
}
} // namespace
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311,
         IsV10() ? 0 : 56,
         IsV10() ? 1 : 3,
         54,
         37,
         49,
         52,
         40,
         45,
         50,
         true};
    return true;
  }

  HardwareBoard()
      : TouchSpiBoard(Screen(), esp_lcd_new_panel_co5300,
                      TouchConfig{IsV10() ? 0 : 56, IsV10() ? 1 : 3, -1, 6, 480,
                                  480, ESP_LCD_TOUCH_IO_I2C_CST9220_ADDRESS, 8,
                                  400000, false, false, false},
                      esp_lcd_touch_new_i2c_cst9220) {}
  int DisplaySafeInset() const override { return 48; }

protected:
  void InitializePower() override {
    const bool v10 = IsV10();
    Output(60, 0);
    if (v10)
      Output(56, 1);
    Output(57, 1, GPIO_MODE_OUTPUT_OD);
    Output(45, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
};
DECLARE_BOARD(HardwareBoard)
