#pragma once

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_rom_sys.h"
#include <cstdint>

// 启动阶段的 GPIO 9-bit 命令通道，mode 0 / MSB first / DC 前缀。
// 逐沿至少 1us；结束后 CS 保持高并释放 CLK/DATA，允许 RGB 复用这些线。
// 生命周期必须在 esp_lcd_new_rgb_panel 之前结束，禁止同时争用引脚。
class GpioThreeWire {
public:
    GpioThreeWire(int cs, int clock, int data)
        : cs_(static_cast<gpio_num_t>(cs)), clock_(static_cast<gpio_num_t>(clock)), data_(static_cast<gpio_num_t>(data)) {
        ESP_ERROR_CHECK(GPIO_IS_VALID_OUTPUT_GPIO(cs) && GPIO_IS_VALID_OUTPUT_GPIO(clock) &&
                        GPIO_IS_VALID_OUTPUT_GPIO(data) && cs != clock && cs != data && clock != data ? ESP_OK : ESP_ERR_INVALID_ARG);
        ESP_ERROR_CHECK(gpio_set_level(cs_, 1));
        ESP_ERROR_CHECK(gpio_set_level(clock_, 0));
        ESP_ERROR_CHECK(gpio_set_level(data_, 0));
        gpio_config_t config{};
        config.pin_bit_mask = (1ULL << cs) | (1ULL << clock) | (1ULL << data);
        config.mode = GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_config(&config));
    }
    GpioThreeWire(const GpioThreeWire &) = delete;
    GpioThreeWire &operator=(const GpioThreeWire &) = delete;
    ~GpioThreeWire() {
        ESP_ERROR_CHECK(gpio_set_level(cs_, 1));
        gpio_config_t config{};
        config.pin_bit_mask = (1ULL << clock_) | (1ULL << data_);
        config.mode = GPIO_MODE_INPUT;
        ESP_ERROR_CHECK(gpio_config(&config));
    }
    void Send(bool parameter, uint8_t value) {
        ESP_ERROR_CHECK(gpio_set_level(clock_, 0));
        ESP_ERROR_CHECK(gpio_set_level(cs_, 0));
        const uint16_t word = (uint16_t(parameter) << 8) | value;
        for (int bit = 8; bit >= 0; --bit) {
            ESP_ERROR_CHECK(gpio_set_level(data_, (word >> bit) & 1));
            esp_rom_delay_us(1);
            ESP_ERROR_CHECK(gpio_set_level(clock_, 1));
            esp_rom_delay_us(1);
            ESP_ERROR_CHECK(gpio_set_level(clock_, 0));
        }
        ESP_ERROR_CHECK(gpio_set_level(cs_, 1));
        esp_rom_delay_us(1);
    }
private:
    gpio_num_t cs_, clock_, data_;
};
