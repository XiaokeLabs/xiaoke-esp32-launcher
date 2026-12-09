#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 waveshare/esp32-s3-touch-lcd-3.5；只保留 Base 显示、输入和电源。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_touch_ft5x06.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-touch-lcd-3.5",
    .width = 480,
    .height = 320,
    .mosi = 1,
    .sclk = 5,
    .cs = -1,
    .dc = 3,
    .reset = -1,
    .backlight = 6,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = true,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 8,
    .scl = 7,
    .reset = -1,
    .interrupt = -1,
    .x_max = 320,
    .y_max = 480,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 400000,
    .swap_xy = true,
    .mirror_x = true,
    .mirror_y = true,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 7;
    c.mclk = 12;
    c.bclk = 13;
    c.ws = 15;
    c.dout = 16;
    c.din = 14;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    c.switches[0] = {8, 7, 32, 1, 128, 128, 0, true};
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_ft5x06) {}
protected:
    // 上游 ST7796 专用初始化；不能仅靠 ST7789 的默认 init 完成此板适配。
    void ConfigurePanel() override {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x11, nullptr, 0));
        vTaskDelay(pdMS_TO_TICKS(120));
        const uint8_t data_1[] = {0x05};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x3A, data_1, 1));
        const uint8_t data_2[] = {0xC3};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF0, data_2, 1));
        const uint8_t data_3[] = {0x96};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF0, data_3, 1));
        const uint8_t data_4[] = {0x01};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xB4, data_4, 1));
        const uint8_t data_5[] = {0xC6};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xB7, data_5, 1));
        const uint8_t data_6[] = {0x80, 0x45};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC0, data_6, 2));
        const uint8_t data_7[] = {0x13};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC1, data_7, 1));
        const uint8_t data_8[] = {0xA7};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC2, data_8, 1));
        const uint8_t data_9[] = {0x0A};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC5, data_9, 1));
        const uint8_t data_10[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE8, data_10, 8));
        const uint8_t data_11[] = {0xD0, 0x08, 0x0F, 0x06, 0x06, 0x33, 0x30, 0x33, 0x47, 0x17, 0x13, 0x13, 0x2B, 0x31};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE0, data_11, 14));
        const uint8_t data_12[] = {0xD0, 0x0A, 0x11, 0x0B, 0x09, 0x07, 0x2F, 0x33, 0x47, 0x38, 0x15, 0x16, 0x2C, 0x32};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE1, data_12, 14));
        const uint8_t data_13[] = {0x3C};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF0, data_13, 1));
        const uint8_t data_14[] = {0x69};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF0, data_14, 1));
        vTaskDelay(pdMS_TO_TICKS(120));
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x21, nullptr, 0));
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x29, nullptr, 0));
    }
    void InitializePower() override {
        I2cRegisters pmic(I2cBus(), 0x34);
        pmic.Write(0x22, 0b110);
        pmic.Write(0x27, 0x10);
        pmic.Write(0x80, 0x01);
        pmic.Write(0x90, 0x00);
        pmic.Write(0x91, 0x00);
        pmic.Write(0x82, (3300 - 1500) / 100);
        pmic.Write(0x92, (3300 - 500) / 100);
        pmic.Write(0x96, (1500 - 500) / 100);
        pmic.Write(0x97, (2800 - 500) / 100);
        pmic.Write(0x90, 0x31);
        pmic.Write(0x64, 0x02);
        pmic.Write(0x61, 0x02);
        pmic.Write(0x62, 0x08);
        pmic.Write(0x63, 0x01);
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(3, 0x83, 0);
        io.Update(1, 0x02, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        io.Update(1, 0x02, 0x02);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
};
DECLARE_BOARD(HardwareBoard)
