#include "board_config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "primary_button_input.hpp"
#include "spi_board.hpp"
#include "st7735_panel.hpp"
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
    .backlight = -1, // This board reveals the panel after its first complete frame.
    .spi_mode = 0,
    .clock_hz = xiaoke_st7735::kClockHz,
    .offset_x = xiaoke_st7735::kOffsetX,
    .offset_y = xiaoke_st7735::kOffsetY,
    .mirror_x = xiaoke_st7735::kMirrorX,
    .mirror_y = xiaoke_st7735::kMirrorY,
    .swap_xy = xiaoke_st7735::kSwapXY,
    .invert = xiaoke_st7735::kInvert,
    .bgr = xiaoke_st7735::kBgr,
    .backlight_active_low = false,
    .action = BOARD_BTN_BACK_GPIO,
    .up = BOARD_BTN_UP_GPIO,
    .down = BOARD_BTN_DOWN_GPIO,
};

#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
esp_lcd_panel_io_handle_t lab_panel_io = nullptr;
esp_err_t create_panel(esp_lcd_panel_io_handle_t io,
                       const esp_lcd_panel_dev_config_t *config,
                       esp_lcd_panel_handle_t *panel) {
  const auto result = xiaoke_st7735::CreatePanel(io, config, panel);
  if (result == ESP_OK)
    lab_panel_io = io;
  return result;
}
#else
constexpr auto create_panel = xiaoke_st7735::CreatePanel;
#endif
}

class BreadSt7735 final : public SpiBoard {
public:
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
  bool LabSetPanelScanTiming(bool faster) override {
    static const uint8_t original_scan[] = {0x05, 0x3a, 0x3a};
    return lab_panel_io && esp_lcd_panel_io_tx_param(
        lab_panel_io, 0xb1, faster ? xiaoke_st7735::kNormalScan : original_scan,
        sizeof(original_scan)) == ESP_OK;
  }
  bool LabPulseDirectionKey(int key, int hold_ms) override {
    const auto pin = static_cast<gpio_num_t>(key == 0 ? BOARD_BTN_UP_GPIO : BOARD_BTN_DOWN_GPIO);
    if (test_direction_pin_ != GPIO_NUM_NC || !gpio_get_level(pin) ||
        gpio_set_level(pin, 0) != ESP_OK || gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT_OD) != ESP_OK)
      return false;
    test_direction_pin_ = pin;
    test_direction_release_ = esp_timer_get_time() + hold_ms * 1000;
    return true;
  }
  void LabPollInput() override {
    if (test_direction_pin_ != GPIO_NUM_NC && esp_timer_get_time() >= test_direction_release_ &&
        gpio_set_direction(test_direction_pin_, GPIO_MODE_INPUT) == ESP_OK)
      test_direction_pin_ = GPIO_NUM_NC;
  }
#endif
  BreadSt7735() : SpiBoard(kConfig, create_panel) {}
  bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
    portENTER_CRITICAL(&primary_lock_);
    input = primary_input_.Take();
    portEXIT_CRITICAL(&primary_lock_);
    return true;
  }
  void FlushDisplayRows(const uint16_t *pixels, int y, int rows) override {
    SpiBoard::FlushDisplayRows(pixels, y, rows);
    if (initial_frame_rows_ < 0)
      return;
    if (y == 0)
      initial_frame_rows_ = 0;
    if (y != initial_frame_rows_)
      return;
    initial_frame_rows_ += rows;
    if (initial_frame_rows_ == BOARD_LCD_HEIGHT) {
      // DMA completion updates GRAM before the panel has scanned it out.
      vTaskDelay(pdMS_TO_TICKS(50));
      SetOutput(BOARD_DISPLAY_BL_GPIO, true);
      initial_frame_rows_ = -1;
    }
  }
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    return true;
  }

protected:
  void InitializeInputs() override {
    if (primary_timer_)
      return;
    esp_timer_create_args_t args{};
    args.callback = [](void *context) {
      auto &board = *static_cast<BreadSt7735 *>(context);
      const bool down = gpio_get_level(static_cast<gpio_num_t>(BOARD_BTN_BACK_GPIO)) == 0;
      portENTER_CRITICAL(&board.primary_lock_);
      board.primary_input_.Sample(down, esp_timer_get_time());
      portEXIT_CRITICAL(&board.primary_lock_);
    };
    args.arg = this;
    args.name = "boot-key";
    ESP_ERROR_CHECK(esp_timer_create(&args, &primary_timer_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(primary_timer_, 2000));
  }
  void InitializePower() override {
    initial_frame_rows_ = 0;
    SetOutput(BOARD_DISPLAY_BL_GPIO, false);
  }

private:
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
  gpio_num_t test_direction_pin_ = GPIO_NUM_NC;
  int64_t test_direction_release_ = 0;
#endif
  portMUX_TYPE primary_lock_ = portMUX_INITIALIZER_UNLOCKED;
  PrimaryButtonSampler primary_input_;
  esp_timer_handle_t primary_timer_ = nullptr;
  int initial_frame_rows_ = 0;
};
DECLARE_BOARD(BreadSt7735)
