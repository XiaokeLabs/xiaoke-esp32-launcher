#include "board_config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "primary_button_input.hpp"
#include "spi_board.hpp"
#include "voice/audio.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = BOARD_TYPE_STR,
    .width = BOARD_LCD_WIDTH,
    .height = BOARD_LCD_HEIGHT,
    .mosi = BOARD_DISPLAY_MOSI_GPIO,
    .sclk = BOARD_DISPLAY_CLK_GPIO,
    .cs = BOARD_DISPLAY_CS_GPIO,
    .dc = BOARD_DISPLAY_DC_GPIO,
    .reset = BOARD_DISPLAY_RST_GPIO,
    .backlight = BOARD_DISPLAY_BL_GPIO,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 0,
    .offset_y = 80,  // MY maps the visible 240 rows to addresses 80–319.
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = BOARD_BTN_OK_GPIO,
    .up = BOARD_BTN_UP_GPIO,
    .down = BOARD_BTN_DOWN_GPIO,
    .primary_alias = BOARD_BTN_PRIMARY_ALIAS_GPIO,
};
}

class BreadS3St7789Square final : public SpiBoard {
public:
  BreadS3St7789Square() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}

  bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
    portENTER_CRITICAL(&input_lock_);
    input = boot_.Take();
    input.startup_blocked = !boot_armed_;
    portEXIT_CRITICAL(&input_lock_);
    return true;
  }

  bool TakeDirectionButtonInput(PrimaryButtonInput &up, PrimaryButtonInput &down) override {
    portENTER_CRITICAL(&input_lock_);
    up = up_.Take();
    down = down_.Take();
    portEXIT_CRITICAL(&input_lock_);
    return true;
  }

  bool VoiceAudioProfile(VoiceAudioConfig &config) const override {
    config = {};
    config.codec = VoiceAudioConfig::Codec::I2sDuplex;
    config.bclk = BOARD_AUDIO_BCLK_GPIO;
    config.ws = BOARD_AUDIO_WS_GPIO;
    config.dout = BOARD_AUDIO_DOUT_GPIO;
    config.din = BOARD_AUDIO_DIN_GPIO;
    return true;
  }

protected:
  void InitializeInputs() override {
    if (input_timer_)
      return;
    esp_timer_create_args_t args{};
    args.callback = [](void *context) {
      static_cast<BreadS3St7789Square *>(context)->SampleButtons();
    };
    args.arg = this;
    args.name = "square-keys";
    ESP_ERROR_CHECK(esp_timer_create(&args, &input_timer_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(input_timer_, 2000));
  }

private:
  void SampleButtons() {
    const auto down = [](int pin) {
      return gpio_get_level(static_cast<gpio_num_t>(pin)) == 0;
    };
    const bool main_boot = down(BOARD_BTN_OK_GPIO);
    const bool alias_boot = down(BOARD_BTN_PRIMARY_ALIAS_GPIO);
    const bool up = down(BOARD_BTN_UP_GPIO);
    const bool next = down(BOARD_BTN_DOWN_GPIO);
    const auto now = esp_timer_get_time();
    portENTER_CRITICAL(&input_lock_);
    // An app can reboot into Core before the user releases its exit key.
    // Arm both BOOT inputs only after they have been released together.
    if (!boot_armed_) {
      if (main_boot || alias_boot)
        boot_released_at_ = -1;
      else if (boot_released_at_ < 0)
        boot_released_at_ = now;
      else
        boot_armed_ = now - boot_released_at_ >= PrimaryButtonSampler::kDebounceUs;
    }
    if (boot_armed_ && !boot_source_ && (main_boot || alias_boot))
      boot_source_ = main_boot ? 1 : 2;
    if (boot_armed_) {
      boot_.Sample(boot_source_ == 2 ? alias_boot : main_boot, now, boot_source_);
      // An overlapping second BOOT key must wait for both keys to be released.
      if (!main_boot && !alias_boot && !boot_.Down())
        boot_source_ = 0;
    }
    up_.Sample(up, now);
    down_.Sample(next, now);
    portEXIT_CRITICAL(&input_lock_);
  }

  portMUX_TYPE input_lock_ = portMUX_INITIALIZER_UNLOCKED;
  PrimaryButtonSampler boot_, up_, down_;
  esp_timer_handle_t input_timer_ = nullptr;
  int64_t boot_released_at_ = -1;
  uint8_t boot_source_ = 0;
  bool boot_armed_ = false;
};
DECLARE_BOARD(BreadS3St7789Square)
