#pragma once
// Korvo2 V3 默认 ST7789 屏与六键 ADC 电阻梯；不导入摄像头、音频。
#include "adc_input.hpp"
#include "adc_keys.hpp"
#include "sampled_navigation.hpp"
#include "i2c_bus.hpp"
#include "i2c_registers.hpp"
#include "spi_board.hpp"
#include <optional>
inline SpiBoardConfig KorvoSpiConfig(const char *type) {
  return {
    .type = type,
    .width = 280,
    .height = 240,
    .mosi = 0,
    .sclk = 1,
    .cs = 46,
    .dc = 2,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 60000000,
    .offset_x = 20,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = -1,
    .up = -1,
    .down = -1,
  };
}
class KorvoDisplayBoard : public SpiBoard {
public:
  explicit KorvoDisplayBoard(const char *type, bool has_adc_boot = false)
      : SpiBoard(KorvoSpiConfig(type), esp_lcd_new_panel_st7789), has_adc_boot_(has_adc_boot) {}
  const char *NavigationHint() const override {
    return "VOL scroll / PLAY open / SET back";
  }
  bool ButtonRead(BoardButton b) override {
    Poll();
    return keys_.Read(b);
  }
  bool ButtonPressed(BoardButton b) override {
    Poll();
    return keys_.Pressed(b);
  }
  bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
    Poll();
    input = keys_.TakePrimary();
    return true;
  }

protected:
  void InitializePower() override {
    SetOutput(48, false); // Base 不开启功放。
    auto bus = bus_.Get();
    uint8_t address = 0x20;
    if (i2c_master_probe(bus, address, 100) != ESP_OK) {
      address = 0x38;
      ESP_ERROR_CHECK(i2c_master_probe(bus, address, 100));
    }
    io_.emplace(bus, address);
    io_->Update(1, 0x0f, 0x0f);
    io_->Update(3, 0x0f, 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    io_->Update(1, 7, 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    io_->Update(1, 7, 7);
  }
  void PreparePanelInit() override { io_->Update(1, 8, 0); }
  void InitializeInputs() override {
    ESP_ERROR_CHECK(adc_.EnableCalibration());
  }

private:
  void Poll() {
    const int64_t now = esp_timer_get_time();
    if (now - polled_ < 10000)
      return;
    polled_ = now;
    int mv = 0;
    if (!adc_.ReadMillivolts(mv)) {
      keys_.Reset();
      return;
    }
    const bool boot = has_adc_boot_ && Korvo3AdcBoot(mv);
    keys_.Update(boot ? 4 : Korvo3AdcKeys(mv), now, boot ? 1 : 2);
  }
  BoardI2cBus bus_{17, 18};
  std::optional<I2cRegisters> io_;
  AdcInput adc_{5}; // BOOT 与电阻梯共用 GPIO5，由同一 ADC 读取。
  SampledNavigation keys_;
  const bool has_adc_boot_;
  int64_t polled_ = 0;
};
