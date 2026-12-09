#include "voice/audio.hpp"
#include <cstring>
// 锁定上游本板显示/供电协议；Base 不引入音频、聊天或 App OTA。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_co5300.h"
#include "esp_lcd_touch_cst9217.h"
namespace {
constexpr uint8_t kData0[] = {0x00};
constexpr uint8_t kData1[] = {0x20};
constexpr uint8_t kData2[] = {0x10};
constexpr uint8_t kData3[] = {0xA0};
constexpr uint8_t kData4[] = {0x00};
constexpr uint8_t kData5[] = {0x80};
constexpr uint8_t kData6[] = {0x55};
constexpr uint8_t kData7[] = {0x00};
constexpr uint8_t kData8[] = {0x20};
constexpr uint8_t kData9[] = {0xFF};
constexpr uint8_t kData10[] = {0xFF};
constexpr uint8_t kData11[] = {0x00, 0x00, 0x01, 0xDF};
constexpr uint8_t kData12[] = {0x00, 0x00, 0x01, 0xDF};
constexpr uint8_t kData13[] = {0xA0};
constexpr uint8_t kData14[] = {0x00};
const co5300_lcd_init_cmd_t kInit[] = {
    {0x11, kData0, 0, 600}, // Sleep out

    {0xFE, kData1, 1, 0},
    {0x19, kData2, 1, 0},
    {0x1C, kData3, 1, 0},

    {0xFE, kData4, 1, 0},
    {0xC4, kData5, 1, 0},
    {0x3A, kData6, 1, 0},
    {0x35, kData7, 1, 0},
    {0x53, kData8, 1, 0},
    {0x51, kData9, 1, 0},
    {0x63, kData10, 1, 0},
    {0x2A, kData11, 4, 0},
    {0x2B, kData12, 4, 0},
    {0x36, kData13, 1, 0},
    {0x29, kData14, 0, 600},
};
const co5300_vendor_config_t kVendor{
 .init_cmds=kInit, .init_cmds_size=sizeof(kInit)/sizeof(kInit[0]),
 .flags={.use_mipi_interface=0, .use_qspi_interface=1},
};
const SpiBoardConfig kConfig{
 .type = "esp32-s3-touch-amoled-2.16",
 .width = 480,
 .height = 480,
 .mosi = 4,
 .sclk = 38,
 .cs = 12,
 .dc = -1,
 .reset = 39,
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
 .action = 0,
 .up = -1,
 .down = -1,
 .back = -1,
 .vendor_config = &kVendor,
 .quad_mode = true,
 .data1 = 5,
 .data2 = 6,
 .data3 = 7,
 .apply_orientation = true,
};
const TouchConfig kTouch{
 .sda = 15,
 .scl = 14,
 .reset = 40,
 .interrupt = 11,
 .x_max = 480,
 .y_max = 480,
 .address = 90,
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
    c.sda = 15;
    c.scl = 14;
    c.mclk = 42;
    c.bclk = 9;
    c.ws = 45;
    c.dout = 8;
    c.din = 10;
    c.pa = 46;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30.0;
    c.pa_voltage = 3.3;
    return true;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_co5300, kTouch, esp_lcd_touch_new_i2c_cst9217) {}
 int DisplaySafeInset() const override { return 48; }
protected:
 void InitializePower() override {
  // 仅启动显示/触控供电轨，不覆盖充电策略。
  I2cRegisters pmic(I2cBus(), 0x34);
  pmic.Write(0x22, 0x06); pmic.Write(0x27, 0x10);
  pmic.Write(0x80, 0x01); pmic.Write(0x90, 0); pmic.Write(0x91, 0);
  pmic.Write(0x82, 0x12); pmic.Write(0x92, 0x1c);
  pmic.Write(0x90, 1);
  I2cRegisters io(I2cBus(), 0x20);
  io.Update(3, 0x10, 0x10);
 }
};
DECLARE_BOARD(HardwareBoard)
