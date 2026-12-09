#include "voice/audio.hpp"
#include <cstring>
// 本板仅提供显示、电源及输入差异；商店业务由 Base 共用。
#include "dsi_board.hpp"
#include "esp_lcd_jd9365.h"
#include "esp_lcd_touch_gt911.h"
#include "panel_commands.hpp"
#include "i2c_registers.hpp"
namespace {
const DsiBoardConfig kScreen=[] {
 DsiBoardConfig config{};config.type="esp32-p4-nano";
 config.dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;
 config.dpi.dpi_clock_freq_mhz=80;config.dpi.in_color_format=LCD_COLOR_FMT_RGB565;
 config.dpi.out_color_format=LCD_COLOR_FMT_RGB565;config.dpi.num_fbs=2;
 config.dpi.video_timing.h_size=800;config.dpi.video_timing.v_size=1280;
 config.dpi.video_timing.hsync_pulse_width=20;config.dpi.video_timing.hsync_back_porch=20;config.dpi.video_timing.hsync_front_porch=40;
 config.dpi.video_timing.vsync_pulse_width=10;config.dpi.video_timing.vsync_back_porch=4;config.dpi.video_timing.vsync_front_porch=30;
 config.lanes=2;config.lane_mbps=1500;config.ldo_channel=3;config.ldo_mv=2500;
 config.reset=-1;config.backlight=-1;config.action=35;config.backlight_active_low=false;
 return config;
}();
const TouchConfig kTouch{7,8,-1,-1,800,1280,0x5d,16,100000,false,false,false,0x14};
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
    c.i2c_port = 1;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

 HardwareBoard():DsiBoard(kScreen,kTouch,esp_lcd_touch_new_i2c_gt911,I2C_NUM_1){}
protected:
 void InitializePower() override {
  SetOutput(53,false); // Base 不启动音频功放。
  I2cRegisters controller(I2cBus(),0x45);
  controller.Write(0x95,0x11);controller.Write(0x95,0x17);controller.Write(0x96,0);
 }
 void EnableBacklight() override { I2cRegisters controller(I2cBus(),0x45);controller.Write(0x96,0xff); }
 esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,esp_lcd_dsi_bus_handle_t bus,
                       const esp_lcd_dpi_panel_config_t &dpi,esp_lcd_panel_handle_t *panel) override{
  jd9365_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
  vendor.mipi_config.lane_num=2;vendor.init_cmds=lcd_init_cmds;vendor.init_cmds_size=sizeof(lcd_init_cmds)/sizeof(lcd_init_cmds[0]);
  esp_lcd_panel_dev_config_t config{};config.reset_gpio_num=static_cast<gpio_num_t>(-1);
  config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;config.bits_per_pixel=16;config.vendor_config=&vendor;
  return esp_lcd_new_panel_jd9365(io,&config,panel);
 }
};
DECLARE_BOARD(HardwareBoard)
