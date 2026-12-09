#include "voice/audio.hpp"
#include <cstring>
// 原生 P4 SPI 屏，与 DSI 屏共用同一商店；只链接本板需要的传输与触摸。
#include "touch_spi_board.hpp"
#include "esp_lcd_st7796.h"
#include "esp_lcd_touch_ft5x06.h"
namespace {
const SpiBoardConfig kScreen{
 .type="esp32-p4-wifi6-touch-lcd-3.5",.width=320,.height=480,
 .mosi=20,.sclk=21,.cs=23,.dc=26,.reset=27,.backlight=28,
 .spi_mode=3,.clock_hz=80000000,.offset_x=0,.offset_y=0,
 .mirror_x=true,.mirror_y=false,.swap_xy=false,.invert=true,.bgr=true,
 .backlight_active_low=false,.action=35,.up=-1,.down=-1,
};
// 驱动先镜像 raw X 再交换轴；raw 必须是 480x320，输出才是 320x480。
const TouchConfig kTouch{7,8,29,50,480,320,0x38,8,400000,true,true,false};
}
class HardwareBoard final:public TouchSpiBoard{
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 7;
    c.scl = 8;
    c.mclk = 13;
    c.bclk = 12;
    c.ws = 10;
    c.dout = 9;
    c.din = 11;
    c.pa = 53;
    c.address = 48;
    c.i2c_port = 1;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

 HardwareBoard():TouchSpiBoard(kScreen,esp_lcd_new_panel_st7796,kTouch,esp_lcd_touch_new_i2c_ft5x06){}
protected:
 void InitializePower() override {SetOutput(53,false);}
};
DECLARE_BOARD(HardwareBoard)
