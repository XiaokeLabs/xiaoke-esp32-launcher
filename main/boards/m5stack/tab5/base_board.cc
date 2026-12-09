#include "voice/audio.hpp"
#include <cstring>
// Tab5 的三种原厂玻璃在上电后识别；共用商店、安装器和输入语义。
#include "dsi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_ili9881c.h"
#include "esp_lcd_st7121.h"
#include "esp_lcd_st7123.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lcd_touch_st7123.h"
#include "esp_lcd_panel_ops.h"
#include "panel_commands.hpp"
namespace {
const DsiBoardConfig kScreen=[] {
 DsiBoardConfig c{};c.type="m5stack-tab5";
 c.dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;c.dpi.dpi_clock_freq_mhz=60;
 c.dpi.in_color_format=LCD_COLOR_FMT_RGB565;c.dpi.out_color_format=LCD_COLOR_FMT_RGB565;c.dpi.num_fbs=2;
 auto &v=c.dpi.video_timing;v.h_size=720;v.v_size=1280;
 v.hsync_pulse_width=40;v.hsync_back_porch=140;v.hsync_front_porch=40;
 v.vsync_pulse_width=4;v.vsync_back_porch=20;v.vsync_front_porch=20;
 c.lanes=2;c.lane_mbps=900;c.ldo_channel=3;c.ldo_mv=2500;
 c.reset=-1;c.backlight=22;c.action=0;return c;
}();
const TouchConfig kTouch{31,32,-1,23,720,1280,0x14,16,100000,false,false,false,0x5d};
}
class HardwareBoard final:public DsiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8388;
    c.sda = 31;
    c.scl = 32;
    c.mclk = 30;
    c.bclk = 27;
    c.ws = 29;
    c.dout = 26;
    c.din = 28;
    c.pa = -1;
    c.address = 32;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_slot = 0;
    c.input_gain = 30;
    c.switches[0] = {31, 32, 67, 5, 2, 2, 0, true};
    return true;
  }

 HardwareBoard():DsiBoard(kScreen,kTouch,esp_lcd_touch_new_i2c_gt911,I2C_NUM_1){}
protected:
 void InitializePower() override {
  SetOutput(22,false); // 整个识别和初始化阶段保持背光关闭。
  const auto bus=I2cBus();I2cRegisters display(bus,0x43),system(bus,0x44);
  display.Write(0x01,0xff);
  display.Write(0x03,0x7f);display.Write(0x07,0);display.Write(0x0d,0x7f);
  display.Write(0x0b,0x7f);display.Write(0x09,0x80);display.Write(0x11,0x7f);
  display.Write(0x05,0x30); // 只启用 LCD/TP 复位，PA、外部5V、摄像头保持关闭。
  // 系统扩展器仅改 WLAN_PWR，保留原 App/PMIC 的充电与 USB 电源策略。
  system.Update(0x05,0x01,0x01);system.Update(0x07,0x01,0);
  system.Update(0x03,0x01,0x01);
  ESP_ERROR_CHECK(gpio_reset_pin(GPIO_NUM_23));
  display.Update(0x05,0x30,0);vTaskDelay(pdMS_TO_TICKS(100));
  display.Update(0x05,0x30,0x30);vTaskDelay(pdMS_TO_TICKS(100));
 }
 void ConfigureHardware(DsiBoardConfig &screen,TouchConfig &touch,TouchInput::Factory &factory) override {
  if(i2c_master_probe(I2cBus(),0x55,200)!=ESP_OK)return; // 原厂 ILI9881C + GT911。
  // 使用原生 16 位寄存器读；临时设备不泄露到下一次初始化。
  i2c_device_config_t c{};c.dev_addr_length=I2C_ADDR_BIT_LEN_7;c.device_address=0x55;c.scl_speed_hz=100000;
  i2c_master_dev_handle_t device=nullptr;
  ESP_ERROR_CHECK(i2c_master_bus_add_device(I2cBus(),&c,&device));
  const uint8_t address[]={0,0};uint8_t version=3;
  const auto read=i2c_master_transmit_receive(device,address,2,&version,1,100);
  ESP_ERROR_CHECK(i2c_master_bus_rm_device(device));
  // 原厂将未知版本按 ST7123 处理，只有明确版本 1 选择 ST7121。
  panel_=read==ESP_OK && version==1 ? Panel::St7121 : Panel::St7123;
  screen.lane_mbps=965;screen.dpi.dpi_clock_freq_mhz=70;
  // CPU/PSRAM 始终 RGB565；DPI 硬件转换为 ST712x 的 RGB888 传输格式。
  screen.dpi.out_color_format=LCD_COLOR_FMT_RGB888;
  auto &v=screen.dpi.video_timing;v.hsync_pulse_width=2;v.hsync_back_porch=40;v.hsync_front_porch=40;
  v.vsync_pulse_width=panel_==Panel::St7121 ? 20 : 2;
  v.vsync_back_porch=panel_==Panel::St7121 ? 24 : 8;
  v.vsync_front_porch=panel_==Panel::St7121 ? 200 : 220;
  touch.address=0x55;touch.backup_address=0;factory=esp_lcd_touch_new_i2c_st7123;
 }
 esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,esp_lcd_dsi_bus_handle_t bus,
                       const esp_lcd_dpi_panel_config_t &dpi,esp_lcd_panel_handle_t *panel) override {
  esp_lcd_panel_dev_config_t config{};config.reset_gpio_num=GPIO_NUM_NC;
  config.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;
  config.bits_per_pixel=panel_==Panel::Ili9881c ? 16 : 24;
  if(panel_==Panel::St7121){
   st7121_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
   config.vendor_config=&vendor;return esp_lcd_new_panel_st7121(io,&config,panel);
  }
  if(panel_==Panel::St7123){
   st7123_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
   vendor.mipi_config.lane_num=2;config.vendor_config=&vendor;
   return esp_lcd_new_panel_st7123(io,&config,panel);
  }
  ili9881c_vendor_config_t vendor{};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;
  vendor.mipi_config.lane_num=2;vendor.init_cmds=tab5_lcd_ili9881c_specific_init_code_default;
  vendor.init_cmds_size=sizeof(tab5_lcd_ili9881c_specific_init_code_default)/sizeof(tab5_lcd_ili9881c_specific_init_code_default[0]);
  config.vendor_config=&vendor;return esp_lcd_new_panel_ili9881c(io,&config,panel);
 }
 void ConfigurePanel(esp_lcd_panel_handle_t panel) override {
  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel,true));
 }
private:
 enum class Panel{Ili9881c,St7121,St7123};
 Panel panel_=Panel::Ili9881c;
};
DECLARE_BOARD(HardwareBoard)
