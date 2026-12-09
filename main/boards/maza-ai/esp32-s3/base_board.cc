#include "voice/audio.hpp"
// 精确板级引脚来自锁定小智上游；Base 不链接音频或聊天业务。
#include "epaper_2_9/epaper_2_9_board.hpp"
namespace {
constexpr PackedSpiConfig kConfig{
    "maza-ai-esp32-s3", 296, 128, 13, 14, 46, 17, 18, 40000000, 9};
}
class HardwareBoard final : public Epaper29Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {VoiceAudioConfig::Codec::Es8311, 48, 47, 6, 5, 3, 2, 4, 1, 48, true};
    return true;
  }
  HardwareBoard() : Epaper29Board(kConfig, 12, 1, 21, 8, 0) {}
};
DECLARE_BOARD(HardwareBoard)
