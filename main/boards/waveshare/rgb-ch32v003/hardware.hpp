#pragma once
#include "rgb_board.hpp"
#include "ch32v003.hpp"
#include "esp_lcd_touch_gt911.h"

// 4.3C/7C 共用扩展器协议与 GT911 复位次序；引脚、时序、Flash 保留在各板。
class WaveshareCh32RgbBoard : public RgbBoard {
public:
    WaveshareCh32RgbBoard(const char *type, const esp_lcd_rgb_panel_config_t &screen,
                         const TouchConfig &touch, bool extra_power)
        : RgbBoard(type, screen, touch, esp_lcd_touch_new_i2c_gt911), extra_power_(extra_power) {}
protected:
    void InitializePower() override {
        const uint8_t extra = extra_power_ ? 0x40 : 0;
        Ch32v003 io(I2cBus());
        // 位 3 的功放不属于 Base，明确关闭。7C 的位 6 是上游必需电源。
        io.ConfigureOutputs(0x0e | extra, 0x06 | extra);
        io.SetBrightness(0);
        SetOutput(4, false); // GT911 在复位释放时锁存默认 0x5d 地址。
        io.Set(0x02, false);
        vTaskDelay(pdMS_TO_TICKS(200));
        vTaskDelay(pdMS_TO_TICKS(200));
        io.Set(0x02, true);
        vTaskDelay(pdMS_TO_TICKS(200));
        gpio_config_t interrupt{};
        interrupt.pin_bit_mask = 1ULL << 4;
        interrupt.mode = GPIO_MODE_INPUT;
        ESP_ERROR_CHECK(gpio_config(&interrupt));
    }
    void EnableBacklight() override { Ch32v003(I2cBus()).SetBrightness(100); }
private:
    bool extra_power_;
};
