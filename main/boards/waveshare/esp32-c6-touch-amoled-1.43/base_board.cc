#include "voice/audio.hpp"
#include <cstring>
// SH8601 QSPI 屏：原生尺寸/裁剪、供电和触控均按本板锁定上游实现。
// 公共条带 DMA 与商店流程复用 SpiBoard；板级只包含静态参数和电源顺序。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_sh8601.h"
#include "esp_lcd_touch_ft5x06.h"

namespace {
constexpr uint8_t kData1[] = {0x80};
constexpr uint8_t kData2[] = {0x20};
constexpr uint8_t kData3[] = {0xFF};
constexpr uint8_t kData4[] = {0x00};
constexpr uint8_t kData6[] = {0xFF};
const sh8601_lcd_init_cmd_t kInit[] = {
    {0x11, nullptr, 0, 80},
    {0xC4, kData1, 1, 0},
    {0x53, kData2, 1, 1},
    {0x63, kData3, 1, 1},
    {0x51, kData4, 1, 1},
    {0x29, nullptr, 0, 10},
    {0x51, kData6, 1, 0},
};
const sh8601_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "esp32-c6-touch-amoled-1.43",
    .width = 466,
    .height = 466,
    .mosi = 4,
    .sclk = 11,
    .cs = 10,
    .dc = -1,
    .reset = 3,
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
    .action = 9,
    .up = -1,
    .down = -1,
    .back = 2,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 5,
    .data2 = 6,
    .data3 = 7,
    .apply_orientation = false,
    .apply_inversion = false,
};
const TouchConfig kTouch{
    .sda = 18,
    .scl = 8,
    .reset = -1,
    .interrupt = -1,
    .x_max = 466,
    .y_max = 466,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 300000,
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
    c.sda = 18;
    c.scl = 8;
    c.mclk = 19;
    c.bclk = 21;
    c.ws = 22;
    c.dout = 23;
    c.din = 20;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_sh8601, kTouch, esp_lcd_touch_new_i2c_ft5x06) {}
    bool RoundDisplay() const override { return true; }
protected:
    void InitializePower() override {
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(1, 0xc0, 0xc0);
        io.Update(3, 0xc0, 0);
    }
    void ConfigurePanel() override {
        // 上游初始化表先关亮度，确认面板启动后再打开。32-bit QSPI
        // 命令按 SH8601 opcode 编码；不能使用普通 8-bit SPI 命令。
        const uint8_t brightness = 0xff;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02005100, &brightness, 1));
    }
};

DECLARE_BOARD(HardwareBoard)
