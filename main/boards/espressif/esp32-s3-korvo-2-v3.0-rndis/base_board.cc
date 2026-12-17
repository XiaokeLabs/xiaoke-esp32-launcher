#include "voice/audio.hpp"
#include <cstring>
// 与 Wi-Fi 版共享全部显示/ADC 六键实现，网络使用原生 USB RNDIS/DHCP。
#include "../esp32-s3-korvo-2-v3.0/korvo_board.hpp"
#include "network_clock.h"
#include "rndis_network.hpp"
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

  HardwareBoard() : KorvoDisplayBoard("esp32s3-korvo2-v3-rndis") {}
  bool StartNetwork() override { return network_.Start(); }
  bool SupportsWifiSetup() const override { return false; }
  bool ConfigureNetwork() override { return network_.Start(); }
  bool NetworkConnected() const override { return network_.Connected(); }
  bool SynchronizeClock() override {
    return NetworkConnected() && network_clock_sync();
  }
  const char *NetworkSetupHint() const override {
    return "Connect USB RNDIS adapter / DHCP";
  }

private:
  RndisNetwork network_;
};
DECLARE_BOARD(HardwareBoard)
