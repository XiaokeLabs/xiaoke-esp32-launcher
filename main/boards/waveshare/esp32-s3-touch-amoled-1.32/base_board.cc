#include "voice/audio.hpp"
#include <cstring>
// 锁定上游 waveshare/esp32-s3-touch-amoled-1.32 的 Base 专用适配。
// 只保留供电、显示和输入；传输/商店/网络使用公共实现。
#include "touch_spi_board.hpp"
#include "esp_lcd_sh8601.h"
#include "esp_lcd_touch_cst816s.h"

namespace {
constexpr uint8_t kData0[] = {0x00};
constexpr uint8_t kData1[] = {0x80};
constexpr uint8_t kData2[] = {0x55};
constexpr uint8_t kData3[] = {0x00};
constexpr uint8_t kData4[] = {0x20};
constexpr uint8_t kData5[] = {0xFF};
constexpr uint8_t kData6[] = {0xFF};
constexpr uint8_t kData7[] = {0x00, 0x06, 0x01, 0xD7};
constexpr uint8_t kData8[] = {0x00, 0x00, 0x01, 0xD1};
const sh8601_lcd_init_cmd_t kInit[] = {
    {0xFE, kData0, 1, 0},
    {0xC4, kData1, 1, 0},
    {0x3A, kData2, 1, 0},
    {0x35, kData3, 1, 0},
    {0x53, kData4, 1, 0},
    {0x51, kData5, 1, 0},
    {0x63, kData6, 1, 0},
    {0x2A, kData7, 4, 0},
    {0x2B, kData8, 4, 0},
    {0x11, nullptr, 0, 100},
    {0x29, nullptr, 0, 0},
};
const sh8601_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "esp32-s3-touch-amoled-1.32",
    .width = 466,
    .height = 466,
    .mosi = 12,
    .sclk = 11,
    .cs = 10,
    .dc = -1,
    .reset = 8,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 6,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = false,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
    .back = 17,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 13,
    .data2 = 14,
    .data3 = 15,
    .apply_orientation = false,
    .apply_inversion = false,
};
// Waveshare's 466 px panel uses MADCTL 0xc0 and mirrors both touch axes.
const TouchConfig kTouch{
    .sda = 47,
    .scl = 48,
    .reset = 7,
    .interrupt = 6,
    .x_max = 466,
    .y_max = 466,
    .address = ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS,
    .command_bits = 8,
    .clock_hz = 300000,
    .swap_xy = false,
    .mirror_x = true,
    .mirror_y = true,
};
}

class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 38;
    c.bclk = 39;
    c.ws = 41;
    c.dout = 42;
    c.din = 40;
    c.pa = 46;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard()
        : TouchSpiBoard(kConfig, esp_lcd_new_panel_sh8601, kTouch, esp_lcd_touch_new_i2c_cst820) {}
    bool RoundDisplay() const override { return true; }
protected:
    void InitializePower() override {
        SetOutput(18, true);
    }
    void ConfigurePanel() override {
        // SH8601 通用驱动不支持 swap_xy，按本板原代码写 MADCTL。
        const uint8_t orientation = 0xc0;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02003600, &orientation, 1));
        const uint8_t brightness = 0xff;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02005100, &brightness, 1));
    }
};

DECLARE_BOARD(HardwareBoard)
