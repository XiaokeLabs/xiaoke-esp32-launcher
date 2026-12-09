#include "voice/audio.hpp"
#include <cstring>
#pragma once
// 只链接本板的 i80/扩展器/输入。商店、网络、安装业务保持公共实现。
#include "i80_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "board_config.h"
#include "esp_lcd_panel_ops.h"
#include "debounced_navigation.hpp"
#include <optional>
namespace {
const I80BoardConfig kConfig{
 .panel={
  .type=BOARD_TYPE_STR,
  .width=240,
  .height=320,
  .reset=-1,
  .backlight=21,
  .offset_x=0,
  .offset_y=0,
  .mirror_x=false,
  .mirror_y=false,
  .swap_xy=false,
  .invert=true,
  .bgr=false,
  .backlight_active_low=false,
  .action=0,
  .up=-1,
  .down=-1,
  .back=-1,
  .vendor_config=nullptr,
  .apply_orientation=true,
  .direct_confirm=true,
 },
 .cs=14,
 .dc=12,
 .wr=11,
 .rd=10,
 .data={13, 9, 8, 7, 6, 5, 4, 3},
 .clock_hz=20000000,
 .dc_idle_high=true,
};
}
class HardwareBoard final : public I80Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8389;
    c.sda = 48;
    c.scl = 47;
    c.mclk = 38;
    c.bclk = 40;
    c.ws = 42;
    c.dout = 41;
    c.din = 39;
    c.pa = -1;
    c.address = 32;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    c.switches[0] = {48, 47, 32, 3, 2, 2, 0, true};
    return true;
  }

 HardwareBoard() : I80Board(kConfig, esp_lcd_new_panel_st7789) {}
 const char *NavigationHint() const override { return "Up/down: choose; confirm: open; hold confirm: return"; }
 bool ButtonRead(BoardButton b) override {
  PollKeys();
  const bool middle = keys_.Read(b), fallback = I80Board::ButtonRead(b);
  if (b == BoardButton::Ok) {
   if (!middle && !fallback)
    primary_source_ = 0;
   else if (!primary_source_)
    primary_source_ = middle ? 1 : 2;
   return primary_source_ == 1 ? middle : fallback;
  }
  return middle || fallback;
 }
 uint8_t PrimaryButtonSource() const override { return primary_source_; }
 bool ButtonPressed(BoardButton button) override {
  PollKeys();
  const bool native = keys_.Pressed(button);
  const bool gpio = I80Board::ButtonPressed(button);
  return native || gpio;
 }
protected:
 void InitializePower() override {
  expander_.emplace(bus_.Get(), 0x20);
  // 先锁存 SYS_POW/3V3A/USB_SEL，再使能输出，避免保持脚被默认低电平关断。
  // SBU 两脚保持上游上电默认高；Base Wi-Fi 模式关闭未使用的功放及蜂窝模块。
  expander_->Outputs(0x3f18, 0x2518);
  expander_->Inputs(0xc0e7);
 }
 void ConfigurePanel() override {
  const uint8_t data0[] = {0x00,0x83,0x30};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xCF, data0, sizeof(data0)));
  const uint8_t data1[] = {0x64,0x03,0x12,0x81};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xED, data1, sizeof(data1)));
  const uint8_t data2[] = {0x85,0x01,0x79};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE8, data2, sizeof(data2)));
  const uint8_t data3[] = {0x39,0x2C,0x00,0x34,0x02};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xCB, data3, sizeof(data3)));
  const uint8_t data4[] = {0x20};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF7, data4, sizeof(data4)));
  const uint8_t data5[] = {0x00,0x00};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xEA, data5, sizeof(data5)));
  const uint8_t data6[] = {0x20};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xbb, data6, sizeof(data6)));
  const uint8_t data7[] = {0x00};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xc3, data7, sizeof(data7)));
  const uint8_t data8[] = {0x20};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC4, data8, sizeof(data8)));
  const uint8_t data9[] = {0x20};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC5, data9, sizeof(data9)));
  const uint8_t data10[] = {0x10};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC6, data10, sizeof(data10)));
  const uint8_t data11[] = {0xB0};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xC7, data11, sizeof(data11)));
  const uint8_t data12[] = {0x60};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x36, data12, sizeof(data12)));
  const uint8_t data13[] = {0x55};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x3A, data13, sizeof(data13)));
  const uint8_t data14[] = {0x00,0x1B};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xB1, data14, sizeof(data14)));
  const uint8_t data15[] = {0x08};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xF2, data15, sizeof(data15)));
  const uint8_t data16[] = {0x01};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x26, data16, sizeof(data16)));
  const uint8_t data17[] = {0xD0,0x00,0x02,0x07,0x0A,0x28,0x32,0x44,0x42,0x06,0x0E,0x12,0x14,0x17};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE0, data17, sizeof(data17)));
  const uint8_t data18[] = {0xD0,0x00,0x02,0x07,0x0A,0x28,0x31,0x54,0x47,0x0E,0x1C,0x17,0x1B,0x1E};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xE1, data18, sizeof(data18)));
  const uint8_t data19[] = {0x07};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0xB7, data19, sizeof(data19)));
 }
private:
 uint8_t primary_source_ = 0;
 void PollKeys() {
  const int64_t now = esp_timer_get_time();
  if (now - polled_ < 10000) return;
  polled_ = now;
  uint16_t input = 0;
  if (!expander_ || !expander_->ReadInputs(input)) { keys_.Reset(); return; }
  // 上游 L 是低有效、M 是高有效；不能把整组扩展器按键假定为相同极性。
  const uint8_t pressed = (!(input & (1U << 5)) ? 1 : 0) | ((input & (1U << 7)) ? 2 : 0);
  keys_.Update(pressed, now);
 }
 BoardI2cBus bus_{48, 47};
 // 先销毁设备，再销毁其总线。
 std::optional<Tca9555> expander_;
 DebouncedNavigation keys_;
 int64_t polled_ = 0;
};
