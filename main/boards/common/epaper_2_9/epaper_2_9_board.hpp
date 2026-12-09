#pragma once
// 128x296 面板的共用波形/帧缓存；引脚、SPI host 和电源属于各板目录。
#include "esp_timer.h"
#include "packed_spi_board.hpp"
#include "pixels.hpp"
#include "waveform.hpp"
#include <array>
class Epaper29Board : public PackedSpiBoard {
public:
 bool AllowsTextAnimation() const override { return false; }
  Epaper29Board(const PackedSpiConfig &config, int power, int pa, int busy,
                int up, int down)
      : PackedSpiBoard(config), keys_(config.action, up, down), power_(power),
        pa_(pa), busy_(busy) {}
  const char *NavigationHint() const override {
    return "VOL+ prev / VOL- next / BOOT open";
  }
  bool ButtonRead(BoardButton b) override { return keys_.Read(b); }
  bool ButtonPressed(BoardButton b) override { return keys_.Pressed(b); }
  bool ButtonLongPress(BoardButton b, uint32_t ms) override {
    return keys_.LongPress(b, ms);
  }

protected:
  void InitializePower() override {
    Set(power_, true); // 电源保持先于按键/显示初始化。
    Set(pa_, false);   // 关闭 Base 不使用的音频 PA。
    keys_.Initialize();
  }
  void InitializePanel() override {
    gpio_config_t pin{};
    pin.mode = GPIO_MODE_INPUT;
    pin.pin_bit_mask = 1ULL << busy_;
    ESP_ERROR_CHECK(gpio_config(&pin));
    FullMode();
  }
  void PackFrame(uint8_t *out, const uint16_t *source) override {
    PackMazaEpaper(out, source);
  }
  void WriteFrame(const uint8_t *pixels, size_t bytes) override {
    ESP_ERROR_CHECK(bytes == previous_.size() ? ESP_OK : ESP_ERR_INVALID_SIZE);
    if (valid_ && std::memcmp(previous_.data(), pixels, bytes) == 0)
      return;
    if (!valid_ || updates_ >= 12) {
      FullMode();
      Cursor();
      Command(0x24);
      Data(pixels, bytes);
      Trigger(0xc4);
      FullMode();
      Command(0x32, maza_epaper::kPartial, 30);
      Trigger(0xc0);
      Register(0x3c, 0x80);
      updates_ = 0;
    } else {
      Cursor();
      Command(0x24);
      Data(pixels, bytes);
      Trigger(0x04);
      ++updates_;
    }
    std::memcpy(previous_.data(), pixels, bytes);
    valid_ = true;
  }

private:
  void Ready() {
    const int64_t deadline = esp_timer_get_time() + 10000000;
    vTaskDelay(pdMS_TO_TICKS(10));
    while (gpio_get_level(static_cast<gpio_num_t>(busy_))) {
      ESP_ERROR_CHECK(esp_timer_get_time() < deadline ? ESP_OK
                                                      : ESP_ERR_TIMEOUT);
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  void FullMode() {
    Reset(false);
    vTaskDelay(pdMS_TO_TICKS(10));
    Reset(true);
    vTaskDelay(pdMS_TO_TICKS(10));
    const uint8_t driver[] = {0x27, 1, 0}, soft[] = {0xd7, 0xd6, 0x9d},
                  x[] = {0, 15}, y[] = {0, 0, 0x27, 1};
    Command(0x01, driver, 3);
    Command(0x0c, soft, 3);
    Register(0x2c, 0x9a);
    Register(0x3a, 0x1a);
    Register(0x3b, 8);
    Register(0x11, 3);
    Register(0x3c, 0x33);
    Command(0x44, x, 2);
    Command(0x45, y, 4);
    Cursor();
    Ready();
    Command(0x32, maza_epaper::kFull, 30);
  }
  void Cursor() {
    Register(0x4e, 0);
    const uint8_t y[] = {0, 0};
    Command(0x4f, y, 2);
  }
  void Register(uint8_t command, uint8_t value) { Command(command, &value, 1); }
  void Trigger(uint8_t mode) {
    Register(0x22, mode);
    Command(0x20);
    Ready();
  }
  static void Set(int pin, bool high) {
    gpio_config_t output{};
    output.mode = GPIO_MODE_OUTPUT;
    output.pin_bit_mask = 1ULL << pin;
    ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(pin), high));
    ESP_ERROR_CHECK(gpio_config(&output));
  }
  NavigationInput keys_;
  int power_, pa_, busy_;
  unsigned updates_ = 0;
  bool valid_ = false;
  std::array<uint8_t, 4736> previous_{};
};
