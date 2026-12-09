#include "voice/audio.hpp"
#include <cstring>
// CoreP4X 的硬件差异仅在本目录；不引入 M5 音频、摄像头或后台轮询。
#include "dsi_board.hpp"
#include "esp_lcd_touch_cst3530.h"
#include "esp_log.h"
#include "i2c_registers.hpp"
#include "panel_commands.hpp"
namespace {
const DsiBoardConfig kScreen=[] {
 DsiBoardConfig c{};c.type="m5stack-corep4x";
 c.dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;c.dpi.dpi_clock_freq_mhz=24;
 c.dpi.in_color_format=LCD_COLOR_FMT_RGB565;c.dpi.out_color_format=LCD_COLOR_FMT_RGB565;c.dpi.num_fbs=2;
 auto &v=c.dpi.video_timing;v.h_size=480;v.v_size=480;
 v.hsync_pulse_width=2;v.hsync_back_porch=40;v.hsync_front_porch=40;
 v.vsync_pulse_width=4;v.vsync_back_porch=8;v.vsync_front_porch=200;
 c.lanes=2;c.lane_mbps=600;c.ldo_channel=3;c.ldo_mv=2500;
 c.reset=-1;c.backlight=-1;c.action=0;return c;
}();
constexpr FramebufferTransform kOrientation{.mirror_x = true, .mirror_y = true};
const TouchConfig kBus{11,9,-1,1,480,480,ESP_LCD_TOUCH_IO_I2C_CST3530_ADDRESS,8,100000,false,true,true};
}
class HardwareBoard final:public DsiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 11;
    c.scl = 9;
    c.mclk = 2;
    c.bclk = 6;
    c.ws = 4;
    c.dout = 3;
    c.din = 5;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {11, 9, 79, 5, 1, 1, 0, false};
    c.switches[1] = {11, 9, 79, 5, 4, 4, 0, true};
    return true;
  }

 HardwareBoard():DsiBoard(kScreen,kBus,esp_lcd_touch_new_i2c_cst3530,I2C_NUM_1,kOrientation){}
protected:
 void ConfigureTouch(esp_lcd_touch_config_t &config, uint8_t) override {
  config.driver_data = I2cBus(); // CST3530 sends 32-bit commands through the native bus.
 }
 void InitializePower() override {
  // Upstream calls M5PM1::setChargeEnable(true) at 100 kHz.
  I2cRegisters pmic(I2cBus(), 0x6e);
  if (!pmic.TryUpdate(0x06, 0x01, 0x01)) {
   ESP_LOGW("corep4x", "Could not enable battery charging");
  }
  I2cRegisters io(I2cBus(),0x4f);
  // M5IOE1 引脚编号从 1 开始：G9/10/11 对应 bit8/9/10。
  constexpr uint16_t mask=0x0785;
  const auto update=[&](uint8_t reg,uint16_t value){
   io.Update(reg,uint8_t(mask),uint8_t(value));
   io.Update(reg+1,uint8_t(mask>>8),uint8_t(value>>8));
  };
  io.Update(0x1c,0x80,0); // 先停用旧 App 可能遗留的背光 PWM。
  update(0x05,0x0680); // LCD 电源/复位和 TP 复位高；背光、音频、PA 低。
  update(0x09,0);update(0x0b,0);update(0x13,0);update(0x03,mask);
  io.Update(0x05,0x80,0);vTaskDelay(pdMS_TO_TICKS(10)); // M5IOE1 G8: TP_RST
  io.Update(0x05,0x80,0x80);vTaskDelay(pdMS_TO_TICKS(50));
  vTaskDelay(pdMS_TO_TICKS(20));
  io.Update(0x06,0x04,0);vTaskDelay(pdMS_TO_TICKS(10));
  io.Update(0x06,0x04,0x04);vTaskDelay(pdMS_TO_TICKS(120));
 }
 esp_err_t CreatePanel(esp_lcd_panel_io_handle_t io,esp_lcd_dsi_bus_handle_t bus,
                       const esp_lcd_dpi_panel_config_t &dpi,esp_lcd_panel_handle_t *panel) override {
  command_io_=io; // 借用；生命周期由 DsiBoard 唯一拥有。
  vTaskDelay(pdMS_TO_TICKS(50));
  return esp_lcd_new_panel_dpi(bus,&dpi,panel);
 }
 void ConfigurePanel(esp_lcd_panel_handle_t) override {
  // 标准 DCS 页、颜色格式与小智的 MIT 原厂玻璃表；面板数据常驻只读区。
  const uint8_t zero=0,format=0x55;
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(command_io_,0xf0,&zero,1));
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(command_io_,0x36,&zero,1));
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(command_io_,0x3a,&format,1));
  for(const auto &command:st7102_init_cmds){
   ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(command_io_,command.cmd,command.data,command.data_bytes));
   if(command.delay_ms)vTaskDelay(pdMS_TO_TICKS(command.delay_ms));
  }
 }
 void EnableBacklight() override {
  I2cRegisters io(I2cBus(),0x4f);
  io.Write(0x25,0xe8);io.Write(0x26,0x03); // 原生 1000Hz / PWM1 / 90%。
  constexpr uint16_t duty=90*4095/100;
  io.Write(0x1b,uint8_t(duty));io.Write(0x1c,uint8_t(0x80|(duty>>8)));
 }
private:
 esp_lcd_panel_io_handle_t command_io_=nullptr;
};
DECLARE_BOARD(HardwareBoard)
