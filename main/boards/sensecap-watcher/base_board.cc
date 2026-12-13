#include "voice/audio.hpp"
#include <cstring>
// SPD2010 显示与触控使用独立总线，旋钮与音频共用扩展器所在总线。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "sampled_navigation.hpp"
#include "rotary_encoder.hpp"
#include "touch_input.hpp"
#include <optional>
#include "esp_lcd_spd2010.h"
#include "esp_lcd_touch_spd2010.h"
#include "esp_lcd_panel_ops.h"
namespace {
const spd2010_vendor_config_t kVendor{
 .init_cmds=nullptr, .init_cmds_size=0, .flags={.use_qspi_interface=1},
};
const SpiBoardConfig kConfig{
 .type="sensecap-watcher",
 .width=412,
 .height=412,
 .mosi=9,
 .sclk=7,
 .cs=45,
 .dc=-1,
 .reset=-1,
 .backlight=8,
 .spi_mode=3,
 .clock_hz=40000000,
 .offset_x=0,
 .offset_y=0,
 .mirror_x=false,
 .mirror_y=false,
 .swap_xy=false,
 .invert=false,
 .bgr=false,
 .backlight_active_low=false,
 .action=-1,
 .up=-1,
 .down=-1,
 .vendor_config=&kVendor,
 .quad_mode=true,
 .data1=1,
 .data2=14,
 .data3=13,
 .apply_orientation=false,
};
const TouchConfig kTouch{
 .sda=39, .scl=38, .reset=-1, .interrupt=-1,
 .x_max=412, .y_max=412, .address=ESP_LCD_TOUCH_IO_I2C_SPD2010_ADDRESS,
 .command_bits=0, .clock_hz=100000,
 .swap_xy=false, .mirror_x=false, .mirror_y=false,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 10;
    c.bclk = 11;
    c.ws = 12;
    c.dout = 16;
    c.din = 15;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7243e;
    c.input_address = 40;
    c.input_slots = 2;
    c.input_slot = 1;
    c.input_gain = 30;
    c.switches[0] = {47, 48, 33, 3, 16, 16, 0, true};
    return true;
  }

 HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_spd2010) {}
 const char *NavigationHint() const override { return "Turn: choose; press knob: open"; }
 bool HasPointer() const override { return touch_.Available(); }
 bool HasPhysicalColumnGesture() const override { return false; }
 bool ReadPointer(BoardPointer &point) override {
  return touch_.Read(point, DisplayWidth(), DisplayHeight());
 }
 void DiscardDirectionEdges() override { encoder_.Discard(); }
 bool ButtonPressed(BoardButton b) override {
  Poll();
  if(b==BoardButton::Down && encoder_.Pressed(true))return true;
  if(b==BoardButton::Up && encoder_.Pressed(false))return true;
  return knob_.Pressed(b);
 }
 bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
     Poll();
     input = knob_.TakePrimary();
     return true;
 }
 bool ButtonRead(BoardButton b) override { Poll();return knob_.Read(b); }
 bool RoundDisplay() const override { return true; }
protected:
 void InitializePower() override {
  // LCD 断电时先拉低 SPI 与触摸线，沿用原板的上电顺序，防止反向供电。
  for(int pin:{39,38,7,9,1,14,13,45,8})SetOutput(pin,false);
  io_.emplace(bus_.Get(),0x21);
  io_->Outputs(0xdf00,0x0400); // 系统保持先开，其它 Base 不用的负载保持关闭。
  io_->Inputs(0x20ff);
  vTaskDelay(pdMS_TO_TICKS(100));
  io_->Set(0x0200,0x0200); // LCD 电源上电，PA、摄像头、SD/Grove 电源不启用。
  vTaskDelay(pdMS_TO_TICKS(50));
  // 触控总线初始化前，释放原先临时拉低的 I2C 管脚。
  ESP_ERROR_CHECK(gpio_reset_pin(GPIO_NUM_39));ESP_ERROR_CHECK(gpio_reset_pin(GPIO_NUM_38));
  SetOutput(46,true);SetOutput(21,true); // 未使用的 SD/AI SPI 从机不选中。
 }
 // SPD2010 不实现 swap_xy，即使传 false 也会报错；只调用支持的镜像接口。
 void ConfigurePanel() override { ESP_ERROR_CHECK(esp_lcd_panel_mirror(Panel(), false, false)); }
 void InitializeInputs() override {
  encoder_.Initialize();
  touch_.Initialize(touch_bus_.Get(), kTouch, esp_lcd_touch_new_i2c_spd2010);
 }
private:
 void Poll(){
  const auto now=esp_timer_get_time();if(now-polled_<10000)return;polled_=now;
  uint16_t value=0;
  if(!io_ || !io_->ReadInputs(value)){knob_.Reset();return;}
  knob_.Update(value&8 ? 0 : 4,now);
 }
 BoardI2cBus bus_{47,48};
 BoardI2cBus touch_bus_{kTouch.sda, kTouch.scl, I2C_NUM_1};
 TouchInput touch_;
 std::optional<Tca9555> io_;
 RotaryEncoder encoder_{41,42};
 SampledNavigation knob_;
 int64_t polled_=0;
};
DECLARE_BOARD(HardwareBoard)
