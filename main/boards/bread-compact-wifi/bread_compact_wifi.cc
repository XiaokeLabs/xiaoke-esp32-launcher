#include "voice/audio.hpp"
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "bread-compact-wifi",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 41,
    .scl = 42,
    .reset = -1,
    .address = 60,
    .mirror_x = true,
    .mirror_y = true,
    .action = 0,
    .up = 40,
    .down = 39,
    .back = -1,
    .primary_alias = 47,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15; c.ws = 16; c.dout = 7;
    c.mic_bclk = 5; c.mic_ws = 4; c.din = 6;
    return true;
  }
    HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
