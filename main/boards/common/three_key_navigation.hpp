#pragma once

#include "debounced_navigation.hpp"

// 三个逻辑键的导航，适用于电阻键盘或扩展器；不拥有硬件驱动。
// 位定义与 DebouncedNavigation 一致：1 上、2 下、4 确认。
// 确认仅在短按松开后触发；按住 700ms 返回、3s 设置，不穿透成确认。
class ThreeKeyNavigation {
public:
    void Update(uint8_t keys, int64_t now) {
        keys_.Update(keys & 7, now);
        now_ = now;
        const bool confirm = keys_.Read(BoardButton::Ok);
        (void)keys_.Pressed(BoardButton::Ok); // 清除底层按下边沿，确认使用松开语义。
        if (confirm && !confirm_down_) started_ = now;
        if (confirm && now - started_ >= 700000) held_ = true;
        if (!confirm && confirm_down_) {
            // 直接换到另一个键不能成为一次确认，ADC 错误须调用 Reset。
            if (!held_ && now >= started_ && now - started_ < 700000 && !(keys & 7)) pending_ = true;
            held_ = false;
        }
        confirm_down_ = confirm;
    }
    void Reset() { *this = ThreeKeyNavigation{}; }
    bool Pressed(BoardButton button) {
        if (button != BoardButton::Ok) return keys_.Pressed(button);
        const bool event = pending_;
        pending_ = false;
        return event;
    }
    bool Read(BoardButton button) const {
        return button == BoardButton::Back ? confirm_down_ && held_ : keys_.Read(button);
    }
    bool LongPress(BoardButton button, uint32_t ms) const {
        return button == BoardButton::Back && confirm_down_ && now_ - started_ >= int64_t(ms) * 1000;
    }
private:
    DebouncedNavigation keys_;
    int64_t now_ = 0, started_ = 0;
    bool confirm_down_ = false, held_ = false, pending_ = false;
};
