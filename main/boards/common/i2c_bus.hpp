#include "i2c_registry.hpp"
#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

// 板级 I2C 总线的唯一所有者。PMIC、扩展器、触控应共用该总线，
// 设备句柄必须先于总线销毁。只在第一次 Get 时初始化，不创建后台任务。
class BoardI2cBus {
public:
    BoardI2cBus(int sda, int scl, i2c_port_num_t port = I2C_NUM_0)
        : sda_(sda), scl_(scl), port_(port) {}
    ~BoardI2cBus() { if (bus_) base_i2c::Delete(bus_); }
    BoardI2cBus(const BoardI2cBus &) = delete;
    BoardI2cBus &operator=(const BoardI2cBus &) = delete;
    i2c_master_bus_handle_t Get() {
        if (!bus_) {
            i2c_master_bus_config_t config{};
            config.i2c_port = port_;
            config.sda_io_num = static_cast<gpio_num_t>(sda_);
            config.scl_io_num = static_cast<gpio_num_t>(scl_);
            config.clk_source = I2C_CLK_SRC_DEFAULT;
            config.glitch_ignore_cnt = 7;
            config.flags.enable_internal_pullup = true;
            ESP_ERROR_CHECK(base_i2c::Create(&config, &bus_));
        }
        return bus_;
    }
private:
    int sda_, scl_;
    i2c_port_num_t port_;
    i2c_master_bus_handle_t bus_ = nullptr;
};
