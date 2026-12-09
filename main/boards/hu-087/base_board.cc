#include "voice/audio.hpp"
#include <cstring>
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "hu-087",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 41,
    .scl = 42,
    .reset = -1,
    .address = 60,
    .mirror_x = true,
    .mirror_y = true,
    .action = 18,
    .up = -1,
    .down = -1,
    .back = -1,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.speaker_slot_mask = 2;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    c.microphone_slot_mask = 2;
    return true;
  }

    HardwareBoard() : OledBoard(kConfig) {}
protected:
    void InitializePower() override {
        gpio_config_t pin{};
        pin.pin_bit_mask = 1ULL << 17;
        pin.mode = GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_config(&pin));
        ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(17), 1));
    }
};
DECLARE_BOARD(HardwareBoard)
