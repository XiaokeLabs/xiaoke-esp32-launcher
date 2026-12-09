#include "voice/audio.hpp"
#include <cstring>
// 微雪反射式 RLCD：原生单色布局，不带音频/聊天/电池 ADC 业务。
#include "packed_spi_board.hpp"
#include "init.hpp"
#include "pixels.hpp"
namespace {
constexpr PackedSpiConfig kConfig{"esp32-s3-rlcd-4.2",400,300,12,11,40,5,41,40000000,0};
}
class HardwareBoard final : public PackedSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 13;
    c.scl = 14;
    c.mclk = 16;
    c.bclk = 9;
    c.ws = 45;
    c.dout = 8;
    c.din = 10;
    c.pa = 46;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard():PackedSpiBoard(kConfig){}
protected:
 void InitializePower() override {
  gpio_config_t output{};output.pin_bit_mask=1ULL<<46;output.mode=GPIO_MODE_OUTPUT;
  ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_46,0));ESP_ERROR_CHECK(gpio_config(&output)); // PA 关闭。
 }
 void InitializePanel() override {
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));
  Reset(false);vTaskDelay(pdMS_TO_TICKS(20));
  Reset(true);vTaskDelay(pdMS_TO_TICKS(50));
  for(const auto &entry:rlcd42::kInit){
   Command(entry.command,entry.data,entry.size);
   if(entry.delay_ms)vTaskDelay(pdMS_TO_TICKS(entry.delay_ms));
  }
 }
 void PackFrame(uint8_t *destination,const uint16_t *pixels) override {PackRlcd42(destination,pixels);}
 void WriteFrame(const uint8_t *pixels,size_t bytes) override {
  const uint8_t columns[]={0x12,0x2a},pages[]={0,0xc7};
  Command(0x2a,columns,sizeof(columns));Command(0x2b,pages,sizeof(pages));
  Command(0x2c);Data(pixels,bytes);
 }
};
DECLARE_BOARD(HardwareBoard)
