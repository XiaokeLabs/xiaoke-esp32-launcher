#include "primary_button_input.hpp"
#include "voice/audio.hpp"
#include <cstring>
#include "i2c_registry.hpp"
// 屏幕与键盘电路来自锁定的小智上游；Base 不链接录音、聊天或升级逻辑。
#include "spi_board.hpp"
#include "keyboard_navigation.hpp"
#include "esp_rom_sys.h"
#include "i2c_registers.hpp"
#include "wifi_keyboard.hpp"
#include <array>
#include <optional>
namespace {
const SpiBoardConfig kConfig{
    .type = "m5stack-cardputer-adv",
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
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.use_mclk = false;
    c.sda = 8;
    c.scl = 9;
    c.mclk = -1;
    c.bclk = 41;
    c.ws = 43;
    c.dout = 42;
    c.din = 46;
    c.pa = -1;
    c.start_disabled=true;
    return true;
  }

    CardputerBase() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
    ~CardputerBase() override { device_.reset(); if (bus_) base_i2c::Delete(bus_); }
    const char *NavigationHint() const override { return ";/.: choose; Enter: open; Delete: return"; }
    void CaptureKeys(bool enable) {
        // Publish held keys before the UI discards input at the page boundary.
        capture_ = false;
        PollKeyboard(true);
        first_key_ = key_count_ = 0;
        capture_ = enable;
    }
    char TakeKey() {
        PollKeyboard();
        if (!key_count_) return 0;
        const char key = input_[first_key_];
        first_key_ = (first_key_ + 1) % input_.size();
        --key_count_;
        return key;
    }
    bool ButtonRead(BoardButton b) override {
        PollKeyboard();
        const bool physical = SpiBoard::ButtonRead(b);
        const bool key = keyboard_.Read(b);
        if (b == BoardButton::Ok) return primary_.ReadDebounced(physical, key);
        return physical || key;
    }
    uint8_t PrimaryButtonSource() const override { return primary_.Source(); }
    bool TakePrimaryButtonInput(PrimaryButtonInput &input) override {
        return primary_.TakeCancellation(input);
    }
    bool TakeNavigationCancellation(BoardButton b) override {
        const auto bit = 1u << static_cast<unsigned>(b);
        const bool lost = cancelled_ & bit;
        cancelled_ &= ~bit;
        return lost;
    }
    bool ButtonPressed(BoardButton b) override {
        PollKeyboard();
        const bool key = keyboard_.Pressed(b), physical = SpiBoard::ButtonPressed(b);
        return key || physical;
    }
protected:
    void InitializeInputs() override { PollKeyboard(true); }
private:
    KeypadPrimary primary_;
    bool capture_ = false, caps_ = false;
    std::array<char, 16> input_{};
    size_t first_key_ = 0, key_count_ = 0;
    uint8_t cancelled_ = 0;
    bool ready_ = false;

    void CancelKeys() {
        if (primary_.Source() == PrimaryButtonSources::Alias) primary_.CancelKey();
        for (auto key : {BoardButton::Up, BoardButton::Down, BoardButton::Back})
            if (keyboard_.Read(key)) cancelled_ |= 1u << static_cast<unsigned>(key);
        keyboard_ = {};
        stable_keys_ = 0;
        first_key_ = key_count_ = 0;
    }

    bool DrainKeyboard() {
        // Never replay a partial FIFO after overflow or a bus error.
        for (int i = 0; i < 10; ++i) {
            uint8_t event;
            if (!device_->TryRead(0x04, event)) return false;
            if (!event) break;
        }
        return device_->TryWrite(0x02, 0x1f);
    }

    bool StartKeyboard() {
        if (!bus_) {
            i2c_master_bus_config_t bus{};
            bus.i2c_port = I2C_NUM_0;
            bus.sda_io_num = GPIO_NUM_8; bus.scl_io_num = GPIO_NUM_9;
            bus.clk_source = I2C_CLK_SRC_DEFAULT;
            bus.glitch_ignore_cnt = 7;
            bus.flags.enable_internal_pullup = true;
            i2c_master_bus_handle_t handle = nullptr;
            if (base_i2c::Create(&bus, &handle) != ESP_OK) return false;
            bus_ = handle;
        }
        if (!device_) {
            esp_err_t err;
            device_.emplace(bus_, 0x34, &err);
            if (err != ESP_OK) {
                device_.reset();
                return false;
            }
        }
        return device_->TryWrite(0x1d, 0x7f) && device_->TryWrite(0x1e, 0xff) &&
               device_->TryWrite(0x1f, 0) && device_->TryWrite(0x01, 0x31) && DrainKeyboard();
    }

    void PollKeyboard(bool force = false) {
        if ((!force || !ready_) && esp_timer_get_time() < next_poll_) return;
        ready_ = ready_ ? ReadKeyboard() : StartKeyboard();
        if (!ready_) CancelKeys();
        // Back off after timeouts without delaying GPIO BOOT or resetting the shared audio bus.
        next_poll_ = esp_timer_get_time() + (ready_ ? 10000 : 250000);
    }

    bool ReadKeyboard() {
        uint8_t status;
        if (!device_->TryRead(0x02, status)) return false;
        if (status & 0x08) {
            CancelKeys();
            return DrainKeyboard();
        }
        bool caps = caps_;
        for (int i = 0; i < 10; ++i) {
            uint8_t event;
            if (!device_->TryRead(0x04, event)) return false;
            const uint8_t code = event & 0x7f;
            if (!code) break;
            const int index = cardputer_setup::LogicalKey(code);
            if (index < 0) continue;
            const uint64_t mask = 1ULL << index;
            if (!(event & 0x80)) {
                stable_keys_ &= ~mask;
                continue;
            }
            if (stable_keys_ & mask) continue;
            stable_keys_ |= mask;
            const char key = cardputer_setup::Character(index, stable_keys_, caps);
            if (capture_ && key && key_count_ < input_.size()) {
                input_[(first_key_ + key_count_) % input_.size()] = key;
                ++key_count_;
            }
        }
        if (!device_->TryWrite(0x02, 0x1f)) return false;
        caps_ = caps;
        // Cardputer 的 ; / .、Enter、Del 或左上角反引号。
        const uint64_t navigation = capture_ ? 0 : stable_keys_;
        keyboard_.Update(navigation & (1ULL << 39), navigation & (1ULL << 53),
                         navigation & (1ULL << 41), navigation & ((1ULL << 13) | 1));
        return true;
    }
    KeyboardNavigation keyboard_;
    uint64_t stable_keys_ = 0;
    int64_t next_poll_ = 0;
    i2c_master_bus_handle_t bus_ = nullptr;
    std::optional<I2cRegisters> device_;
};
DECLARE_BOARD(CardputerBase)

void cardputer_setup::CaptureKeys(bool enable) {
    static_cast<CardputerBase &>(Board::GetInstance()).CaptureKeys(enable);
}
char cardputer_setup::TakeKey() {
    return static_cast<CardputerBase &>(Board::GetInstance()).TakeKey();
}
