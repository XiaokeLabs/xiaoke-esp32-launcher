#pragma once
#include "touch_spi_board.hpp"
#include "rotary_encoder.hpp"

// 输入能力组合：旋钮翻页，触控点选，物理键保留确认/返回/设置手势。
// 同类板只传入引脚与面板参数，不重复实现输入轮询或商店业务。
class RotaryTouchSpiBoard : public TouchSpiBoard {
public:
    RotaryTouchSpiBoard(const SpiBoardConfig &screen, PanelFactory panel,
                        const TouchConfig &touch, TouchFactory factory, int a, int b)
        : TouchSpiBoard(screen, panel, touch, factory), encoder_(a, b) {}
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
