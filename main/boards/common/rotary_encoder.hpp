#pragma once
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include <algorithm>
#include <cstdint>

// 正交编码器由 PCNT 硬件计数；不依赖 UI 采样频率，也不在 ISR 中分配内存。
// 引脚与每格边沿数属于板级配置。仅选择编码器板型时链接 PCNT 驱动。
class RotaryEncoder {
public:
    RotaryEncoder(int a, int b, int edges_per_step = 4)
        : a_(a), b_(b), edges_(edges_per_step) {}
    RotaryEncoder(const RotaryEncoder &) = delete;
    RotaryEncoder &operator=(const RotaryEncoder &) = delete;
    void Initialize() {
        ESP_ERROR_CHECK(edges_ > 0 ? ESP_OK : ESP_ERR_INVALID_ARG);
        gpio_config_t gpio{};
        gpio.pin_bit_mask = (1ULL << a_) | (1ULL << b_);
        gpio.mode = GPIO_MODE_INPUT;
        gpio.pull_up_en = GPIO_PULLUP_ENABLE;
        ESP_ERROR_CHECK(gpio_config(&gpio));
        pcnt_unit_config_t config{};
        config.low_limit = -8192;
        config.high_limit = 8192;
        config.flags.accum_count = true;
        ESP_ERROR_CHECK(pcnt_new_unit(&config, &unit_));
        pcnt_glitch_filter_config_t filter{};
        filter.max_glitch_ns = 1000;
        ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(unit_, &filter));
        pcnt_chan_config_t channel{};
        channel.edge_gpio_num = a_; channel.level_gpio_num = b_;
        ESP_ERROR_CHECK(pcnt_new_channel(unit_, &channel, &channels_[0]));
        channel.edge_gpio_num = b_; channel.level_gpio_num = a_;
        ESP_ERROR_CHECK(pcnt_new_channel(unit_, &channel, &channels_[1]));
        ESP_ERROR_CHECK(pcnt_channel_set_edge_action(channels_[0], PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE));
        ESP_ERROR_CHECK(pcnt_channel_set_edge_action(channels_[1], PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE));
        for (auto handle : channels_)
            ESP_ERROR_CHECK(pcnt_channel_set_level_action(handle, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
        ESP_ERROR_CHECK(pcnt_unit_add_watch_point(unit_, -8192));
        ESP_ERROR_CHECK(pcnt_unit_add_watch_point(unit_, 8192));
        ESP_ERROR_CHECK(pcnt_unit_enable(unit_));
        ESP_ERROR_CHECK(pcnt_unit_clear_count(unit_));
        ESP_ERROR_CHECK(pcnt_unit_start(unit_));
    }
    void Discard() {
        if (unit_) ESP_ERROR_CHECK(pcnt_unit_get_count(unit_, &last_));
        pending_ = remainder_ = 0;
    }
    bool Pressed(bool forward) {
        if (!unit_) return false;
        int raw = 0;
        ESP_ERROR_CHECK(pcnt_unit_get_count(unit_, &raw));
        // 使用无符号差值处理长期运行后的计数回绕；菜单积压限制为 16 格。
        const int32_t delta = static_cast<int32_t>(uint32_t(raw) - uint32_t(last_));
        last_ = raw;
        const int64_t edges = int64_t(remainder_) + delta;
        pending_ = std::clamp<int64_t>(int64_t(pending_) + edges / edges_, -16, 16);
        remainder_ = edges % edges_;
        if (forward && pending_ > 0) { --pending_; return true; }
        if (!forward && pending_ < 0) { ++pending_; return true; }
        return false;
    }
    ~RotaryEncoder() {
        if (unit_) { pcnt_unit_stop(unit_); pcnt_unit_disable(unit_); }
        for (auto handle : channels_) if (handle) pcnt_del_channel(handle);
        if (unit_) pcnt_del_unit(unit_);
    }
private:
    int a_, b_, edges_;
    int last_ = 0, remainder_ = 0, pending_ = 0;
    pcnt_unit_handle_t unit_ = nullptr;
    pcnt_channel_handle_t channels_[2]{};
};
