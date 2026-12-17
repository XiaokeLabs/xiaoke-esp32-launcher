#include "voice/audio.hpp"
#include <cstring>
// SSD1306 与输入引脚精确对应锁定上游，本目录仅包含 Base 业务。
#include "driver/gpio.h"
#include "ml307_network.hpp"
#include "oled_board.hpp"
#include "sdkconfig.h"

namespace {
const OledBoardConfig kConfig{
    .type = "xmini-c3-4g",
    .width = 128,
    .height = CONFIG_BASE_OLED_HEIGHT,
    .sda = 21,
    .scl = 20,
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
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 21;
    c.scl = 20;
    c.mclk = 10;
    c.bclk = 5;
    c.ws = 7;
    c.dout = 8;
    c.din = 6;
    c.pa = 13;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

  HardwareBoard() : OledBoard(kConfig) {}
  bool StartNetwork() override { return network_.Start(); }
  bool SupportsWifiSetup() const override { return false; }
  bool ConfigureNetwork() override { return network_.Start(); }
  bool NetworkConnected() const override { return network_.Connected(); }
  bool SynchronizeClock() override { return network_.SynchronizeClock(); }
  bool NeedsHttpTransport() const override { return true; }
  esp_transport_item_t *CreateHttpTransport() override {
    return network_.CreateTlsTransport();
  }
  const char *NetworkSetupHint() const override {
    return "Insert SIM / check mobile signal";
  }

protected:
  void InitializePower() override {
    gpio_config_t pa{};
    pa.pin_bit_mask = UINT64_C(1) << 13;
    pa.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&pa));
    ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_13, 0));
  }

private:
  mutable Ml307Network network_{2, 0, 1};
};
DECLARE_BOARD(HardwareBoard)
