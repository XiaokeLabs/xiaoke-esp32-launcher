#include "voice/audio.hpp"
#include <cstring>
// ESP-VoCat：同一板目录处理 PCB1.0/1.2，不启动聊天/音频/摄像头。
#include "touch_spi_board.hpp"
#include "panel_commands.hpp"
#include "nvs.h"
#include "esp_system.h"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
const SpiBoardConfig kConfig{
 .type="esp-vocat",
 .width=360,
 .height=360,
 .mosi=46,
 .sclk=18,
 .cs=14,
 .dc=-1,
 .reset=-1,
 .backlight=44,
 .spi_mode=0,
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
 .vendor_config=&vocat_lcd::kVendor,
 .quad_mode=true,
 .data1=13,
 .data2=11,
 .data3=12,
};
const TouchConfig kTouch{
 .sda=2,
 .scl=1,
 .reset=-1,
 .interrupt=10,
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
class HardwareBoard final:public TouchSpiBoard {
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
    c.din = revision_ == 1 ? 3 : 15;
    c.pa = revision_ == 1 ? 15 : 4;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard():TouchSpiBoard(kConfig,esp_lcd_new_panel_st77916,kTouch,esp_lcd_touch_new_i2c_cst816s){}
 bool RoundDisplay() const override {return true;}
protected:
 void InitializePower() override {
  SetOutput(9,false); // 原板运行保持电平；不得套用其他 VoCat 型号的电源脚。
  const auto bus=I2cBus();
  SetOutput(48,esp_reset_reason()!=ESP_RST_POWERON);
  uint8_t revision=0xff;nvs_handle_t saved=0;
  if(nvs_open("xiaoke_hw",NVS_READONLY,&saved)==ESP_OK){
   (void)nvs_get_u8(saved,"esp_vocat_rev",&revision);nvs_close(saved);
  }
  const bool known=revision<=1;
  if(!known){
   // 与原板冷启动探测一致；后续跨固件重启用持久板型，避免残余电荷假 ACK。
   SetOutput(48,false);vTaskDelay(pdMS_TO_TICKS(100));
   bool alive=i2c_master_probe(bus,0x18,100)==ESP_OK;
   revision=0;
   if(!alive){
    SetOutput(48,true);
    for(int i=0;i<10 && !alive;i++){
     vTaskDelay(pdMS_TO_TICKS(200));alive=i2c_master_probe(bus,0x18,100)==ESP_OK;
    }
    ESP_ERROR_CHECK(alive ? ESP_OK : ESP_ERR_NOT_FOUND);revision=1;
   }
   ESP_ERROR_CHECK(nvs_open("xiaoke_hw",NVS_READWRITE,&saved));
   auto result=nvs_set_u8(saved,"esp_vocat_rev",revision);
   if(result==ESP_OK)result=nvs_commit(saved);
   nvs_close(saved);ESP_ERROR_CHECK(result);
  }
  revision_=revision;
  SetOutput(48,revision==1);
  SetOutput(revision==1 ? 15 : 4,false); // PCB 专属 PA 关闭。
  if(revision==1){
   bool ready=false;
   for(int i=0;i<10 && !ready;i++){
    ready=i2c_master_probe(bus,0x15,50)==ESP_OK;
    if(!ready)vTaskDelay(pdMS_TO_TICKS(200));
   }
   ESP_ERROR_CHECK(ready ? ESP_OK : ESP_ERR_NOT_FOUND);
  }
  // 同一 ST77916 的两版 RESET 引脚和极性不同，板目录负责物理复位。
  const int reset=revision==1 ? 47 : 3;const bool active=revision==1;
  SetOutput(reset,!active);vTaskDelay(pdMS_TO_TICKS(10));
  SetOutput(reset,active);vTaskDelay(pdMS_TO_TICKS(10));
  SetOutput(reset,!active);vTaskDelay(pdMS_TO_TICKS(120));
 }
private:
 uint8_t revision_=0;
};
DECLARE_BOARD(HardwareBoard)
