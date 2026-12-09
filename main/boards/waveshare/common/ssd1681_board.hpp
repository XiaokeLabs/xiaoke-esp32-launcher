#pragma once
#include "packed_spi_board.hpp"
#include "epaper154_waveform.hpp"
#include "esp_timer.h"
#include <array>
// 原厂 200x200 SSD1681：保留波形与自顶向下缓存顺序，定期全刷清残影。
class Ssd1681Board : public PackedSpiBoard {
public:
 bool AllowsTextAnimation() const override { return false; }
 Ssd1681Board(const PackedSpiConfig &config,int busy):PackedSpiBoard(config),busy_(busy){}
protected:
 void InitializePanel() override {
  gpio_config_t pin{};pin.mode=GPIO_MODE_INPUT;pin.pin_bit_mask=1ULL<<busy_;
  ESP_ERROR_CHECK(gpio_config(&pin));
  FullMode();
 }
 void PackFrame(uint8_t *destination,const uint16_t *source) override {
  for(size_t byte=0;byte<5000;++byte){
   uint8_t value=0;
   for(unsigned bit=0;bit<8;++bit)if(source[byte*8+bit]>=0x8000)value|=0x80>>bit;
   destination[byte]=value;
  }
 }
 void WriteFrame(const uint8_t *pixels,size_t bytes) override {
  ESP_ERROR_CHECK(bytes==previous_.size() ? ESP_OK : ESP_ERR_INVALID_SIZE);
  if(valid_ && std::memcmp(previous_.data(),pixels,bytes)==0)return;
  if(!valid_ || updates_>=12){
   if(valid_)FullMode();
   Cursor();Command(0x24);Data(pixels,bytes);
   Cursor();Command(0x26);Data(pixels,bytes);
   Trigger(0xc7);PartialMode();updates_=0;
  }else{
   Cursor();Command(0x24);Data(pixels,bytes);Trigger(0xcf);++updates_;
  }
  std::memcpy(previous_.data(),pixels,bytes);valid_=true;
 }
private:
 void Ready(){
  const int64_t deadline=esp_timer_get_time()+10000000;
  vTaskDelay(pdMS_TO_TICKS(10));
  while(gpio_get_level(static_cast<gpio_num_t>(busy_))){
   ESP_ERROR_CHECK(esp_timer_get_time()<deadline ? ESP_OK : ESP_ERR_TIMEOUT);
   vTaskDelay(pdMS_TO_TICKS(10));
  }
 }
 void ResetPanel(){
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));Reset(false);vTaskDelay(pdMS_TO_TICKS(20));
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));Ready();
 }
 void Register(uint8_t address,uint8_t value){Command(address,&value,1);}
 void Waveform(const uint8_t *lut){
  Command(0x32,lut,153);Ready();Register(0x3f,lut[153]);Register(0x03,lut[154]);
  Command(0x04,lut+155,3);Register(0x2c,lut[158]);
 }
 void Cursor(){const uint8_t y[]={199,0};Register(0x4e,0);Command(0x4f,y,sizeof(y));}
 void Trigger(uint8_t mode){Register(0x22,mode);Command(0x20);Ready();}
 void FullMode(){
  ResetPanel();Command(0x12);Ready();
  const uint8_t control[]={199,0,1},x[]={0,24},y[]={199,0,0,0};
  Command(0x01,control,sizeof(control));Register(0x11,1);
  Command(0x44,x,sizeof(x));Command(0x45,y,sizeof(y));
  Register(0x3c,1);Register(0x18,0x80);Trigger(0xb1);Cursor();Ready();Waveform(epaper154::kFull);
 }
 void PartialMode(){
  ResetPanel();Waveform(epaper154::kPartial);
  const uint8_t registers[]={0,0,0,0,0,0x40,0,0,0,0};
  Command(0x37,registers,sizeof(registers));Register(0x3c,0x80);Trigger(0xc0);
 }
 int busy_;
 unsigned updates_=0;
 bool valid_=false;
 std::array<uint8_t,5000> previous_{};
};
