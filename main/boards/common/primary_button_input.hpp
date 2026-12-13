#pragma once
#include <cstdint>

// Two physical controls can drive one primary action. The first one owns
// the gesture until both controls and the debounced level have released.
class PrimaryButtonSources {
public:
    static constexpr uint8_t Native = 1, Alias = 2;

    bool Select(bool native, bool alias) {
        if (!source_ && (native || alias)) source_ = native ? Native : Alias;
        return !blocked_ && (source_ == Alias ? alias : native);
    }
    void FinishSample(bool native, bool alias, bool down) {
        if (down) return;
        if (!native && !alias) {
            source_ = 0;
            blocked_ = false;
        } else if (!(source_ == Alias ? alias : native)) {
            // The owner released first. Neither key may start another gesture.
            blocked_ = true;
        }
    }
    bool ReadDebounced(bool native, bool alias) {
        const bool down = Select(native, alias);
        FinishSample(native, alias, down);
        return down;
    }
    uint8_t Source() const { return source_; }

private:
    uint8_t source_ = 0;
    bool blocked_ = false;
};

struct PrimaryButtonInput {
    struct Edge {
        bool down;
        int64_t at_us;
        uint8_t source = 0;
    };
    static constexpr unsigned capacity = 8;
    Edge edges[capacity]{};
    unsigned count = 0;
    bool down = false;
    bool overflow = false;
    uint8_t source = 0;
    bool startup_blocked = false;
};

// A keypad can lose a sample while the independent GPIO button remains valid.
// Drop the interrupted gesture through the same path as a lost input queue.
class KeypadPrimary {
public:
    bool ReadDebounced(bool boot, bool key) {
        if (!key) ignore_key_ = false;
        return sources_.ReadDebounced(boot, key && !ignore_key_);
    }
    uint8_t Source() const { return sources_.Source(); }
    void CancelKey() {
        if (Source() == PrimaryButtonSources::Alias) cancelled_ = true;
        ignore_key_ = true;
    }
    bool TakeCancellation(PrimaryButtonInput &input) {
        if (!cancelled_) return false;
        cancelled_ = false;
        input = {};
        input.overflow = true;
        return true;
    }
private:
    PrimaryButtonSources sources_;
    bool ignore_key_ = false, cancelled_ = false;
};

class PrimaryButtonSampler {
public:
    static constexpr int64_t kDebounceUs = 10000;

    void Sample(bool raw, int64_t now, uint8_t source = 0, int64_t debounce_us = kDebounceUs) {
        if (raw != raw_) {
            raw_ = raw;
            changed_at_ = now;
        }
        if (raw == input_.down || now - changed_at_ < debounce_us)
            return;
        input_.down = raw;
        if (raw)
            input_.source = source;
        if (input_.count == PrimaryButtonInput::capacity) {
            input_.count = 0;
            input_.overflow = true;
        }
        if (!input_.overflow)
            input_.edges[input_.count++] = {raw, now, input_.source};
    }
    PrimaryButtonInput Take() {
        const auto input = input_;
        input_.count = 0;
        input_.overflow = false;
        return input;
    }
    bool Down() const { return input_.down; }

private:
    bool raw_ = false;
    int64_t changed_at_ = 0;
    PrimaryButtonInput input_;
};
