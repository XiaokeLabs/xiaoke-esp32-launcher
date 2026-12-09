#include "voice/audio.hpp"
#include <cstring>
// 只移植本板显示、原生输入与供电；不启动聊天、音频、摄像或动作控制。
#include "touch_spi_board.hpp"
#include "esp_lcd_touch_cst816s.h"
#include "esp_lcd_ili9341.h"

namespace {
static const uint8_t kPayload0[] = {0x00};
static const uint8_t kPayload1[] = {0x05};
static const uint8_t kPayload2[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
static const uint8_t kPayload3[] = {0x05};
static const uint8_t kPayload4[] = {0x21};
static const uint8_t kPayload5[] = {0x2C};
static const uint8_t kPayload6[] = {0x01};
static const uint8_t kPayload7[] = {0x15};
static const uint8_t kPayload8[] = {0x0F};
static const uint8_t kPayload9[] = {0xA7};
static const uint8_t kPayload10[] = {0xA4, 0xA1};
static const uint8_t kPayload11[] = {0xA1};
static const uint8_t kPayload12[] = {
            0xF0, 0x05, 0x0E, 0x08, 0x0A, 0x17, 0x39, 0x54,
            0x4E, 0x37, 0x12, 0x12, 0x31, 0x37
        };
static const uint8_t kPayload13[] = {
            0xF0, 0x10, 0x14, 0x0D, 0x0B, 0x05, 0x39, 0x44,
            0x4D, 0x38, 0x14, 0x14, 0x2E, 0x35
        };
static const uint8_t kPayload14[] = {0x23, 0x00, 0x00};
static const ili9341_lcd_init_cmd_t vendor_specific_init[] = {
    // {cmd, { data }, data_size, delay_ms}
    {0x11, NULL, 0, 120},                                          // Sleep Out
    {0x36, kPayload0, 1, 0},                              // Memory Data Access Control
    {0x3A, kPayload1, 1, 0},                              // Interface Pixel Format (16-bit)
    {0xB2, kPayload2, 5, 0},      // Porch Setting
    {0xB7, kPayload3, 1, 0},                              // Gate Control
    {0xBB, kPayload4, 1, 0},                              // VCOM Setting
    {0xC0, kPayload5, 1, 0},                              // LCM Control
    {0xC2, kPayload6, 1, 0},                              // VDV and VRH Command Enable
    {0xC3, kPayload7, 1, 0},                              // VRH Set
    {0xC6, kPayload8, 1, 0},                              // Frame Rate Control
    {0xD0, kPayload9, 1, 0},                              // Power Control 1
    {0xD0, kPayload10, 2, 0},                        // Power Control 1
    {0xD6, kPayload11, 1, 0},                              // Gate output GND in sleep mode
    {
        0xE0, kPayload12, 14, 0
    },                                                             // Positive Gamma Control
    {
        0xE1, kPayload13, 14, 0
    },                                                             // Negative Gamma Control
    {0xE4, kPayload14, 3, 0},                  // Gate position control
    {0x21, NULL, 0, 0},                                            // Display Inversion On
    {0x29, NULL, 0, 0},                                            // Display On
    {0x2C, NULL, 0, 0},                                            // Memory Write
};
esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io, const esp_lcd_panel_dev_config_t *original,
                      esp_lcd_panel_handle_t *result) {
    static const ili9341_vendor_config_t vendor{vendor_specific_init,
        sizeof(vendor_specific_init) / sizeof(vendor_specific_init[0])};
    auto config = *original;
    config.vendor_config = const_cast<ili9341_vendor_config_t *>(&vendor);
    return esp_lcd_new_panel_ili9341(io, &config, result);
}
const SpiBoardConfig kConfig{
    .type = "esp-sensairshuttle",
    .width = 284,
    .height = 240,
    .mosi = 23,
    .sclk = 24,
    .cs = 25,
    .dc = 26,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 36,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 28,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 2,
    .scl = 3,
    .reset = -1,
    .interrupt = -1,
    .x_max = 240,
    .y_max = 284,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 100000,
    .swap_xy = true,
    .mirror_x = false,
    .mirror_y = true,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::AdcPdm;
    c.adc_channel = 5;
    c.dout = 7;
    c.pdm_negative = 8;
    c.pa = 1;
    c.raw_bits = 16;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, CreatePanel, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
};
DECLARE_BOARD(HardwareBoard)
