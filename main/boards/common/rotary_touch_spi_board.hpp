#pragma once
#include "touch_spi_board.hpp"
#include "rotary_encoder.hpp"

// 旋钮每格上报一次方向输入，触控和按键手势由公共 UI 处理。
// 同类板只传入引脚与面板参数，不重复实现输入轮询或商店业务。
class RotaryTouchSpiBoard : public TouchSpiBoard {
public:
    RotaryTouchSpiBoard(const SpiBoardConfig &screen, PanelFactory panel,
                        const TouchConfig &touch, TouchFactory factory, int a, int b)
        : TouchSpiBoard(screen, panel, touch, factory), encoder_(a, b) {}
    void DiscardDirectionEdges() override {
        encoder_.Discard();
        TouchSpiBoard::ButtonPressed(BoardButton::Up);
        TouchSpiBoard::ButtonPressed(BoardButton::Down);
    }
    bool ButtonPressed(BoardButton button) override {
        if (button == BoardButton::Down && encoder_.Pressed(true)) return true;
        if (button == BoardButton::Up && encoder_.Pressed(false)) return true;
        return TouchSpiBoard::ButtonPressed(button);
    }
    const char *PhysicalNavigationHint() const override { return NavigationHint(); }
    const char *NavigationHint() const override { return "Turn: choose; tap item: open"; }
protected:
    void InitializeInputs() override {
        TouchSpiBoard::InitializeInputs();
        encoder_.Initialize();
    }
private:
    RotaryEncoder encoder_;
};
