#include "voice/audio.hpp"
// SPD2010 只编译显示、电源及 Base 导航业务。
#include "touch_spi_board.hpp"
#include "i2c_bus.hpp"
#include "tca9554_reset.hpp"
#include "esp_lcd_spd2010.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_spd2010.h"

namespace {
const spd2010_vendor_config_t kVendor{
 .init_cmds=nullptr, .init_cmds_size=0, .flags={.use_qspi_interface=1},
};
const TouchConfig kTouch{
 .sda=11, .scl=10, .reset=-1, .interrupt=4,
 .x_max=412, .y_max=412, .address=0x53, .command_bits=0, .clock_hz=100000,
 .swap_xy=false, .mirror_x=false, .mirror_y=false,
};
const SpiBoardConfig kConfig{
 .type="esp32-s3-touch-lcd-1.46",
 .width=412,
 .height=412,
 .mosi=46,
 .sclk=40,
 .cs=21,
 .dc=-1,
 .reset=-1,
 .backlight=5,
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
 .action=0,
 .up=-1,
 .down=-1,
 .vendor_config=&kVendor,
 .quad_mode=true,
 .data1=45,
 .data2=42,
 .data3=41,
 .apply_orientation=false,
 .apply_inversion = false,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 48;
    c.ws = 38;
    c.dout = 47;
    c.mic_bclk = 15;
    c.mic_ws = 2;
    c.din = 39;
    c.speaker_slot_mask = 1;
    c.microphone_slot_mask = 2;
    return true;
  }
 HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_spd2010, kTouch, esp_lcd_touch_new_i2c_spd2010) {}
 bool RoundDisplay() const override { return true; }
protected:
 void InitializePower() override {
  SetOutput(7, true); // 开机即保持电源，早于屏幕复位及联网。
  Tca9554Reset(I2cBus(), 0x20, 0x03, 300);
 }
 // SPD2010 不实现 swap_xy，即使传 false 也会报错；只调用支持的镜像接口。
 void ConfigurePanel() override { ESP_ERROR_CHECK(esp_lcd_panel_mirror(Panel(), false, false)); }
};
DECLARE_BOARD(HardwareBoard)
