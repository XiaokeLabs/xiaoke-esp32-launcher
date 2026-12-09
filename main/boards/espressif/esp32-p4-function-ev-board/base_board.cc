#include "voice/audio.hpp"
#include <cstring>
// P4 / P4X 共用原厂 LCD 适配器，芯片修订只在本板 defaults 中选择。
#include "dsi_board.hpp"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_touch_gt911.h"
namespace {
const DsiBoardConfig kScreen=[] {
 DsiBoardConfig config{};config.type="esp32-p4-function-ev-board";
 // 原厂 60Hz 参数；逐字段填充零初始化的 IDF 6 结构，避免厂商宏遗漏新增字段。
 config.dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;
 config.dpi.dpi_clock_freq_mhz=52;
 config.dpi.in_color_format=LCD_COLOR_FMT_RGB565;
 config.dpi.video_timing.h_size=1024;config.dpi.video_timing.v_size=600;
 config.dpi.video_timing.hsync_pulse_width=10;config.dpi.video_timing.hsync_back_porch=160;
 config.dpi.video_timing.hsync_front_porch=160;config.dpi.video_timing.vsync_pulse_width=1;
 config.dpi.video_timing.vsync_back_porch=23;config.dpi.video_timing.vsync_front_porch=12;
 config.dpi.num_fbs=2;
 config.lanes=2;config.lane_mbps=1000;config.ldo_channel=3;config.ldo_mv=2500;
 config.reset=27;config.backlight=26;config.action=0;
 config.mirror_x=true;config.mirror_y=true;config.apply_mirror=true;
 return config;
}();
const TouchConfig kTouch{7,8,-1,-1,1024,600,0x5d,16,400000,false,true,true,0x14};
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
 void InitializePower() override {SetOutput(53,false);}
 esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,esp_lcd_dsi_bus_handle_t bus,
                       const esp_lcd_dpi_panel_config_t &dpi,esp_lcd_panel_handle_t *panel) override{
  ek79007_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
  esp_lcd_panel_dev_config_t config{};config.reset_gpio_num=GPIO_NUM_27;
  config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;config.bits_per_pixel=16;config.vendor_config=&vendor;
  return esp_lcd_new_panel_ek79007(io,&config,panel);
 }
};
DECLARE_BOARD(HardwareBoard)
