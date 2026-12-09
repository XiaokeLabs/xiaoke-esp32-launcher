#include "voice/audio.hpp"
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "xmini-c3-v3",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 0,
    .scl = 1,
    .reset = -1,
    .address = 60,
    .mirror_x = true,
    .mirror_y = true,
    .action = 9,
    .up = -1,
    .down = -1,
    .back = -1,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 0, 1, 8, 7, 5, 4, 6, 10, 0x30, true};
    return true;
  }
    HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
