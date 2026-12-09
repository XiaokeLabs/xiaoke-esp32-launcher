#pragma once
#include <cstdint>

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

class PrimaryButtonSampler {
public:
    static constexpr int64_t kDebounceUs = 10000;

    void Sample(bool raw, int64_t now, uint8_t source = 0) {
        if (raw != raw_) {
            raw_ = raw;
            changed_at_ = now;
        }
        if (raw == input_.down || now - changed_at_ < kDebounceUs)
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
