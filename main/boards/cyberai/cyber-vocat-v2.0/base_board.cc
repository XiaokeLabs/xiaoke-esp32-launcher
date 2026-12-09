#include "voice/audio.hpp"
#include <cstring>
// CyberVoCat 2.0：复用 SPI/触控栈，只保留 Base 显示、电源与 Wi-Fi。
// 此板 GPIO0 是真实 BOOT 键；2.1 的电源/输入极性不同，不能复用此 bin。
#include "touch_spi_board.hpp"
#include "../common/st77916_init.hpp"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
const SpiBoardConfig kConfig{
 .type="cyber-vocat-v2.0",
 .width=360,
 .height=360,
 .mosi=13,
 .sclk=14,
 .cs=10,
 .dc=-1,
 .reset=21,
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
 .action=0,
 .up=-1,
 .down=-1,
 .vendor_config=&cyber_lcd::kVendor,
 .quad_mode=true,
 .data1=9,
 .data2=12,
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
    c.mclk = 42;
    c.bclk = 40;
    c.ws = 39;
    c.dout = 41;
    c.din = 38;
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
  SetOutput(7, true); // 2.0 的运行保持电平为高；必须早于任何耗时初始化。
  SetOutput(15, false); // 上游 Wi-Fi 基线关闭未使用的 ML307。
  SetOutput(18, true); // 低有效说话指示灯关闭。
  SetOutput(4, false); // Base 不运行音频，关闭功放。
 }
};
DECLARE_BOARD(HardwareBoard)
