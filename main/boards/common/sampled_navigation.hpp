#pragma once
#include "debounced_navigation.hpp"
#include "primary_button_input.hpp"

// Sampled keypads may lose a reading while confirm is down. Discard that
// gesture and wait for release before admitting another confirmation.
class SampledNavigation {
public:
    void Update(uint8_t keys, int64_t now, uint8_t source = 1) {
        const bool confirm = keys & 4;
        if (confirm && !source_ && !blocked_) source_ = source;
        const bool changed_source = confirm && source_ && source_ != source;
        const bool rolled_to_other_key = !confirm && keys && primary_.Down();
        if (changed_source || rolled_to_other_key)
            CancelPrimary();
        if (!confirm) blocked_ = false;
        keys_.Update(keys & ~4, now);
        const bool was_down = primary_.Down();
        primary_.Sample(confirm && !blocked_, now, source_, 30000);
        if (!was_down && primary_.Down()) pressed_ = true;
        if (!confirm && !primary_.Down()) source_ = 0;
    }
    void Reset() {
        if (source_ || primary_.Down()) CancelPrimary();
        blocked_ = true;
        keys_.Reset();
    }
    bool Pressed(BoardButton button) {
        if (button != BoardButton::Ok) return keys_.Pressed(button);
        const bool edge = pressed_;
        pressed_ = false;
        return edge;
    }
    bool Read(BoardButton button) const {
        return button == BoardButton::Ok ? primary_.Down() : keys_.Read(button);
    }
    PrimaryButtonInput TakePrimary() {
        auto input = primary_.Take();
        if (cancelled_) {
            input.overflow = true;
            input.count = 0;
            cancelled_ = false;
        }
        return input;
    }

private:
    void CancelPrimary() {
        primary_ = {};
        pressed_ = false;
        source_ = 0;
        blocked_ = cancelled_ = true;
    }
    DebouncedNavigation keys_;
    PrimaryButtonSampler primary_;
    uint8_t source_ = 0;
    bool blocked_ = false, cancelled_ = false, pressed_ = false;
};
