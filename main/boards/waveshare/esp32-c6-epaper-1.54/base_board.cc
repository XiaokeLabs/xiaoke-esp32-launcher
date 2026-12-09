#include "voice/audio.hpp"
#include <cstring>
#include "../common/ssd1681_board.hpp"
#include "i2c_bus.hpp"
#include "i2c_registers.hpp"
namespace {
constexpr PackedSpiConfig kConfig{"esp32-c6-epaper-1.54",200,200,5,6,7,15,11,40000000,9};
}
class HardwareBoard final : public Ssd1681Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 18;
    c.scl = 8;
    c.mclk = 19;
    c.bclk = 21;
    c.ws = 22;
    c.dout = 23;
    c.din = 20;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    c.switches[0] = {18, 8, 32, 1, 2, 2, 0, false};
    c.switches[1] = {18, 8, 32, 1, 8, 8, 0, true};
    return true;
  }

 HardwareBoard():Ssd1681Board(kConfig,10){}
protected:
 void InitializePower() override {
  Set(3,true); // SD CS 不选中。
  I2cRegisters io(bus_.Get(),0x20);
  io.Update(1,0x3b,0x21); // EPD/VBAT 开；音频、PA、LED 关。
  io.Update(3,0x3b,0);
  vTaskDelay(pdMS_TO_TICKS(20));
 }
private:
 static void Set(int pin,bool level){
  gpio_config_t gpio{};gpio.mode=GPIO_MODE_OUTPUT;gpio.pin_bit_mask=1ULL<<pin;
  ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin),level));ESP_ERROR_CHECK(gpio_config(&gpio));
 }
 BoardI2cBus bus_{18,8};
};
DECLARE_BOARD(HardwareBoard)
