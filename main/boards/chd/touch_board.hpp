#pragma once
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "touch_input.hpp"
#include "esp_lcd_touch_ft5x06.h"
#include "esp_lcd_touch_gt911.h"

// CHD ships both touch controllers and button-only units. Probe exactly the
// upstream addresses; retain physical controls when no touch panel is fitted.
class ChdTouchBoard : public SpiBoard {
public:
    ChdTouchBoard(const SpiBoardConfig &screen, PanelFactory panel)
        : SpiBoard(screen, panel), screen_(screen), bus_(8, 18) {}
    bool HasPointer() const override { return touch_.Available(); }
    bool ReadPointer(BoardPointer &point) override {
        return touch_.Read(point, DisplayWidth(), DisplayHeight());
    }
    const char *PhysicalNavigationHint() const override { return SpiBoard::NavigationHint(); }
    const char *NavigationHint() const override {
        return HasPointer() ? "Tap: open; swipe: choose; swipe right: return" : SpiBoard::NavigationHint();
    }
protected:
    void InitializeInputs() override {
        auto bus = bus_.Get();
        if (i2c_master_probe(bus, ESP_LCD_TOUCH_IO_I2C_FT5x06_ADDRESS, 50) == ESP_OK) {
            const TouchConfig config{8,18,-1,-1,uint16_t(screen_.height),uint16_t(screen_.width),
                ESP_LCD_TOUCH_IO_I2C_FT5x06_ADDRESS,8,400000,screen_.swap_xy,!screen_.mirror_x,screen_.mirror_y};
            touch_.Initialize(bus, config, esp_lcd_touch_new_i2c_ft5x06);
        } else if (i2c_master_probe(bus, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, 50) == ESP_OK) {
            const TouchConfig config{8,18,-1,-1,uint16_t(screen_.width),uint16_t(screen_.height),
                ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS,16,400000,screen_.swap_xy,screen_.mirror_x,screen_.mirror_y};
            touch_.Initialize(bus, config, esp_lcd_touch_new_i2c_gt911,
                [](void *, esp_lcd_touch_config_t &settings, uint8_t) {
                    settings.process_coordinates = [](esp_lcd_touch_handle_t, uint16_t *x,
                            uint16_t *, uint16_t *, uint8_t *count, uint8_t) {
                        for (uint8_t i = 0; i < *count; ++i) {
                            const uint32_t shifted = uint32_t(x[i]) + 80; // upstream landscape correction
                            if (shifted > UINT16_MAX) { *count = 0; return; }
                            x[i] = uint16_t(shifted);
                        }
                    };
                });
        }
    }
private:
    SpiBoardConfig screen_;
    BoardI2cBus bus_;
    TouchInput touch_;
};
