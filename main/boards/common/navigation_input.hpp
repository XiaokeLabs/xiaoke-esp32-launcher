#pragma once

#include "debounced_navigation.hpp"
#include "primary_button_input.hpp"
#include "driver/gpio.h"
#include "esp_timer.h"

// Report physical key levels and press edges. The UI interprets gestures.
class NavigationInput {
public:
    NavigationInput(int action, int up = -1, int down = -1, bool active_high = false, int back = -1,
                    bool direct_confirm = false, int primary_alias = -1)
        : pins_{action, up, down, back}, primary_alias_(primary_alias),
          active_high_(active_high), direct_confirm_(direct_confirm) {}
    void Initialize() {
        for (int pin : pins_) Configure(pin);
        Configure(primary_alias_);
    }
    uint8_t PrimarySource() const { return primary_.Source(); }
    bool Read(BoardButton button) {
        Poll();
        return keys_.Read(button);
    }
    bool Pressed(BoardButton button) {
        Poll();
        return keys_.Pressed(button);
    }
    const char *Hint() const {
        if (direct_confirm_) return "Previous/next: choose; confirm: open";
        if (pins_[1] < 0 && pins_[2] < 0) return "Click: next; double-click: open";
        if (pins_[1] < 0) return "Next: choose; confirm: open";
        if (pins_[2] < 0) return "Previous: choose; confirm: open";
        return "Up/down: choose; confirm: open";
    }
private:
    void Configure(int pin) {
        if (pin < 0) return;
        ESP_ERROR_CHECK(GPIO_IS_VALID_GPIO(pin) ? ESP_OK : ESP_ERR_INVALID_ARG);
        gpio_config_t cfg{};
        cfg.pin_bit_mask = 1ULL << pin;
        cfg.mode = GPIO_MODE_INPUT;
        cfg.pull_up_en = active_high_ ? GPIO_PULLUP_DISABLE : GPIO_PULLUP_ENABLE;
        cfg.pull_down_en = active_high_ ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
        ESP_ERROR_CHECK(gpio_config(&cfg));
    }
    bool Level(int pin) const {
        return pin >= 0 &&
            gpio_get_level(static_cast<gpio_num_t>(pin)) == (active_high_ ? 1 : 0);
    }
    void Poll() {
        const bool action = Level(pins_[0]);
        const bool alias = Level(primary_alias_);
        const bool primary = primary_alias_ >= 0 ? primary_.Select(action, alias) : action;
        const uint8_t pressed = (Level(pins_[1]) ? 1 : 0) | (Level(pins_[2]) ? 2 : 0) |
                                (primary ? 4 : 0) | (Level(pins_[3]) ? 8 : 0);
        keys_.Update(pressed, esp_timer_get_time(), 10000);
        if (primary_alias_ >= 0) primary_.FinishSample(action, alias, keys_.Read(BoardButton::Ok));
    }
    int pins_[4];
    int primary_alias_;
    bool active_high_;
    bool direct_confirm_;
    DebouncedNavigation keys_;
    PrimaryButtonSources primary_;
};
