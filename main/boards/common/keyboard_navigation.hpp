#pragma once
#include "board.h"
#include <cstdint>

// 原生键盘/ADC 键盘共用的物理电平与按下边沿。硬件键位映射留在每板目录。
class KeyboardNavigation {
public:
    void Update(bool up, bool down, bool confirm, bool back) {
        const bool state[] = {up, down, confirm, back};
        for (int i = 0; i < 4; ++i) {
            if (state[i] && !held_[i]) edges_[i] = true;
            held_[i] = state[i];
        }
    }
    bool Pressed(BoardButton b) {
        const int i = Index(b);
        if (i < 0) return false;
        const bool edge = edges_[i] && (b != BoardButton::Back || held_[i]);
        edges_[i] = false; return edge;
    }
    bool Read(BoardButton b) const { const int i = Index(b); return i >= 0 && held_[i]; }
private:
    static int Index(BoardButton b) {
        return b == BoardButton::Up ? 0 : b == BoardButton::Down ? 1 : b == BoardButton::Ok ? 2 : b == BoardButton::Back ? 3 : -1;
    }
    bool held_[4]{}, edges_[4]{};
};
