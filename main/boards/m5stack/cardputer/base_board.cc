#include "voice/audio.hpp"
#include <cstring>
// 屏幕与键盘电路来自锁定的小智上游；Base 不链接录音、聊天或升级逻辑。
#include "spi_board.hpp"
#include "keyboard_navigation.hpp"
#include "esp_rom_sys.h"

namespace {
const SpiBoardConfig kConfig{
    .type = "m5stack-cardputer",
    .width = 240,
    .height = 135,
    .mosi = 35,
    .sclk = 36,
    .cs = 37,
    .dc = 34,
    .reset = 33,
    .backlight = 38,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 40,
    .offset_y = 53,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
    .sio_mode = true,
};
}
class CardputerBase final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Cardputer;
    c.raw_bits = 16;
    c.tx_port = 0;
    c.rx_port = 0;
    c.bclk = 41;
    c.ws = 43;
    c.dout = 42;
    c.mic_ws = 43;
    c.din = 46;
    c.raw_mic_gain = 4;
    c.speaker_slot_mask = 3;
    return true;
  }

    CardputerBase() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
    ~CardputerBase() override {  }
    const char *NavigationHint() const override { return ";/.: choose; Enter: open; Delete: return"; }
    bool ButtonRead(BoardButton b) override {
        PollKeyboard();
        const bool physical = SpiBoard::ButtonRead(b);
        const bool key = keyboard_.Read(b);
        if (b == BoardButton::Ok) {
            if (!physical && !key)
                primary_source_ = 0;
            else if (!primary_source_)
                primary_source_ = physical ? 1 : 2;
            return primary_source_ == 1 ? physical : key;
        }
        return physical || key;
    }
    uint8_t PrimaryButtonSource() const override { return primary_source_; }
    bool ButtonPressed(BoardButton b) override {
        PollKeyboard();
        const bool key = keyboard_.Pressed(b), physical = SpiBoard::ButtonPressed(b);
        return key || physical;
    }
    bool ButtonLongPress(BoardButton b, uint32_t ms) override {
        PollKeyboard(); return keyboard_.LongPress(b, ms, esp_timer_get_time()) || SpiBoard::ButtonLongPress(b, ms);
    }
protected:
    void InitializeInputs() override {
        gpio_config_t address{};
        address.mode = GPIO_MODE_OUTPUT;
        for (int pin : address_pins_) address.pin_bit_mask |= 1ULL << pin;
        ESP_ERROR_CHECK(gpio_config(&address));
        gpio_config_t columns{};
        columns.mode = GPIO_MODE_INPUT;
        columns.pull_up_en = GPIO_PULLUP_ENABLE;
        for (int pin : column_pins_) columns.pin_bit_mask |= 1ULL << pin;
        ESP_ERROR_CHECK(gpio_config(&columns));
    }
private:
    uint8_t primary_source_ = 0;
    void PollKeyboard() {
        const int64_t now = esp_timer_get_time();
        if (now - last_poll_ < 10000) return;
        last_poll_ = now;
        uint64_t raw = 0;
        for (int line = 0; line < 8; ++line) {
            for (int bit = 0; bit < 3; ++bit) ESP_ERROR_CHECK(gpio_set_level(static_cast<gpio_num_t>(address_pins_[bit]), (line >> bit) & 1));
            esp_rom_delay_us(5);
            for (int col = 0; col < 7; ++col) {
                if (gpio_get_level(static_cast<gpio_num_t>(column_pins_[col]))) continue;
                const int logical_col = col * 2 + (line < 4 ? 1 : 0);
                const int row = 3 - (line % 4);
                raw |= 1ULL << (row * 14 + logical_col);
            }
        }
        if (raw != raw_keys_) { raw_keys_ = raw; changed_ = now; }
        if (now - changed_ >= 20000) stable_keys_ = raw;
        // Cardputer 的 ; / .、Enter、Del 或左上角反引号。
        keyboard_.Update(stable_keys_ & (1ULL << 39), stable_keys_ & (1ULL << 53),
                         stable_keys_ & (1ULL << 41), stable_keys_ & ((1ULL << 13) | 1), now);
    }
    KeyboardNavigation keyboard_;
    uint64_t stable_keys_ = 0;
    int64_t last_poll_ = 0;
    const int address_pins_[3]{8, 9, 11};
    const int column_pins_[7]{13, 15, 3, 4, 5, 6, 7};
    uint64_t raw_keys_ = 0;
    int64_t changed_ = 0;
};
DECLARE_BOARD(CardputerBase)
