#pragma once
#include "board.h"
#include <cstdint>

// 原生键盘/ADC 键盘共用的边沿与重复语义。硬件键位映射留在每板目录。
class KeyboardNavigation {
public:
    void Update(bool up, bool down, bool confirm, bool back, int64_t now) {
        const bool state[] = {up, down, confirm, back};
        for (int i = 0; i < 4; ++i) {
            if (state[i] != held_[i]) {
                held_[i] = state[i];
                if (state[i]) { edges_[i] = true; since_[i] = now; repeat_[i] = now + 400000; }
            } else if (i < 2 && state[i] && now >= repeat_[i]) {
                edges_[i] = true; repeat_[i] = now + 100000;
            }
        }
    }
    bool Pressed(BoardButton b) {
        const int i = Index(b);
        if (i < 0) return false;
        const bool edge = edges_[i] && (b != BoardButton::Back || held_[i]);
        edges_[i] = false; return edge;
    }
    bool Read(BoardButton b) const { const int i = Index(b); return i >= 0 && held_[i]; }
    bool LongPress(BoardButton b, uint32_t ms, int64_t now) const {
        const int i = Index(b);
        return i >= 0 && held_[i] && now - since_[i] >= int64_t(ms) * 1000;
    }
private:
    static int Index(BoardButton b) {
        return b == BoardButton::Up ? 0 : b == BoardButton::Down ? 1 : b == BoardButton::Ok ? 2 : b == BoardButton::Back ? 3 : -1;
    }
    bool held_[4]{}, edges_[4]{};
    int64_t since_[4]{}, repeat_[4]{};
};
