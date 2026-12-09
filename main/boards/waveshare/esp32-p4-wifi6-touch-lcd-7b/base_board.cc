#include "voice/audio.hpp"
#include <cstring>
// 本板仅提供显示、电源及输入差异；商店业务由 Base 共用。
#include "dsi_board.hpp"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_touch_gt911.h"
namespace {
const DsiBoardConfig kScreen=[] {
 DsiBoardConfig config{};config.type="esp32-p4-wifi6-touch-lcd";
 config.dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;
 config.dpi.dpi_clock_freq_mhz=52;config.dpi.in_color_format=LCD_COLOR_FMT_RGB565;
 config.dpi.out_color_format=LCD_COLOR_FMT_RGB565;config.dpi.num_fbs=2;
 config.dpi.video_timing.h_size=1024;config.dpi.video_timing.v_size=600;
 config.dpi.video_timing.hsync_pulse_width=10;config.dpi.video_timing.hsync_back_porch=160;config.dpi.video_timing.hsync_front_porch=160;
 config.dpi.video_timing.vsync_pulse_width=1;config.dpi.video_timing.vsync_back_porch=23;config.dpi.video_timing.vsync_front_porch=12;
 config.lanes=2;config.lane_mbps=900;config.ldo_channel=3;config.ldo_mv=2500;
 config.reset=33;config.backlight=32;config.action=35;config.backlight_active_low=true;
 return config;
}();
const TouchConfig kTouch{7,8,-1,-1,1024,600,0x5d,16,400000,false,false,false,0x14};
}
class HardwareBoard final:public DsiBoard{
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
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard():DsiBoard(kScreen,kTouch,esp_lcd_touch_new_i2c_gt911,I2C_NUM_1){}
protected:
 void InitializePower() override {
  SetOutput(53,false); // Base 不启动音频功放。
 }
 esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,esp_lcd_dsi_bus_handle_t bus,
                       const esp_lcd_dpi_panel_config_t &dpi,esp_lcd_panel_handle_t *panel) override{
  ek79007_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
  esp_lcd_panel_dev_config_t config{};config.reset_gpio_num=static_cast<gpio_num_t>(33);
  config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;config.bits_per_pixel=16;config.vendor_config=&vendor;
  return esp_lcd_new_panel_ek79007(io,&config,panel);
 }
};
DECLARE_BOARD(HardwareBoard)
