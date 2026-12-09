// SPDX-License-Identifier: MIT
// CST226SE protocol adapted from lewisxhe/SensorLib (Copyright 2023 lewis he).
// See LICENSE and UPSTREAM.json. Native ESP-IDF driver, no Arduino/SensorLib HAL.
#include "esp_lcd_touch_cst226se.h"
#include "cst226se_frame.hpp"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdlib>
#include <cstring>

namespace {
esp_err_t Read(esp_lcd_touch_handle_t touch) {
    portENTER_CRITICAL(&touch->data.lock);
    touch->data.points = 0;
    portEXIT_CRITICAL(&touch->data.lock);
    uint8_t frame[28]{};
    const esp_err_t result = esp_lcd_panel_io_rx_param(touch->io, 0, frame, sizeof(frame));
    if (result != ESP_OK) return result;
    uint16_t x = 0, y = 0;
    const int state = Cst226seContact(frame, sizeof(frame), touch->config.x_max, touch->config.y_max, x, y);
    if (state < 0) return ESP_ERR_INVALID_RESPONSE;
    if (state) {
        portENTER_CRITICAL(&touch->data.lock);
        touch->data.coords[0].x = x;
        touch->data.coords[0].y = y;
        touch->data.coords[0].strength = frame[4];
        touch->data.points = 1;
        portEXIT_CRITICAL(&touch->data.lock);
    }
    return ESP_OK;
}
bool Get(esp_lcd_touch_handle_t touch, uint16_t *x, uint16_t *y, uint16_t *strength,
         uint8_t *points, uint8_t maximum) {
    if (!touch || !x || !y || !points || !maximum) return false;
    portENTER_CRITICAL(&touch->data.lock);
    *points = touch->data.points ? 1 : 0;
    if (*points) {
        x[0] = touch->data.coords[0].x;
        y[0] = touch->data.coords[0].y;
        if (strength) strength[0] = touch->data.coords[0].strength;
    }
    touch->data.points = 0;
    portEXIT_CRITICAL(&touch->data.lock);
    return *points != 0;
}
esp_err_t Delete(esp_lcd_touch_handle_t touch) {
    if (touch->config.rst_gpio_num != GPIO_NUM_NC) gpio_reset_pin(touch->config.rst_gpio_num);
    // INT 与充电/RTC/IMU 共线，本驱动不改变它、不安装中断。
    std::free(touch);
    return ESP_OK;
}
esp_err_t Initialize(esp_lcd_touch_handle_t touch) {
    const auto reset = touch->config.rst_gpio_num;
    if (reset != GPIO_NUM_NC) {
        if (!GPIO_IS_VALID_OUTPUT_GPIO(reset)) return ESP_ERR_INVALID_ARG;
        gpio_config_t gpio{};
        gpio.pin_bit_mask = 1ULL << reset;
        gpio.mode = GPIO_MODE_OUTPUT;
        esp_err_t result = gpio_set_level(reset, 0);
        if (result != ESP_OK) return result;
        result = gpio_config(&gpio);
        if (result != ESP_OK) return result;
        vTaskDelay(pdMS_TO_TICKS(100));
        result = gpio_set_level(reset, 1);
        if (result != ESP_OK) return result;
        vTaskDelay(pdMS_TO_TICKS(100));
    } else {
        const uint8_t reset_command = 0x0e;
        const esp_err_t result = esp_lcd_panel_io_tx_param(touch->io, 0xd1, &reset_command, 1);
        if (result != ESP_OK) return result;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    // 核对固件校验码。双字节寄存器地址先发原始字节，再读取响应。
    const uint8_t command_mode = 1;
    esp_err_t result = esp_lcd_panel_io_tx_param(touch->io, 0xd1, &command_mode, 1);
    if (result != ESP_OK) return result;
    vTaskDelay(pdMS_TO_TICKS(10));
    const uint8_t query[] = {0xd1,0xfc};
    uint8_t code[4]{};
    result = esp_lcd_panel_io_tx_param(touch->io, -1, query, sizeof(query));
    if (result == ESP_OK) result = esp_lcd_panel_io_rx_param(touch->io, -1, code, sizeof(code));
    // 即使读取失败，也退出命令模式，避免影响之后的 App 或重试。
    const uint8_t normal_mode = 9;
    const esp_err_t restored = esp_lcd_panel_io_tx_param(touch->io, 0xd1, &normal_mode, 1);
    if (result != ESP_OK) return result;
    if (restored != ESP_OK) return restored;
    return code[2] == 0xca && code[3] == 0xca ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}
}

extern "C" esp_err_t esp_lcd_touch_new_i2c_cst226se(esp_lcd_panel_io_handle_t io,
        const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *touch) {
    if (!io || !config || !touch) return ESP_ERR_INVALID_ARG;
    *touch = nullptr;
    auto *device = static_cast<esp_lcd_touch_t *>(std::calloc(1, sizeof(esp_lcd_touch_t)));
    if (!device) return ESP_ERR_NO_MEM;
    device->io = io;
    device->config = *config;
    device->data.lock = portMUX_INITIALIZER_UNLOCKED;
    device->read_data = Read;
    device->get_xy = Get;
    device->del = Delete;
    const esp_err_t result = Initialize(device);
    if (result != ESP_OK) { Delete(device); return result; }
    *touch = device;
    return ESP_OK;
}
