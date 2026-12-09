#include "voice/audio.hpp"
#include <cstring>
// NT26 OLED Base 适配：只保留显示、按键和 Wi-Fi；不引入上游音频/4G聊天任务。
#include "oled_board.hpp"
namespace {
const OledBoardConfig kConfig{
    .type = "bread-compact-nt26", .width = 128, .height = 32,
    .sda = 41, .scl = 42, .reset = -1, .address = 0x3c,
    .mirror_x = true, .mirror_y = true, .action = 0, .up = 40, .down = 39,
    .back = -1, .primary_alias = 47,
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
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    return true;
  }
 HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
