#pragma once
#include <cstdint>
#include <cstdlib>
using gpio_num_t = int;
using esp_err_t = int;
constexpr int ESP_OK = 0, ESP_ERR_INVALID_ARG = -1;
#define GPIO_IS_VALID_GPIO(pin) ((pin) >= 0 && (pin) < 64)
#define ESP_ERROR_CHECK(e) do { if ((e) != ESP_OK) std::abort(); } while (0)
constexpr int GPIO_MODE_INPUT = 1, GPIO_PULLUP_ENABLE = 1, GPIO_PULLUP_DISABLE = 0;
constexpr int GPIO_PULLDOWN_ENABLE = 1, GPIO_PULLDOWN_DISABLE = 0;
struct gpio_config_t { uint64_t pin_bit_mask = 0; int mode = 0, pull_up_en = 0, pull_down_en = 0; };
int gpio_config(const gpio_config_t *);
int gpio_get_level(gpio_num_t);
