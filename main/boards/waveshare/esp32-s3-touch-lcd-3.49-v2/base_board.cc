#include "voice/audio.hpp"
#include <cstring>
// 原生竖屏布局；触控按上游坐标关系映射，异常值由驱动在 mirror 前拒绝。
#include "axs15231b_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_panel_ops.h"
namespace {
const axs15231b_lcd_init_cmd_t kInit[] = {{0x11, nullptr, 0, 100}, {0x29, nullptr, 0, 100}};
const axs15231b_vendor_config_t kVendor = [] {
 axs15231b_vendor_config_t config{};
 config.init_cmds=kInit; config.init_cmds_size=2;
 config.flags.use_qspi_interface=1;
 return config;
}();
const SpiBoardConfig kConfig{
 .type="esp32-s3-touch-lcd-3.49-v2",
 .width=172,
 .height=640,
 .mosi=11,
 .sclk=10,
 .cs=9,
 .dc=-1,
 .reset=-1,
 .backlight=42,
 .spi_mode=3,
 .clock_hz=40000000,
 .offset_x=0,
 .offset_y=0,
 .mirror_x=false,
 .mirror_y=false,
 .swap_xy=false,
 .invert=false,
 .bgr=false,
 .backlight_active_low=true,
 .action=0,
 .up=-1,
 .down=-1,
 .vendor_config=&kVendor,
 .quad_mode=true,
 .data1=12,
 .data2=13,
 .data3=14,
 .apply_inversion = false,
};
const TouchConfig kTouch{
 .sda=17,
 .scl=18,
 .reset=-1,
 .interrupt=-1,
 .x_max=640,
 .y_max=172,
 .address=59,
 .command_bits=8,
 .clock_hz=300000,
 .swap_xy=true,
 .mirror_x=true,
 .mirror_y=false,
};
}
class HardwareBoard final : public Axs15231bBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 7;
    c.bclk = 15;
    c.ws = 46;
    c.dout = 45;
    c.din = 6;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard() : Axs15231bBoard(kConfig, kTouch) {}
protected:
 void InitializePower() override {
  I2cRegisters io(power_bus_.Get(), 0x20);
  io.Update(1, 0xe2, 0xe0);
  io.Update(3, 0xe2, 0);
 }
 void PreparePanelInit() override {
  I2cRegisters io(power_bus_.Get(), 0x20);
  io.Update(1, 0x20, 0x20);
  vTaskDelay(pdMS_TO_TICKS(30));
  io.Update(1, 0x20, 0);
  vTaskDelay(pdMS_TO_TICKS(250));
  io.Update(1, 0x20, 0x20);
  vTaskDelay(pdMS_TO_TICKS(30));
 }
 void ConfigurePanel() override {
  I2cRegisters io(power_bus_.Get(), 0x20);
  io.Update(1, 0x02, 0x02);
 }
private:
 // 电源扩展器与触控在不同物理总线，避免复用同一个 I2C 控制器。
 BoardI2cBus power_bus_{47, 48, I2C_NUM_1};
};
DECLARE_BOARD(HardwareBoard)
