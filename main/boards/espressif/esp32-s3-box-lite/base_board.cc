#include "primary_button_input.hpp"
#include "voice/audio.hpp"
#include <cstring>
// 引脚和屏幕参数来自锁定上游 espressif/esp32-s3-box-lite；只保留 Base 显示、输入和电源。
#include "spi_board.hpp"
#include "esp_lcd_ili9341.h"
#include "adc_keys.hpp"
#include "keyboard_navigation.hpp"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "esp-box-lite",
    .width = 320,
    .height = 240,
    .mosi = 6,
    .sclk = 7,
    .cs = 5,
    .dc = 4,
    .reset = 48,
    .backlight = 45,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8156;
    c.sda = 8;
    c.scl = 18;
    c.mclk = 2;
    c.bclk = 17;
    c.ws = 47;
    c.dout = 15;
    c.din = 16;
    c.pa = 46;
    c.address = 16;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7243e;
    c.input_address = 32;
    c.input_slots = 2;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_ili9341) {}
    ~HardwareBoard() override {
        if (calibration_) adc_cali_delete_scheme_curve_fitting(calibration_);
        if (adc_) adc_oneshot_del_unit(adc_);
    }
    const char *NavigationHint() const override { return calibrated_ ? "Previous/next: choose; confirm: open" : SpiBoard::NavigationHint(); }
    const char *PrimaryControlLabel() const override { return "BOOT"; }
    bool ButtonRead(BoardButton b) override {
        PollAdc();
        if (b == BoardButton::Ok && calibrated_) {
            const bool boot = SpiBoard::ButtonRead(b);
            const bool alias = keys_.Read(b);
            return primary_.ReadDebounced(boot, alias);
        }
        return keys_.Read(b) || SpiBoard::ButtonRead(b);
    }
    uint8_t PrimaryButtonSource() const override { return primary_.Source(); }
    bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
        return primary_.TakeCancellation(input);
    }
    bool ButtonPressed(BoardButton b) override {
        PollAdc();
        const bool native = keys_.Pressed(b), backup = SpiBoard::ButtonPressed(b);
        return native || backup;
    }
protected:
    void InitializeInputs() override {
        adc_oneshot_unit_init_cfg_t unit{};
        unit.unit_id = ADC_UNIT_1;
        if (adc_oneshot_new_unit(&unit, &adc_) != ESP_OK) return;
        adc_oneshot_chan_cfg_t channel{};
        channel.atten = ADC_ATTEN_DB_12;
        channel.bitwidth = ADC_BITWIDTH_DEFAULT;
        if (adc_oneshot_config_channel(adc_, ADC_CHANNEL_0, &channel) != ESP_OK) return;
        adc_cali_curve_fitting_config_t calibration{};
        calibration.unit_id = ADC_UNIT_1;
        calibration.chan = ADC_CHANNEL_0;
        calibration.atten = ADC_ATTEN_DB_12;
        calibration.bitwidth = ADC_BITWIDTH_DEFAULT;
        calibrated_ = adc_cali_create_scheme_curve_fitting(&calibration, &calibration_) == ESP_OK;
        if (!calibrated_) ESP_LOGW("box_keys", "ADC calibration unavailable; use GPIO0 navigation");
    }
private:
    void PollAdc() {
        const int64_t now = esp_timer_get_time();
        if (!calibrated_ || now - polled_ < 10000) return;
        polled_ = now;
        int raw = 0, mv = 0;
        if (adc_oneshot_read(adc_, ADC_CHANNEL_0, &raw) != ESP_OK ||
            adc_cali_raw_to_voltage(calibration_, raw, &mv) != ESP_OK) mv = -1;
        if (mv < 0 && keys_.Read(BoardButton::Ok)) {
            // Only a valid release can rearm a held ADC key.
            primary_.CancelKey();
            return;
        }
        const auto key = decoder_.Update(mv, now);
        keys_.Update(key == BoxLiteAdcKeys::Key::Previous, key == BoxLiteAdcKeys::Key::Next,
                     key == BoxLiteAdcKeys::Key::Confirm, false);
    }
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    bool calibrated_ = false;
    KeypadPrimary primary_;
    int64_t polled_ = 0;
    BoxLiteAdcKeys decoder_;
    KeyboardNavigation keys_;
};
DECLARE_BOARD(HardwareBoard)
