#include "voice/audio.hpp"
#include <cstring>
// 锁定上游 waveshare/esp32-c6-touch-amoled-2.16 的 Base 专用适配。
// 只保留供电、显示和输入；传输/商店/网络使用公共实现。
#include "touch_spi_board.hpp"
#include "esp_lcd_sh8601.h"
#include "esp_lcd_touch_cst9217.h"
#include "i2c_registers.hpp"

namespace {
constexpr uint8_t kPage20[] = {0x20};
constexpr uint8_t kPage0[] = {0x00};
constexpr uint8_t kRegister19[] = {0x10};
constexpr uint8_t kRegister1C[] = {0xA0};
constexpr uint8_t kRegisterC4[] = {0x80};
constexpr uint8_t kRgb565[] = {0x55};
constexpr uint8_t kTearingLine[] = {0x00};
constexpr uint8_t kMemoryAccess[] = {0x30};
constexpr uint8_t kDisplayControl[] = {0x20};
constexpr uint8_t kBrightness[] = {0xFF};
constexpr uint8_t kWindow[] = {0x00, 0x00, 0x01, 0xDF};

// 微雪 C6 2.16 原厂例程的上电时序和 480×480 地址窗口。
const sh8601_lcd_init_cmd_t kInit[] = {
    {0x11, nullptr, 0, 600},
    {0xFE, kPage20, sizeof(kPage20), 0},
    {0x19, kRegister19, sizeof(kRegister19), 0},
    {0x1C, kRegister1C, sizeof(kRegister1C), 0},
    {0xFE, kPage0, sizeof(kPage0), 0},
    {0xC4, kRegisterC4, sizeof(kRegisterC4), 0},
    {0x3A, kRgb565, sizeof(kRgb565), 0},
    {0x35, kTearingLine, sizeof(kTearingLine), 0},
    {0x36, kMemoryAccess, sizeof(kMemoryAccess), 0},
    {0x53, kDisplayControl, sizeof(kDisplayControl), 0},
    {0x51, kBrightness, sizeof(kBrightness), 0},
    {0x63, kBrightness, sizeof(kBrightness), 0},
    {0x2A, kWindow, sizeof(kWindow), 0},
    {0x2B, kWindow, sizeof(kWindow), 0},
    {0x29, nullptr, 0, 100},
};
const sh8601_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "esp32-c6-touch-amoled-2.16",
    .width = 480,
    .height = 480,
    .mosi = 1,
    .sclk = 0,
    .cs = 15,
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
    .apply_inversion = false,
};
const TouchConfig kTouch{
    .sda = 8,
    .scl = 7,
    .reset = 11,
    .interrupt = 5,
    .x_max = 480,
    .y_max = 480,
    .address = 90,
    .command_bits = 8,
    .clock_hz = 400000,
    .swap_xy = true,
    .mirror_x = false,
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
    c.mclk = 19;
    c.bclk = 20;
    c.ws = 22;
    c.dout = 23;
    c.din = 21;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_sh8601, kTouch, esp_lcd_touch_new_i2c_cst9217) {}
protected:
    void InitializePower() override {
        // 仅建立本板显示所需的上游电源轨，不初始化音频/聊天。
        I2cRegisters pmic(I2cBus(), 0x34);
        pmic.Write(0x22, 0x06);
        pmic.Write(0x27, 0x10);
        pmic.Write(0x80, 0x01);
        pmic.Write(0x90, 0x00);
        pmic.Write(0x91, 0x00);
        pmic.Write(0x82, 0x12);
        pmic.Write(0x92, 0x1c);
        pmic.Write(0x93, 0x1c);
        pmic.Write(0x94, 0x1c);
        pmic.Write(0x95, 0x1c);
        pmic.Write(0x90, 0x0f);
        // ALDO3 控制显示供电：保留原板要求的断电复位顺序。
        vTaskDelay(pdMS_TO_TICKS(100));
        pmic.Update(0x90, 0x04, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        pmic.Update(0x90, 0x04, 0x04);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    void ConfigurePanel() override {
        const uint8_t brightness = 0xff;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x02005100, &brightness, 1));
    }
};

DECLARE_BOARD(HardwareBoard)
