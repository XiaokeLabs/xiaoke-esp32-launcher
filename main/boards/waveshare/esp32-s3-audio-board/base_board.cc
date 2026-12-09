#include "voice/audio.hpp"
#include <cstring>
// JD9853 320x172 是本板默认屏；不引入摄像头、音频与聊天业务。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "esp_lcd_jd9853.h"
namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-audio-board",
    .width = 320,
    .height = 172,
    .mosi = 9,
    .sclk = 4,
    .cs = 3,
    .dc = 7,
    .reset = -1,
    .backlight = 5,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 11;
    c.scl = 10;
    c.mclk = 12;
    c.bclk = 13;
    c.ws = 14;
    c.dout = 16;
    c.din = 15;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_slot = 0;
    c.input_gain = 30;
    c.switches[0] = {11, 10, 32, 3, 1, 1, 0, true};
    return true;
  }

 HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_jd9853) {}
protected:
 void InitializePower() override {
  Tca9555 io(bus_.Get(), 0x20);
  constexpr uint16_t mask = 3 | (1U << 8) | (1U << 5) | (1U << 6);
  io.Outputs(mask, 3 | (1U << 6)); // 功放关闭，摄像头 RESET 低/PD 高。
  vTaskDelay(pdMS_TO_TICKS(10));
  io.Set(3, 0); vTaskDelay(pdMS_TO_TICKS(10));
  io.Set(3, 3);
 }
private:
 BoardI2cBus bus_{11, 10};
};
DECLARE_BOARD(HardwareBoard)
