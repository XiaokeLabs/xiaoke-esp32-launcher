#include "voice/audio.hpp"
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "eda-robot-pro",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 12,
    .scl = 13,
    .reset = -1,
    .address = 60,
    .mirror_x = false,
    .mirror_y = false,
    .action = 0,
    .up = -1,
    .down = 14,
    .back = -1,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 39;
    c.ws = 38;
    c.dout = 40;
    c.mic_bclk = 16;
    c.mic_ws = 17;
    c.din = 18;
    return true;
  }
    HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
