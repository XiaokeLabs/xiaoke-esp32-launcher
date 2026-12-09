#include "voice/audio.hpp"
// 精确板级引脚来自锁定小智上游；Base 不链接音频或聊天业务。
#include "epaper_2_9/epaper_2_9_board.hpp"
namespace {
constexpr PackedSpiConfig kConfig{"maza-ai-esp32-s31",
                                  296,
                                  128,
                                  33,
                                  34,
                                  17,
                                  35,
                                  14,
                                  40000000,
                                  1,
                                  false,
                                  SPI3_HOST};
}
class HardwareBoard final : public Epaper29Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 3, 0, 7, 11, 9, 8, 10, 2, 48, true};
    return true;
  }

  HardwareBoard() : Epaper29Board(kConfig, 6, 2, 13, 4, 61) {}
};
DECLARE_BOARD(HardwareBoard)
