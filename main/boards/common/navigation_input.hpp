#pragma once

#include "board.h"
#include "driver/gpio.h"
#include "esp_timer.h"

// Base 内部的物理按键适配，不向独立 App 暴露接口。三键/单键板使用
// 同一套手势：单键时单击下一项、双击确认；主操作键长按说话，独立返回键用于返回。
// Back 只在长按已经成立时呈现按下态，短击释放不会同时触发公共 UI 的 back()。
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
    uint8_t PrimarySource() const { return primary_source_; }
    bool Read(BoardButton b) {
      Poll();
      switch (b) {
      case BoardButton::Up:
        return buttons_[1].stable;
      case BoardButton::Down:
        return buttons_[2].stable;
      case BoardButton::Ok:
        return buttons_[0].stable;
      case BoardButton::Back:
        return buttons_[3].stable || (buttons_[0].stable && held_);
      default:
        return false;
      }
    }
    bool Pressed(BoardButton b) {
      Poll();
      bool *event = b == BoardButton::Up     ? &up_
                    : b == BoardButton::Down ? &down_
                    : b == BoardButton::Ok   ? &ok_
                    : b == BoardButton::Back ? &back_
                                             : nullptr;
      if (!event)
        return false;
      // 公共菜单使用 Back 的按住/松开语义；早已松开的 Back 边沿不能在
      // 之后进入配网页时残留成一次取消。
      const bool value =
          *event && (b != BoardButton::Back || buttons_[3].stable);
      *event = false;
      return value;
    }
    bool LongPress(BoardButton b, uint32_t ms) {
        Poll();
        return b == BoardButton::Back &&
            ((buttons_[0].stable && esp_timer_get_time() - pressed_us_ >= int64_t(ms) * 1000) ||
             (buttons_[3].stable && esp_timer_get_time() - back_pressed_us_ >= int64_t(ms) * 1000));
    }
    const char *Hint() const {
        if (direct_confirm_) return "Previous/next: choose; confirm: open; hold confirm: return";
        if (pins_[1] < 0 && pins_[2] < 0) return "Click: next; double-click: open; hold: return";
        if (pins_[1] < 0) return "Next: choose; confirm: open; hold confirm: return";
        if (pins_[2] < 0) return "Previous: choose; confirm: open; hold confirm: return";
        return "Up/down: choose; confirm: open; hold confirm: return";
    }
private:
    struct Key { bool raw = false, stable = false; int64_t changed_us = 0; };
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
        const int64_t now = esp_timer_get_time();
        for (int i = 0; i < 4; ++i) {
            if (pins_[i] < 0 && (i != 0 || primary_alias_ < 0)) continue;
            auto &key = buttons_[i];
            bool raw = Level(pins_[i]);
            if (i == 0 && primary_alias_ >= 0) {
                const bool alias = Level(primary_alias_);
                if (!primary_source_ && (raw || alias))
                    primary_source_ = raw ? 1 : 2;
                raw = primary_source_ == 2 ? alias : raw;
            }
            if (raw != key.raw) { key.raw = raw; key.changed_us = now; }
            // A fast double-click has a much shorter release between presses
            // than a directional step. Debounce the confirm key independently.
            const int64_t debounce_us = i == 0 ? 10000 : 30000;
            if (now - key.changed_us < debounce_us || key.stable == raw) continue;
            key.stable = raw;
            if (i == 1 && raw) { up_ = true; repeat_us_[0] = now + 420000; }
            else if (i == 2 && raw) { down_ = true; repeat_us_[1] = now + 420000; }
            else if (i == 3 && raw) { back_ = true; back_pressed_us_ = now; }
            else if (i == 0 && raw) pressed_us_ = now;
            else if (i == 0) {
                if (!held_) {
                    if (pins_[1] >= 0 || pins_[2] >= 0 || direct_confirm_) ok_ = true;
                    else if (click_us_ && now - click_us_ <= 350000) {
                        if (click_source_ == primary_source_) { ok_ = true; click_us_ = 0; }
                    } else {
                        click_us_ = now;
                        click_source_ = primary_source_;
                    }
                }
                held_ = false;
            }
        }
        // 长列表按住方向键连续浏览；确认和返回不重复，防止一次长按穿透多个页面。
        for (int i = 1; i <= 2; ++i) {
            if (buttons_[i].stable && buttons_[i].raw && now >= repeat_us_[i - 1]) {
                (i == 1 ? up_ : down_) = true;
                repeat_us_[i - 1] = now + 110000;
            }
        }
        if (buttons_[0].stable && !held_ && now - pressed_us_ >= 700000) {
            held_ = true;
            click_us_ = 0;
        }
        if (!buttons_[0].stable && click_us_ && now - click_us_ > 350000) {
            down_ = true;
            click_us_ = 0;
        }
        // Require both keys to be released before admitting a new press.
        if (primary_alias_ >= 0 && !buttons_[0].stable && !Level(pins_[0]) &&
            !Level(primary_alias_))
            primary_source_ = 0;
    }
    int pins_[4];
    int primary_alias_;
    bool active_high_;
    bool direct_confirm_;
    Key buttons_[4]{};
    uint8_t primary_source_ = 0, click_source_ = 0;
    bool held_ = false, up_ = false, down_ = false, ok_ = false, back_ = false;
    int64_t pressed_us_ = 0, click_us_ = 0, back_pressed_us_ = 0;
    int64_t repeat_us_[2]{};
};
