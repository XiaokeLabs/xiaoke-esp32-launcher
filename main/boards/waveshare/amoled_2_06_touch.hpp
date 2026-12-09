#pragma once

#include "touch_spi_board.hpp"
#include "esp_lcd_touch_cst816s.h"
#include "esp_lcd_touch_ft5x06.h"
#include "esp_log.h"

class Amoled206TouchBoard : public TouchSpiBoard {
protected:
    Amoled206TouchBoard(const SpiBoardConfig &screen, PanelFactory panel, const TouchConfig &touch)
        : TouchSpiBoard(screen, panel, touch, esp_lcd_touch_new_i2c_cst816s), touch_(touch) {}

    void InitializeInputs() override {
        // The upstream driver wakes CST820B with the board reset line before probing.
        SetOutput(touch_.reset, false);
        vTaskDelay(pdMS_TO_TICKS(20));
        SetOutput(touch_.reset, true);
        vTaskDelay(pdMS_TO_TICKS(120));

        const struct {
            uint8_t address;
            TouchFactory create;
        } controllers[] = {
            {ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS, esp_lcd_touch_new_i2c_cst816s},
            {ESP_LCD_TOUCH_IO_I2C_FT5x06_ADDRESS, esp_lcd_touch_new_i2c_ft5x06},
        };
        for (const auto &controller : controllers) {
            const esp_err_t status = i2c_master_probe(I2cBus(), controller.address, 100);
            if (status == ESP_ERR_NOT_FOUND) continue;
            if (status != ESP_OK) {
                ESP_LOGW("amoled_206", "Touch probe failed: %s", esp_err_to_name(status));
                return;
            }
            TouchConfig settings = touch_;
            settings.address = controller.address;
            settings.reset = -1;
            InitializeTouch(settings, controller.create);
            return;
        }
        ESP_LOGW("amoled_206", "Neither supported touch controller responded");
    }

private:
    const TouchConfig touch_;
};
