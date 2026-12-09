#pragma once
#include "rgb_board.hpp"
#include "tca9554_three_wire.hpp"
#include "gc9503_init.hpp"

class LcdEvBoard : public RgbBoard {
public:
    LcdEvBoard(const char *name, const esp_lcd_rgb_panel_config_t &screen,
               const TouchConfig &touch, TouchInput::Factory factory)
        : RgbBoard(name, screen, touch, factory, 0) {}
    LcdEvBoard(const char *name, const esp_lcd_rgb_panel_config_t &screen, int sda, int scl)
        : RgbBoard(name, screen, TouchConfig{sda, scl, -1, -1, 0, 0, 0, 0, 100000, false, false, false}, nullptr, 0) {}
protected:
    void InitializePower() override {
        SetOutput(19, false);
        SetOutput(3, true); // 上游初始化前将 VSYNC 拉高，命令发送后由 RGB 接管。
        I2cRegisters io(I2cBus(), 0x20);
        io.Update(1, 1, 0); // 功放保持关闭，Base 不承载音频。
        io.Update(3, 1, 0);
    }
    void EnableBacklight() override { SetOutput(19, true); }
    esp_err_t CreatePanel(const esp_lcd_rgb_panel_config_t &config, esp_lcd_panel_handle_t *panel) override {
        {
            Tca9554ThreeWire command(I2cBus(), 0x20, 2, 4, 8);
            command.Send(false, 0xb1); command.Send(true, 0x10); // RGB 排列
            command.Send(false, 0x3a); command.Send(true, 0x60); // 18-bit 玻璃接口，DMA 仍为 RGB565
            for (const auto &entry : lcd_ev::kInit) {
                command.Send(false, entry.command);
                for (uint8_t i = 0; i < entry.size; ++i) command.Send(true, entry.data[i]);
                if (entry.delay_ms) vTaskDelay(pdMS_TO_TICKS(entry.delay_ms));
            }
        } // 命令 IO 先释放，再启动连续 RGB 扫描。
        return esp_lcd_new_rgb_panel(&config, panel);
    }
};
