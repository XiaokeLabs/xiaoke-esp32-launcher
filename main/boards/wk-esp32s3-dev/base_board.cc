#include "voice/audio.hpp"
// 锁定上游默认 OLED + 无电机版本；不借用可选 LCD 的引脚。
#include "oled_board.hpp"
namespace {
const OledBoardConfig kConfig{
    .type = "wk-esp32s3-dev",
    .width = 128,
    .height = 32,
    .sda = 8,
    .scl = 9,
    .reset = -1,
    .address = 60,
    .mirror_x = true,
    .mirror_y = true,
    .action = 0,
    .up = 38,
    .down = 39,
    .back = -1,
};
}
class HardwareBoard final : public OledBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 47;
    c.ws = 48;
    c.dout = 21;
    c.mic_bclk = 42;
    c.mic_ws = 40;
    c.din = 41;
    c.speaker_slot_mask = 2;
    c.microphone_slot_mask = 1;
    return true;
  }
    HardwareBoard() : OledBoard(kConfig) {}
};
DECLARE_BOARD(HardwareBoard)
