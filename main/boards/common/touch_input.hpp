#pragma once
#include "board.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"

struct TouchConfig {
    int sda, scl, reset, interrupt;
    uint16_t x_max, y_max;
    uint8_t address, command_bits;
    uint32_t clock_hz;
    bool swap_xy, mirror_x, mirror_y;
    uint8_t backup_address = 0;
};

// 触控设备只拥有驱动与 panel IO；总线由板级唯一所有者管理。
// SPI、RGB、DSI 传输均可复用；不创建后台采样任务。
class TouchInput {
public:
    using Factory = esp_err_t (*)(esp_lcd_panel_io_handle_t, const esp_lcd_touch_config_t *, esp_lcd_touch_handle_t *);
    using Configure = void (*)(void *, esp_lcd_touch_config_t &, uint8_t);
    ~TouchInput();
    TouchInput() = default;
    TouchInput(const TouchInput &) = delete;
    TouchInput &operator=(const TouchInput &) = delete;
    void Initialize(i2c_master_bus_handle_t bus, const TouchConfig &config, Factory factory,
                    Configure configure = nullptr, void *context = nullptr);
    bool Available() const { return touch_ != nullptr; }
    bool Read(BoardPointer &point, int width, int height);
private:
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_touch_handle_t touch_ = nullptr;
};
