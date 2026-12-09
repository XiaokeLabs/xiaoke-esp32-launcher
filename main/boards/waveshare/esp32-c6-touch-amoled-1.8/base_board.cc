#include "voice/audio.hpp"
#include <cstring>
// SH8601 QSPI 屏：原生尺寸/裁剪、供电和触控均按本板锁定上游实现。
// 公共条带 DMA 与商店流程复用 SpiBoard；板级只包含静态参数和电源顺序。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_sh8601.h"
#include "esp_lcd_touch_ft5x06.h"

namespace {
constexpr uint8_t kData1[] = {0x01, 0xD1};
constexpr uint8_t kData2[] = {0x00};
constexpr uint8_t kData3[] = {0x20};
constexpr uint8_t kData4[] = {0x00, 0x00, 0x01, 0x6F};
constexpr uint8_t kData5[] = {0x00, 0x00, 0x01, 0xBF};
constexpr uint8_t kData6[] = {0x00};
const sh8601_lcd_init_cmd_t kInit[] = {
    {0x11, nullptr, 0, 120},
    {0x44, kData1, 2, 0},
    {0x35, kData2, 1, 0},
    {0x53, kData3, 1, 10},
    {0x2A, kData4, 4, 0},
    {0x2B, kData5, 4, 0},
    {0x51, kData6, 1, 10},
    {0x29, nullptr, 0, 10},
};
const sh8601_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "esp32-c6-touch-amoled-1.8",
    .width = 368,
    .height = 448,
    .mosi = 1,
    .sclk = 0,
    .cs = 5,
    .dc = -1,
    .reset = -1,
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
    .action = 9,
    .up = -1,
    .down = -1,
    .back = -1,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 2,
    .data2 = 3,
    .data3 = 4,
    .apply_orientation = false,
};
const TouchConfig kTouch{
    .sda = 8,
    .scl = 7,
    .reset = -1,
    .interrupt = 15,
    .x_max = 368,
    .y_max = 448,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 400000,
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
    c.sda = 8;
    c.scl = 7;
    c.mclk = 19;
    c.bclk = 20;
    c.ws = 22;
    c.dout = 23;
    c.din = 21;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_sh8601, kTouch, esp_lcd_touch_new_i2c_ft5x06) {}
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
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(1, 0xb0, 0xb0);
        io.Update(3, 0xb0, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        io.Update(1, 0xb0, 0);
        vTaskDelay(pdMS_TO_TICKS(300));
        io.Update(1, 0xb0, 0xb0);
    }
    void ConfigurePanel() override {
        // 上游初始化表先关亮度，确认面板启动后再打开。32-bit QSPI
        // 命令按 SH8601 opcode 编码；不能使用普通 8-bit SPI 命令。
        const uint8_t brightness = 0xff;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02005100, &brightness, 1));
    }
};

DECLARE_BOARD(HardwareBoard)
