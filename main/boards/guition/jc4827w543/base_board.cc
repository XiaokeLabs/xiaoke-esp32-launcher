#include "voice/audio.hpp"
#include <cstring>
// 本板只保留 Base 所需的显示、触控/按键和供电。
#include "touch_spi_board.hpp"
#include "esp_lcd_nv3041a.h"
#include "esp_lcd_touch_gt911.h"
namespace {
const SpiBoardConfig kConfig{
 .type = "guition-jc4827w543",
 .width = 480,
 .height = 272,
 .mosi = 21,
 .sclk = 47,
 .cs = 45,
 .dc = -1,
 .reset = -1,
 .backlight = 1,
 .spi_mode = 0,
 .clock_hz = 40000000,
 .offset_x = 0,
 .offset_y = 0,
 .mirror_x = false,
 .mirror_y = false,
 .swap_xy = false,
 .invert = true,
 .bgr = false,
 .backlight_active_low = false,
 .action = 0,
 .up = -1,
 .down = -1,
 .back = -1,
 .quad_mode = true,
 .data1 = 48,
 .data2 = 40,
 .data3 = 39,
};
const TouchConfig kTouch{
 .sda=8, .scl=4, .reset=38, .interrupt=3,
 .x_max=480, .y_max=272, .address=0x5d, .command_bits=16,
 .clock_hz=400000, .swap_xy=false, .mirror_x=false, .mirror_y=false,
 .backup_address=0x14,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    if (std::strcmp(XIAOKE_BOARD_NAME, "guition-jc4827w543") == 0) {
      c = {};
      c.codec = VoiceAudioConfig::Codec::I2sSimplex;
      c.bclk = 42;
      c.ws = 2;
      c.dout = 41;
      c.mic_bclk = 6;
      c.mic_ws = 7;
      c.din = 15;
      return true;
    }
    if (std::strcmp(XIAOKE_BOARD_NAME, "guition-jc4827w543-ext-amp") == 0) {
      c = {};
      c.codec = VoiceAudioConfig::Codec::I2sSimplex;
      c.bclk = 9;
      c.ws = 14;
      c.dout = 16;
      c.mic_bclk = 6;
      c.mic_ws = 7;
      c.din = 15;
      return true;
    }
    return false;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_nv3041a, kTouch, esp_lcd_touch_new_i2c_gt911) {}
protected:
 void InitializePower() override {
  // 板载 NS4168 无使能脚，空闲音频线停在低电平避免显示总线串扰噪声。
  SetOutput(42, false); SetOutput(2, false); SetOutput(41, false);
 }
 void ConfigureTouch(esp_lcd_touch_config_t &config, uint8_t address) override {
  // INT 必须在 RESET 释放前锁存地址；先试 0x5d，再试 0x14。
  gt911_.dev_addr = address;
  config.driver_data = &gt911_;
 }
private:
 esp_lcd_touch_io_gt911_config_t gt911_{};
};
DECLARE_BOARD(HardwareBoard)
