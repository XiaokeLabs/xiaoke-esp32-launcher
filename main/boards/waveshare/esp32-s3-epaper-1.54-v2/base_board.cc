#include "voice/audio.hpp"
#include <cstring>
#include "../common/ssd1681_board.hpp"
#include "i2c_bus.hpp"
#include "i2c_registers.hpp"
namespace {
constexpr PackedSpiConfig kConfig{"esp32-s3-epaper-1.54",200,200,13,12,11,10,9,40000000,0};
}
class HardwareBoard final : public Ssd1681Board {
public:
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
    c.rail_pin=42;c.rail_active_high=false;
    return true;
  }

 HardwareBoard():Ssd1681Board(kConfig,8){}
protected:
 void InitializePower() override {
  Set(17,true); // 电池保持先于其它初始化。
  Set(6,false); // EPD 电源低有效。
  Set(42,true);Set(46,false);Set(3,true); // 音频电源/PA/低有效 LED 关闭。
  vTaskDelay(pdMS_TO_TICKS(20));
 }
private:
 static void Set(int pin,bool level){
  gpio_config_t gpio{};gpio.mode=GPIO_MODE_OUTPUT;gpio.pin_bit_mask=1ULL<<pin;
  ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin),level));ESP_ERROR_CHECK(gpio_config(&gpio));
 }
};
DECLARE_BOARD(HardwareBoard)
