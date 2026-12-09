#include "voice/audio.hpp"
#include <cstring>
// CyberVoCat 2.1：原生触屏导航，GPIO40 关机；GPIO0 不是用户键。
#include "touch_spi_board.hpp"
#include "../common/st77916_init.hpp"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
const SpiBoardConfig kConfig{
 .type="cyber-vocat-v2.1",
 .width=360,
 .height=360,
 .mosi=14,
 .sclk=21,
 .cs=10,
 .dc=-1,
 .reset=47,
 .backlight=3,
 .spi_mode=0,
 .clock_hz=40000000,
 .offset_x=0,
 .offset_y=0,
 .mirror_x=false,
 .mirror_y=false,
 .swap_xy=false,
 .invert=true,
 .bgr=false,
 .backlight_active_low=false,
 .action=-1,
 .up=-1,
 .down=-1,
 .vendor_config=&cyber_lcd::kVendor,
 .quad_mode=true,
 .data1=9,
 .data2=13,
 .data3=46,
};
const TouchConfig kTouch{
 .sda=2,
 .scl=1,
 .reset=-1,
 .interrupt=11,
 .x_max=360,
 .y_max=360,
 .address=21,
 .command_bits=8,
 .clock_hz=400000,
 .swap_xy=false,
 .mirror_x=false,
 .mirror_y=false,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 2;
    c.scl = 1;
    c.mclk = 5;
    c.bclk = 15;
    c.ws = 7;
    c.dout = 6;
    c.din = 16;
    c.pa = 4;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st77916, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
 bool RoundDisplay() const override { return true; }
protected:
 void InitializePower() override {
  SetOutput(38, false); // 2.1 的运行保持电平为低，与 2.0 相反。
  SetOutput(17, false); // Wi-Fi 基线关闭未使用的 ML307。
  SetOutput(19, true); SetOutput(4, false); // 关闭指示灯与音频功放。
  gpio_config_t config{}; config.pin_bit_mask = 1ULL << 40; config.mode = GPIO_MODE_INPUT;
  ESP_ERROR_CHECK(gpio_config(&config));
  power_armed_ = gpio_get_level(GPIO_NUM_40) == 0; // 开机按压先松开才允许关机。
 }
public:
 bool ReadPointer(BoardPointer &point) override {
  PollPower(); return TouchSpiBoard::ReadPointer(point);
 }
 bool ButtonRead(BoardButton b) override { PollPower(); return false; }
private:
 void PollPower() {
  const int64_t now = esp_timer_get_time();
  if (!gpio_get_level(GPIO_NUM_40)) { power_armed_ = true; power_since_ = -1; return; }
  if (!power_armed_) return;
  if (power_since_ < 0 || now < power_last_ || now - power_last_ > 250000) power_since_ = now;
  power_last_ = now;
  if (now - power_since_ >= 2000000) {
   power_armed_ = false;
   ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_38, 1));
   vTaskDelay(pdMS_TO_TICKS(200));
   ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_38, 0));
  }
 }
 bool power_armed_ = false;
 int64_t power_since_ = -1, power_last_ = 0;

};
DECLARE_BOARD(HardwareBoard)
