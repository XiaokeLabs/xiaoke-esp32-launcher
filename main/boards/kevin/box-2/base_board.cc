#include "voice/audio.hpp"
#include <cstring>
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "kevin-box-2",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 7,
    .scl = 8,
    .reset = -1,
    .address = 60,
    .mirror_x = false,
    .mirror_y = false,
    .action = 0,
    .up = 1,
    .down = 2,
    .back = -1,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 42;
    c.scl = 41;
    c.mclk = 40;
    c.bclk = 38;
    c.ws = 47;
    c.dout = 48;
    c.din = 39;
    c.pa = 9;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : OledBoard(kConfig) {}
protected:
    void InitializePower() override {
        gpio_config_t pin{};
        pin.pin_bit_mask = 1ULL << 4;
        pin.mode = GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_config(&pin));
        ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(4), 1));
    }
};
DECLARE_BOARD(HardwareBoard)
