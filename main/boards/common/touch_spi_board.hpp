#pragma once

#include "spi_board.hpp"
#include "driver/i2c_master.h"
#include "i2c_bus.hpp"
#include "touch_input.hpp"

// 屏幕和触控坐标分别配置，不能直接把 LCD 的 mirror/swap 复制到触控。
// 每板传入对应的官方驱动工厂，未选中的触控驱动不会作为 main 的依赖。
class TouchSpiBoard : public SpiBoard {
public:
    using TouchFactory = TouchInput::Factory;
    TouchSpiBoard(const SpiBoardConfig &screen, PanelFactory panel,
                  const TouchConfig &touch, TouchFactory factory, i2c_port_num_t port = I2C_NUM_0)
        : SpiBoard(screen, panel), touch_config_(touch), touch_factory_(factory), bus_(touch.sda, touch.scl, port) {}
    ~TouchSpiBoard() override = default;
    bool HasPointer() const override { return touch_.Available(); }
    bool ReadPointer(BoardPointer &point) override;
    const char *PhysicalNavigationHint() const override { return SpiBoard::NavigationHint(); }
    const char *NavigationHint() const override {
        return HasPointer() ? "Tap: open; swipe: choose; swipe right: return" : SpiBoard::NavigationHint();
    }
protected:
    // PMIC / I/O 扩展器和触控共用一条 IDF I2C 总线；供电子类先取总线即可。
    i2c_master_bus_handle_t I2cBus();
    void InitializeInputs() override;
    void InitializeTouch(const TouchConfig &settings, TouchFactory factory);
    // GT911 等模组需要在复位前通过 driver_data 锁存本次尝试的地址。
    virtual void ConfigureTouch(esp_lcd_touch_config_t &, uint8_t) {}
private:
    TouchConfig touch_config_;
    TouchFactory touch_factory_;
    BoardI2cBus bus_;
    TouchInput touch_;
};
