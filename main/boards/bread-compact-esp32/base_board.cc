#include "voice/audio.hpp"
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "bread-compact-esp32",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 4,
    .scl = 15,
    .reset = -1,
    .address = 60,
    .mirror_x = true,
    .mirror_y = true,
    .action = 19,
    .up = -1,
    .down = 5,
    .back = 0,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 14;
    c.ws = 27;
    c.dout = 33;
    c.mic_bclk = 26;
    c.mic_ws = 25;
    c.din = 32;
    return true;
  }
    HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
