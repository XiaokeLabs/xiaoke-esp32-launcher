#include "voice/audio.hpp"
#include <cstring>
// 锁定上游本板显示/供电协议；Base 不引入音频、聊天或 App OTA。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_co5300.h"
#include "esp_lcd_touch_cst9217.h"
namespace {
constexpr uint8_t kData0[] = {0x20};
constexpr uint8_t kData1[] = {0x10};
constexpr uint8_t kData2[] = {0xA0};
constexpr uint8_t kData3[] = {0x00};
constexpr uint8_t kData4[] = {0x80};
constexpr uint8_t kData5[] = {0x55};
constexpr uint8_t kData6[] = {0x00};
constexpr uint8_t kData7[] = {0x20};
constexpr uint8_t kData8[] = {0xFF};
constexpr uint8_t kData9[] = {0xFF};
constexpr uint8_t kData10[] = {0x00, 0x06, 0x01, 0xD7};
constexpr uint8_t kData11[] = {0x00, 0x00, 0x01, 0xD1};
const co5300_lcd_init_cmd_t kInit[] = {
    // set display to qspi mode
    {0xFE, kData0, 1, 0},
    {0x19, kData1, 1, 0},
    {0x1C, kData2, 1, 0},

    {0xFE, kData3, 1, 0},
    {0xC4, kData4, 1, 0},
    {0x3A, kData5, 1, 0},
    {0x35, kData6, 1, 0},
    {0x53, kData7, 1, 0},
    {0x51, kData8, 1, 0},
    {0x63, kData9, 1, 0},
    {0x2A, kData10, 4, 0},
    {0x2B, kData11, 4, 600},
    {0x11, nullptr, 0, 600},
    {0x29, nullptr, 0, 0},
};
const co5300_vendor_config_t kVendor{
 .init_cmds=kInit, .init_cmds_size=sizeof(kInit)/sizeof(kInit[0]),
 .flags={.use_mipi_interface=0, .use_qspi_interface=1},
};
#if CONFIG_BOARD_TYPE_WAVESHARE_ESP32_S3_TOUCH_AMOLED_1_75C
constexpr int kReset=1, kTouchReset=2;
#else
constexpr int kReset=39, kTouchReset=40;
#endif
const SpiBoardConfig kConfig{
 .type = "esp32-s3-touch-amoled-1.75",
 .width = 466,
 .height = 466,
 .mosi = 4,
 .sclk = 38,
 .cs = 12,
 .dc = -1,
 .reset = kReset,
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
 .reset = kTouchReset,
 .interrupt = 11,
 .x_max = 466,
 .y_max = 466,
 .address = 90,
 .command_bits = 8,
 .clock_hz = 400000,
 .swap_xy = false,
 .mirror_x = true,
 .mirror_y = true,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    if (std::strcmp(XIAOKE_BOARD_NAME, "esp32-s3-touch-amoled-1.75") == 0) {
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
      c.input_gain = 30;
      return true;
    }
    if (std::strcmp(XIAOKE_BOARD_NAME, "esp32-s3-touch-amoled-1.75c") == 0) {
      c = {};
      c.codec = VoiceAudioConfig::Codec::Es8311;
      c.sda = 15;
      c.scl = 14;
      c.mclk = 16;
      c.bclk = 9;
      c.ws = 45;
      c.dout = 8;
      c.din = 10;
      c.pa = 46;
      c.address = 48;
      c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
      c.input_address = 128;
      c.input_slots = 4;
      c.input_gain = 30;
      return true;
    }
    return false;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_co5300, kTouch, esp_lcd_touch_new_i2c_cst9217) {}
 bool RoundDisplay() const override { return true; }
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
