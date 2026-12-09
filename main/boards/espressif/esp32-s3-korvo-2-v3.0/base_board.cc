#include "voice/audio.hpp"
#include <cstring>
#include "../korvo-common/korvo_board.hpp"
class HardwareBoard final : public KorvoDisplayBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 17;
    c.scl = 18;
    c.mclk = 16;
    c.bclk = 9;
    c.ws = 45;
    c.dout = 8;
    c.din = 10;
    c.pa = 48;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

  HardwareBoard() : KorvoDisplayBoard("esp32s3-korvo2-v3", true) {}
};
DECLARE_BOARD(HardwareBoard)
