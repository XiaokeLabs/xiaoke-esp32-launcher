#include "voice/audio.hpp"
#include <cstring>
// SH8601 QSPI 屏：原生尺寸/裁剪、供电和触控均按本板锁定上游实现。
// 公共条带 DMA 与商店流程复用 SpiBoard；板级只包含静态参数和电源顺序。
#include "../amoled_2_06_touch.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_sh8601.h"

namespace {
constexpr uint8_t kData1[] = {0x80};
constexpr uint8_t kData2[] = {0x01, 0xD1};
constexpr uint8_t kData3[] = {0x00};
constexpr uint8_t kData4[] = {0x20};
constexpr uint8_t kData5[] = {0xFF};
constexpr uint8_t kData6[] = {0x00};
constexpr uint8_t kData7[] = {0x00,0x16,0x01,0xAF};
constexpr uint8_t kData8[] = {0x00,0x00,0x01,0xF5};
constexpr uint8_t kData10[] = {0xFF};
const sh8601_lcd_init_cmd_t kInit[] = {
    {0x11, nullptr, 0, 120},
    {0xC4, kData1, 1, 0},
    {0x44, kData2, 2, 0},
    {0x35, kData3, 1, 0},
    {0x53, kData4, 1, 10},
    {0x63, kData5, 1, 10},
    {0x51, kData6, 1, 10},
    {0x2A, kData7, 4, 0},
    {0x2B, kData8, 4, 0},
    {0x29, nullptr, 0, 10},
    {0x51, kData10, 1, 0},
};
const sh8601_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "esp32-s3-touch-amoled-2.06",
    .width = 410,
    .height = 502,
    .mosi = 4,
    .sclk = 11,
    .cs = 12,
    .dc = -1,
    .reset = 8,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 22,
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
    .back = -1,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 5,
    .data2 = 6,
    .data3 = 7,
    .apply_orientation = false,
};
const TouchConfig kTouch{
    .sda = 15,
    .scl = 14,
    .reset = 9,
    .interrupt = 38,
    .x_max = 410,
    .y_max = 502,
    .address = ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS,
    .command_bits = 8,
    .clock_hz = 400000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}

class HardwareBoard final : public Amoled206TouchBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 15;
    c.scl = 14;
    c.mclk = 16;
    c.bclk = 41;
    c.ws = 45;
    c.dout = 40;
    c.din = 42;
    c.pa = 46;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : Amoled206TouchBoard(kConfig, esp_lcd_new_panel_sh8601, kTouch) {}
protected:
    void InitializePower() override {
        // 仅建立上游规定的供电轨；不接管充电电流/电压策略。
        I2cRegisters pmic(I2cBus(), 0x34);
        pmic.Write(0x22, 0x06);
        pmic.Write(0x27, 0x10);
        pmic.Write(0x80, 0x01);
        pmic.Write(0x90, 0x00);
        pmic.Write(0x91, 0x00);
        pmic.Write(0x82, 0x12);
        pmic.Write(0x92, 0x1c);
        pmic.Write(0x93, 0x1c);
        pmic.Write(0x90, 0x03);
    }
    void ConfigurePanel() override {
        // 上游初始化表先关亮度，确认面板启动后再打开。32-bit QSPI
        // 命令按 SH8601 opcode 编码；不能使用普通 8-bit SPI 命令。
        const uint8_t brightness = 0xff;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02005100, &brightness, 1));
    }
};

DECLARE_BOARD(HardwareBoard)
