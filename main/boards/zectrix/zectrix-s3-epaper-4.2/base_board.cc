#include "voice/audio.hpp"
#include <cstring>
// 原厂全刷与温度补偿；省去 App 的字体/睡眠/NFC/RTC 和刷新工作任务。
#include "packed_spi_board.hpp"
#include "pixels.hpp"
#include "esp_timer.h"
#include <array>
namespace {
constexpr PackedSpiConfig kConfig{"zectrix-s3-epaper-4.2",400,300,13,12,11,10,9,40000000,0,true};
}
class HardwareBoard final:public PackedSpiBoard{
public:
 bool AllowsTextAnimation() const override { return false; }
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 14;
    c.bclk = 15;
    c.ws = 38;
    c.dout = 45;
    c.din = 16;
    c.pa = 46;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

 HardwareBoard():PackedSpiBoard(kConfig){}
 const char *NavigationHint() const override{return "Up/down: choose; BOOT: open; hold BOOT: return";}
 bool ButtonRead(BoardButton b) override{return keys_.Read(b);}
 bool ButtonPressed(BoardButton b) override{return keys_.Pressed(b);}
 bool ButtonLongPress(BoardButton b,uint32_t ms) override{return keys_.LongPress(b,ms);}
protected:
 void InitializePower() override{
  // GPIO hold 会跨软件重启保留；App 退出后先解除，预置后再使能输出。
  Set(17,true);Set(6,true);Set(42,true);Set(46,false);Set(3,true);Set(21,false);
  keys_.Initialize();
 }
 void InitializePanel() override{
  gpio_config_t busy{};busy.mode=GPIO_MODE_INPUT;busy.pin_bit_mask=1ULL<<8;
  ESP_ERROR_CHECK(gpio_config(&busy));
  vTaskDelay(pdMS_TO_TICKS(10));Reset(true);vTaskDelay(pdMS_TO_TICKS(10));
  Reset(false);vTaskDelay(pdMS_TO_TICKS(20));Reset(true);vTaskDelay(pdMS_TO_TICKS(10));Ready();
  const uint8_t panel[]={0x2f,0x2e};Command(0,panel,2);Register(0xe9,1);Ready();
 }
 void PackFrame(uint8_t *destination,const uint16_t *source) override{
  for(unsigned byte=0;byte<15000;++byte){
   uint8_t value=0;
   for(unsigned bit=0;bit<8;++bit)if(source[byte*8+bit]>=0x8000)value|=0x80>>bit;
   destination[byte]=value;
  }
 }
 void WriteFrame(const uint8_t *pixels,size_t bytes) override{
  ESP_ERROR_CHECK(bytes==previous_.size() ? ESP_OK : ESP_ERR_INVALID_SIZE);
  if(valid_ && std::memcmp(previous_.data(),pixels,bytes)==0)return;
  Command(0x40);Ready();const uint8_t temperature=ReadDataByte();
  Register(0xe0,2);Register(0xe6,zectrix_epaper::TemperatureSetting(temperature));
  Command(0xa5);Ready();vTaskDelay(pdMS_TO_TICKS(10));Command(0x10);
  for(unsigned row=0;row<300;++row){
   std::array<uint8_t,100> line{};
   for(unsigned x=0;x<50;++x){
    const auto packed=pixels[row*50+x];
    line[2*x]=zectrix_epaper::ExpandFour(packed>>4);
    line[2*x+1]=zectrix_epaper::ExpandFour(packed&15);
   }
   Data(line.data(),line.size());
  }
  Command(4);Ready();Register(0x12,0);Ready();Register(2,0);Ready();
  std::memcpy(previous_.data(),pixels,bytes);valid_=true;
 }
private:
 void Ready(){
  const int64_t deadline=esp_timer_get_time()+30000000;
  vTaskDelay(pdMS_TO_TICKS(10));
  while(!gpio_get_level(GPIO_NUM_8)){
   ESP_ERROR_CHECK(esp_timer_get_time()<deadline ? ESP_OK : ESP_ERR_TIMEOUT);
   vTaskDelay(pdMS_TO_TICKS(10));
  }
 }
 void Register(uint8_t command,uint8_t value){Command(command,&value,1);}
 static void Set(int pin,bool high){
  ESP_ERROR_CHECK(gpio_hold_dis(static_cast<gpio_num_t>(pin)));
  gpio_config_t output{};output.mode=GPIO_MODE_OUTPUT;output.pin_bit_mask=1ULL<<pin;
  ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin),high));ESP_ERROR_CHECK(gpio_config(&output));
 }
 NavigationInput keys_{0,39,18};
 std::array<uint8_t,15000> previous_{};
 bool valid_=false;
};
DECLARE_BOARD(HardwareBoard)
