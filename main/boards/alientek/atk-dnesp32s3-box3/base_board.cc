#include "voice/audio.hpp"
#include <cstring>
// BOX3 的扩展器沿用锁定 BSP 的 TCA95xx 寄存器协议，不按名称猜 AW9523。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "debounced_navigation.hpp"
#include <optional>
namespace {
const SpiBoardConfig kConfig{
    .type = "atk-dnesp32s3-box3",
    .width = 320,
    .height = 240,
    .mosi = 16,
    .sclk = 15,
    .cs = 47,
    .dc = 48,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 60000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
    .direct_confirm = true,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 3;
    c.scl = 2;
    c.mclk = 21;
    c.bclk = 38;
    c.ws = 39;
    c.dout = 40;
    c.din = 41;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {3, 2, 89, 3, 32, 32, 0, false};
    c.switches[1] = {3, 2, 89, 2, 32, 32, 0, true};
    return true;
  }

 HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
 const char *NavigationHint() const override { return "K1/K2: choose; BOOT: open; hold BOOT: return"; }
 bool ButtonRead(BoardButton b) override { Poll(); return keys_.Read(b) || SpiBoard::ButtonRead(b); }
 bool ButtonPressed(BoardButton b) override {
  Poll();
  const bool physical=SpiBoard::ButtonPressed(b);
  return keys_.Pressed(b) || physical;
 }
protected:
 void InitializePower() override {
  io_.emplace(bus_.Get(),0x59);
  // SYS3V3(bit11)、VBAT(bit12)、ADC select(bit4) 高；充电控制(bit2)、
  // 音频/摄像头专用电源与 PA 低，摄像头保持复位。先锁存再输出。
  io_->Write(0x02,0x10);io_->Write(0x03,0x18);
  io_->Write(0x12,0xff);io_->Write(0x13,0xff);
  io_->Update(0x11,0x10,0x10);
  io_->Write(0x04,0x0b);io_->Write(0x05,0);
 // K1/K2 与电池充电状态输入，不驱动它们。
 }
private:
 void Poll() {
  const int64_t now=esp_timer_get_time();
  if(now-polled_<10000)return;
  polled_=now;
  uint16_t value=0;
  uint8_t low=0,high=0;
  if(!io_ || !io_->TryRead(0,low) || !io_->TryRead(1,high)){keys_.Reset();return;}
  value=low|(uint16_t(high)<<8);
  keys_.Update((!(value&1)?1:0) | ((value&2)?2:0),now);
 }
 BoardI2cBus bus_{3,2};
 std::optional<I2cRegisters> io_;
 DebouncedNavigation keys_;
 int64_t polled_=0;
};
DECLARE_BOARD(HardwareBoard)
