#include "voice/audio.hpp"
// 精确硬件参数源自锁定上游；机器人、舵机、音频与聊天均不链接到 Base。
#include "spi_board.hpp"
#include "esp_lcd_gc9a01.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "magiclick-c3-v2",
    .width = 128,
    .height = 128,
    .mosi = 13,
    .sclk = 12,
    .cs = 20,
    .dc = 21,
    .reset = -1,
    .backlight = 9,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = false,
    .bgr = false,
    .backlight_active_low = true,
    .action = 2,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 3, 4, 5, 6, 8, 10, 7, 11, 0x30, true};
    return true;
  }
    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9a01) {}
protected:
    void ConfigurePanel() override {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xfe, nullptr, 0));
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xef, nullptr, 0));
        const uint8_t data_2[] = {0xc0};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb0, data_2, 1));
        const uint8_t data_3[] = {0x80};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb1, data_3, 1));
        const uint8_t data_4[] = {0x27};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb2, data_4, 1));
        const uint8_t data_5[] = {0x13};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb3, data_5, 1));
        const uint8_t data_6[] = {0x19};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb6, data_6, 1));
        const uint8_t data_7[] = {0x05};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb7, data_7, 1));
        const uint8_t data_8[] = {0xc8};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xac, data_8, 1));
        const uint8_t data_9[] = {0x0f};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xab, data_9, 1));
        const uint8_t data_10[] = {0x05};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x3a, data_10, 1));
        const uint8_t data_11[] = {0x04};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb4, data_11, 1));
        const uint8_t data_12[] = {0x08};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xa8, data_12, 1));
        const uint8_t data_13[] = {0x08};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xb8, data_13, 1));
        const uint8_t data_14[] = {0x02};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xea, data_14, 1));
        const uint8_t data_15[] = {0x2A};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xe8, data_15, 1));
        const uint8_t data_16[] = {0x47};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xe9, data_16, 1));
        const uint8_t data_17[] = {0x5f};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xe7, data_17, 1));
        const uint8_t data_18[] = {0x21};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xc6, data_18, 1));
        const uint8_t data_19[] = {0x15};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xc7, data_19, 1));
        const uint8_t data_20[] = {0x1D, 0x38, 0x09, 0x4D, 0x92, 0x2F, 0x35, 0x52, 0x1E, 0x0C,
                0x04, 0x12, 0x14, 0x1f};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xf0, data_20, 14));
        const uint8_t data_21[] = {0x16, 0x40, 0x1C, 0x54, 0xA9, 0x2D, 0x2E, 0x56, 0x10, 0x0D,
                0x0C, 0x1A, 0x14, 0x1E};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xf1, data_21, 14));
        const uint8_t data_22[] = {0x00, 0x00, 0xFF};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xf4, data_22, 3));
        const uint8_t data_23[] = {0xFF, 0xFF};
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xba, data_23, 2));
    }
};
DECLARE_BOARD(HardwareBoard)
