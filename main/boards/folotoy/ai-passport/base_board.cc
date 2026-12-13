#include "voice/audio.hpp"
#include <cstring>
// 显示与 ADC 电阻键盘来自锁定上游；Base 不初始化聊天、音频或电量业务。
#include "spi_board.hpp"
#include "adc_input.hpp"
#include "sampled_navigation.hpp"
#include "adc_keys.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "ai-passport",
    .width = 240,
    .height = 320,
    .mosi = 9,
    .sclk = 8,
    .cs = 1,
    .dc = 20,
    .reset = -1,
    .backlight = 21,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = -1,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 10;
    c.scl = 7;
    c.mclk = 6;
    c.bclk = 5;
    c.ws = 3;
    c.dout = 2;
    c.din = 4;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
    const char *NavigationHint() const override { return "Up/down: choose; confirm: open"; }
    bool ButtonPressed(BoardButton b) override { Poll(); return keys_.Pressed(b); }
    bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
        Poll();
        input = keys_.TakePrimary();
        return true;
    }
    bool ButtonRead(BoardButton b) override { Poll(); return keys_.Read(b); }
protected:
    void InitializeInputs() override {
        // 本板没有备用数字键；没有真实标定时停止初始化，禁止伪造电压导航。
        ESP_ERROR_CHECK(adc_.EnableCalibration());
    }
private:
    void Poll() {
        const int64_t now = esp_timer_get_time();
        if (now - polled_ < 10000) return;
        polled_ = now;
        int mv = 0;
        if (!adc_.ReadMillivolts(mv)) { keys_.Reset(); return; }
        keys_.Update(PassportAdcKeys(mv), now);
    }
    AdcInput adc_{0}; // 独占一个 unit，三个逻辑键复用同一采样结果。
    SampledNavigation keys_;
    int64_t polled_ = 0;
};
DECLARE_BOARD(HardwareBoard)
