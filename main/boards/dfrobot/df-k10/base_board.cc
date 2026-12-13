#include "voice/audio.hpp"
#include <cstring>
// 屏幕及扩展器参数属于 DF-K10；不初始化摄像头、音频或聊天。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "sampled_navigation.hpp"
#include "esp_lcd_ili9341.h"
#include <optional>
namespace {
const SpiBoardConfig kConfig{
    .type = "df-k10",
    .width = 240,
    .height = 320,
    .mosi = 21,
    .sclk = 12,
    .cs = 14,
    .dc = 13,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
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
    c.codec = VoiceAudioConfig::Codec::RawSpeaker;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 3;
    c.bclk = 0;
    c.ws = 38;
    c.dout = 45;
    c.din = 39;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7243e;
    c.input_address = 35;
    c.input_slots = 4;
    c.input_gain = 37.5;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_ili9341) {}
    const char *NavigationHint() const override { return "Next: choose; confirm: open"; }
    const char *PrimaryControlLabel() const override { return "B"; }
    const char *NextControlLabel() const override { return "A"; }
    bool ButtonPressed(BoardButton b) override { Poll(); return keys_.Pressed(b); }
    bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
        Poll();
        input = keys_.TakePrimary();
        return true;
    }
    bool ButtonRead(BoardButton b) override { Poll(); return keys_.Read(b); }
protected:
    void InitializePower() override {
        io_.emplace(bus_.Get(), 0x20);
        // 先预置低电平再使能输出；只改变显示复位/背光，不接管其余输出。
        io_->Outputs(3, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        io_->Set(3, 3);
        io_->Inputs((1U << 2) | (1U << 12));
    }
private:
    void Poll() {
        const int64_t now = esp_timer_get_time();
        if (now - polled_ < 10000) return;
        polled_ = now;
        uint16_t level = 0;
        if (!io_ || !io_->ReadInputs(level)) { keys_.Reset(); return; }
        const uint8_t keys = (!(level & (1U << 2)) ? 2 : 0) | (!(level & (1U << 12)) ? 4 : 0);
        keys_.Update(keys, now);
    }
    BoardI2cBus bus_{47, 48, I2C_NUM_1};
    std::optional<Tca9555> io_; // 唯一持久句柄先于总线销毁，轮询不重复分配。
    SampledNavigation keys_;
    int64_t polled_ = 0;
};
DECLARE_BOARD(HardwareBoard)
