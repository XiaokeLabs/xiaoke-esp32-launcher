#include "voice/audio.hpp"
#include <cstring>
// 64×64 HUB75 + 原板 BOOT：复用 Base 小屏界面和单键完整导航。
#include "board.h"
#include "driver/gpio.h"
#include "hub75.h"
#include "navigation_input.hpp"
namespace {
Hub75Config NativeConfig() {
  Hub75Config c{};
  c.panel_width = 64;
  c.panel_height = 64;
  c.layout_cols = 1;
  c.layout_rows = 1;
  c.min_refresh_rate = 240;
  c.scan_wiring = Hub75ScanWiring::STANDARD_TWO_SCAN;
  c.shift_driver = Hub75ShiftDriver::FM6126A;
  c.pins.r1 = 4;
  c.pins.g1 = 5;
  c.pins.b1 = 6;
  c.pins.r2 = 7;
  c.pins.g2 = 15;
  c.pins.b2 = 16;
  c.pins.a = 18;
  c.pins.b = 8;
  c.pins.c = 3;
  c.pins.d = 42;
  c.pins.e = 9;
  c.pins.clk = 41;
  c.pins.lat = 40;
  c.pins.oe = 2;
  c.brightness = 72;
  c.double_buffer = true;
  return c;
}
} // namespace
class HardwareBoard final : public Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 12;
    c.bclk = 43;
    c.ws = 38;
    c.dout = 21;
    c.din = 39;
    c.pa = 11;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

  HardwareBoard() : panel_(NativeConfig()) {}
  void Initialize() override {
    gpio_config_t pa{};
    pa.pin_bit_mask = UINT64_C(1) << 11;
    pa.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&pa));
    ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_11, 0));
    input_.Initialize();
    ESP_ERROR_CHECK(panel_.begin() ? ESP_OK : ESP_FAIL);
    panel_.clear();
    panel_.flip_buffer();
  }
  const char *name() const override { return XIAOKE_BOARD_NAME; }
  const char *type() const override { return "esp32-s3-rgb-matrix"; }
  int DisplayWidth() const override { return 64; }
  int DisplayHeight() const override { return 64; }
  const char *NavigationHint() const override { return input_.Hint(); }
  const char *PrimaryControlLabel() const override { return "BOOT"; }
  bool ButtonRead(BoardButton b) override { return input_.Read(b); }
  bool ButtonPressed(BoardButton b) override { return input_.Pressed(b); }
  bool ButtonLongPress(BoardButton b, uint32_t ms) override {
    return input_.LongPress(b, ms);
  }
  void FlushDisplay(const uint16_t *pixels) override {
    if (!pixels)
      return;
    panel_.draw_pixels(0, 0, 64, 64, reinterpret_cast<const uint8_t *>(pixels),
                       Hub75PixelFormat::RGB565, Hub75ColorOrder::RGB, false);
    panel_.flip_buffer();
  }

private:
  Hub75Driver panel_;
  NavigationInput input_{0};
};
DECLARE_BOARD(HardwareBoard)
