#include "voice/audio.hpp"
#include <cstring>
// 锁定上游本板显示/供电协议；Base 不引入音频、聊天或 App OTA。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_co5300.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
constexpr uint8_t kData0[] = {0x00};
constexpr uint8_t kData1[] = {0x80};
constexpr uint8_t kData2[] = {0x55};
constexpr uint8_t kData3[] = {0x00};
constexpr uint8_t kData4[] = {0x20};
constexpr uint8_t kData5[] = {0xFF};
constexpr uint8_t kData6[] = {0xFF};
constexpr uint8_t kData7[] = {0x00, 0x00, 0x01, 0x6F};
constexpr uint8_t kData8[] = {0x00, 0x00, 0x01, 0xBF};
constexpr uint8_t kData9[] = {0x00};
constexpr uint8_t kData10[] = {0x00};
const co5300_lcd_init_cmd_t kInit[] = {
    {0xFE, kData0, 1, 0},
    {0xC4, kData1, 1, 0},
    {0x3A, kData2, 1, 0},
    {0x35, kData3, 1, 0},
    {0x53, kData4, 1, 0},
    {0x51, kData5, 1, 0},
    {0x63, kData6, 1, 0},
    {0x2A, kData7, 4, 0},
    {0x2B, kData8, 4, 0},
    {0x11, kData9, 0, 100},
    {0x29, kData10, 0, 0},
};
const co5300_vendor_config_t kVendor{
 .init_cmds=kInit, .init_cmds_size=sizeof(kInit)/sizeof(kInit[0]),
 .flags={.use_mipi_interface=0, .use_qspi_interface=1},
};
const SpiBoardConfig kConfig{
 .type = "esp32-c6-touch-amoled-1.8-v2",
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
 .offset_x = 16,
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
 .apply_orientation = true,
 .apply_inversion = false,
};
const TouchConfig kTouch{
 .sda = 8,
 .scl = 7,
 .reset = -1,
 .interrupt = 15,
 .x_max = 368,
 .y_max = 448,
 .address = 21,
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

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_co5300, kTouch, esp_lcd_touch_new_i2c_cst820) {}
protected:
 void InitializePower() override {
  // 仅启动显示/触控供电轨，不覆盖充电策略。
  I2cRegisters pmic(I2cBus(), 0x34);
  pmic.Write(0x22, 0x06); pmic.Write(0x27, 0x10);
  pmic.Write(0x80, 0x01); pmic.Write(0x90, 0); pmic.Write(0x91, 0);
  pmic.Write(0x82, 0x12); pmic.Write(0x92, 0x1c);
  pmic.Write(0x93, 0x1c); pmic.Write(0x90, 3);
  I2cRegisters io(I2cBus(), 0x20);
  // 先锁存复位电平，再打开输出，PIN7 不跟着显示复位脉冲切换。
  io.Update(1, 0xb0, 0x80); io.Update(3, 0xb8, 0x08);
  vTaskDelay(pdMS_TO_TICKS(200)); io.Update(1, 0x30, 0x30);
  vTaskDelay(pdMS_TO_TICKS(200));
 }
};
DECLARE_BOARD(HardwareBoard)
