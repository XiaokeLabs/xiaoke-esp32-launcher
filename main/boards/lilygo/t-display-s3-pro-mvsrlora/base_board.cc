#include "voice/audio.hpp"
#include <cstring>
// 引脚事实来自 MVSR LoRa 精确板型；不复用其它 T-Display Pro 的 bin。
#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_st7796.h"
#include "esp_lcd_touch_cst226se.h"
namespace {
const SpiBoardConfig kConfig{
 .type = "lilygo-t-display-s3-pro-mvsrlora",
 .width = 222,
 .height = 480,
 .mosi = 17,
 .sclk = 18,
 .cs = 39,
 .dc = 9,
 .reset = 47,
 .backlight = 48,
 .spi_mode = 0,
 .clock_hz = 40000000,
 .offset_x = 49,
 .offset_y = 0,
 .mirror_x = true,
 .mirror_y = false,
 .swap_xy = false,
 .invert = true,
 .bgr = true,
 .backlight_active_low = false,
 .action = 0,
 .up = -1,
 .down = -1,
};
const TouchConfig kTouch{
 .sda = 5,
 .scl = 6,
 .reset = 13,
 .interrupt = -1,
 .x_max = 222,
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
    c.codec = VoiceAudioConfig::Codec::Pdm;
    c.raw_bits = 16;
    c.tx_port = 1;
    c.rx_port = 0;
    c.raw_input_slots = 1;
    c.microphone_slot_mask = 1;
    c.speaker_slot_mask = 3;
    c.mic_bclk = -1;
    c.mic_ws = 1;
    c.din = 2;
    c.bclk = 4;
    c.ws = 15;
    c.dout = 11;
    c.input_rate = 32000;
    c.pa = 41;
    c.rail_pin = 3;
    c.rail_active_high = false;
    return true;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7796,
     kTouch, esp_lcd_touch_new_i2c_cst226se) {}
protected:
 void InitializePower() override {
  SetOutput(14, true); SetOutput(7, true); // SD/LoRa 与显示共用 SPI，保持未选中。
  SetOutput(41, false); SetOutput(3, true); // 功放与 PDM 麦克风关闭。
  SetOutput(45, false); // 振动马达关闭，Base 不编译 LoRa/音频/IMU/RTC 业务。
  I2cRegisters pmic(I2cBus(), 0x6a);
  pmic.Update(0x07, 0x30, 0); // 关闭上个固件可能遗留的充电看门狗，保留其它位。
 }
};
DECLARE_BOARD(HardwareBoard)
