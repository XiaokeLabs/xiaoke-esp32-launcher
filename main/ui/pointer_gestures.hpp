#pragma once
#include "board.h"
#include <cstdlib>
#include <cstdint>

namespace base_ui {
enum class PointerAction { None, Tap, Previous, Next, PreviousColumn, NextColumn, Back, Settings };
struct PointerEvent {
    PointerAction action = PointerAction::None;
    int x = 0, y = 0;
    int64_t duration_us = 0;
};

template <class Bounds>
bool provisioning_back(const PointerEvent &event, const Bounds &back) {
    return event.action == PointerAction::Back ||
           (event.action == PointerAction::Tap && back.contains(event.x, event.y));
}

// 一个手势最多产生一个操作；滑动、长按和采样失败都不会在松手时补发点击。
// 不依赖 FreeRTOS，主机测试和正式 UI 使用同一份实现。
class PointerGestures {
public:
    void Cancel() { active_ = false; blocked_ = true; }
    bool InProgress() const { return active_; }
    PointerEvent Update(const BoardPointer &p, int64_t now_us, bool setup_on_release = false,
                        bool horizontal_columns = false) {
        if (!p.down) {
            if (blocked_) { blocked_ = false; active_ = false; return {}; }
            if (!active_) return {};
            active_ = false;
            if (now_us - start_us_ < 30000) return {}; // 拒绝毛刺触点。
            if (setup_on_release && !moved_ && now_us - start_us_ > 3000000)
                return {PointerAction::Settings};
            const int dx = last_x_ - start_x_, dy = last_y_ - start_y_;
            if (std::abs(dy) >= 24 && std::abs(dy) > std::abs(dx))
                return {dy < 0 ? PointerAction::Next : PointerAction::Previous};
            if (std::abs(dx) >= 36 && std::abs(dx) > std::abs(dy)) {
                if (horizontal_columns)
                    return {dx < 0 ? PointerAction::NextColumn : PointerAction::PreviousColumn};
                if (dx > 0)
                    return {PointerAction::Back};
            }
            if (!moved_) return {PointerAction::Tap, start_x_, start_y_, now_us - start_us_};
            return {};
        }
        if (blocked_) return {};
        if (!active_) {
            active_ = true; moved_ = false;
            start_x_ = p.x; start_y_ = p.y; start_us_ = now_us;
        }
        last_x_ = p.x; last_y_ = p.y;
        moved_ = moved_ || std::abs(p.x - start_x_) > 12 || std::abs(p.y - start_y_) > 12;
        if (!setup_on_release && !moved_ && now_us - start_us_ >= 3000000) {
            Cancel();
            return {PointerAction::Settings};
        }
        return {};
    }
private:
    bool active_ = false, blocked_ = false, moved_ = false;
    int start_x_ = 0, start_y_ = 0, last_x_ = 0, last_y_ = 0;
    int64_t start_us_ = 0;
};
}
