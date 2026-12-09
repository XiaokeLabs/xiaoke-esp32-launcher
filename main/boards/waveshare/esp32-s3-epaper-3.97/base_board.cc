#include "voice/audio.hpp"
#include <cstring>
// Base-only native electronic-paper transport; source records: UPSTREAM.json.
#include "packed_spi_board.hpp"
#include "esp_timer.h"
#include <array>
#include "i2c_bus.hpp"
#include "i2c_registers.hpp"
namespace {
constexpr PackedSpiConfig kConfig{"esp32-s3-epaper-3.97",800,480,12,11,10,9,46,20000000,0};
}
class HardwareBoard final:public PackedSpiBoard{
public:
 bool AllowsTextAnimation() const override { return false; }
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 41;
    c.scl = 42;
    c.mclk = 13;
    c.bclk = 14;
    c.ws = 47;
    c.dout = 48;
    c.din = 21;
    c.pa = 39;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

 HardwareBoard():PackedSpiBoard(kConfig){}
protected:
 void InitializePower() override{
  Set(39,false); // PA 关闭；不初始化音频 codec。
  I2cRegisters pmic(bus_.Get(),0x34);
  pmic.Update(0x22,0x07,0x06);pmic.Update(0x27,0x13,0x10);
  // 电压先于使能；保留充电参数和其它未使用 rail 的既有配置。
  pmic.Update(0x82,0x1f,18); // DC1 3.3V
  pmic.Update(0x92,0x1f,28);pmic.Update(0x93,0x1f,28);pmic.Update(0x94,0x1f,28);
  pmic.Update(0x80,1,1);pmic.Update(0x90,7,7);
 }
 void InitializePanel() override{
  gpio_config_t pin{};pin.mode=GPIO_MODE_INPUT;pin.pin_bit_mask=1ULL<<3;
  ESP_ERROR_CHECK(gpio_config(&pin));FullMode();
 }
 void PackFrame(uint8_t *out,const uint16_t *source) override{
  for(size_t byte=0;byte<48000;++byte){
   uint8_t value=0;
   for(unsigned bit=0;bit<8;++bit)if(source[byte*8+bit]>=0x8000)value|=0x80>>bit;
   out[byte]=value;
  }
 }
 void WriteFrame(const uint8_t *pixels,size_t bytes) override{
  ESP_ERROR_CHECK(bytes==previous_.size() ? ESP_OK : ESP_ERR_INVALID_SIZE);
  if(valid_ && std::memcmp(previous_.data(),pixels,bytes)==0)return;
  // 使用原生全刷新。上游局刷地址帮助函数存在乘 8 的歧义，未经手册/实机确认不套用。
  Cursor();Command(0x24);Data(pixels,bytes);Trigger(0xf7);
  std::memcpy(previous_.data(),pixels,bytes);valid_=true;
 }
private:
 void Ready(){
  const int64_t deadline=esp_timer_get_time()+30000000;
  vTaskDelay(pdMS_TO_TICKS(10));
  while(gpio_get_level(static_cast<gpio_num_t>(3))){
   ESP_ERROR_CHECK(esp_timer_get_time()<deadline ? ESP_OK : ESP_ERR_TIMEOUT);
   vTaskDelay(pdMS_TO_TICKS(10));
  }
 }
 void FullMode(){
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));Reset(false);vTaskDelay(pdMS_TO_TICKS(2));
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));Ready();Command(0x12);Ready();
  Register(0x18,0x80);
  const uint8_t soft[]={0xae,0xc7,0xc3,0xc0,0x80},driver[]={0xdf,1,2};
  const uint8_t x[]={0,0,0x1f,3},y[]={0xdf,1,0,0};
  Command(0x0c,soft,5);Command(0x01,driver,3);Register(0x3c,1);Register(0x11,1);
  Command(0x44,x,4);Command(0x45,y,4);Cursor();Ready();
 }
 void Cursor(){const uint8_t x[]={0,0},y[]={0xdf,1};Command(0x4e,x,2);Command(0x4f,y,2);}
 void Register(uint8_t command,uint8_t value){Command(command,&value,1);}
 void Trigger(uint8_t mode){Register(0x22,mode);Command(0x20);Ready();}
 static void Set(int pin,bool high){
  gpio_config_t output{};output.mode=GPIO_MODE_OUTPUT;output.pin_bit_mask=1ULL<<pin;
  ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin),high));ESP_ERROR_CHECK(gpio_config(&output));
 }
 BoardI2cBus bus_{41,42};
 bool valid_=false;
 std::array<uint8_t,48000> previous_{};
};
DECLARE_BOARD(HardwareBoard)
