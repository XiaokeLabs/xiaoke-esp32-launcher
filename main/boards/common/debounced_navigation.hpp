#pragma once
#include "keyboard_navigation.hpp"

// 非 GPIO 原生按键的共用去抖：板目录先将其硬件电平映射成 Up/Down/OK/Back 位。
// 每键独立计时，另一键的变化不会延迟已按住的键。通信错误后明确清空待处理边沿。
class DebouncedNavigation {
public:
    void Update(uint8_t pressed, int64_t now) {
        for (unsigned i = 0; i < 4; ++i) {
            const uint8_t bit = 1U << i;
            if ((raw_ ^ pressed) & bit) {
                raw_ = (raw_ & ~bit) | (pressed & bit);
                changed_[i] = now;
            }
            if (now - changed_[i] >= 30000) stable_ = (stable_ & ~bit) | (raw_ & bit);
        }
        keys_.Update(stable_ & 1, stable_ & 2, stable_ & 4, stable_ & 8, now);
    }
    void Reset() { *this = DebouncedNavigation{}; }
    bool Pressed(BoardButton button) { return keys_.Pressed(button); }
    bool Read(BoardButton button) const { return keys_.Read(button); }
    bool LongPress(BoardButton button, uint32_t ms, int64_t now) const { return keys_.LongPress(button, ms, now); }
private:
    KeyboardNavigation keys_;
    uint8_t raw_ = 0, stable_ = 0;
    int64_t changed_[4]{};
};
