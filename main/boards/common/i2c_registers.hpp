#pragma once
#include "driver/i2c_master.h"
#include "esp_err.h"
#include <cstdint>
#include "i2c_lock.hpp"

// Base 板级启动时使用的短生命周期寄存器访问。地址和供电顺序属于本板目录。
// 不运行音频/聊天/摄像业务，也不保留不必要的设备实例。
class I2cRegisters {
public:
    I2cRegisters(i2c_master_bus_handle_t bus, uint8_t address, esp_err_t *result = nullptr) {
        i2c_device_config_t config{};
        config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        config.device_address = address;
        config.scl_speed_hz = 100000;
        const auto err = i2c_master_bus_add_device(bus, &config, &device_);
        if (err != ESP_OK) device_ = nullptr;
        if (result) *result = err;
        else ESP_ERROR_CHECK(err);
    }
    ~I2cRegisters() { if (device_) i2c_master_bus_rm_device(device_); }
    I2cRegisters(const I2cRegisters &) = delete;
    I2cRegisters &operator=(const I2cRegisters &) = delete;
    void Write(uint8_t address, uint8_t value) {
        ESP_ERROR_CHECK(WriteRegister(address, value));
    }
    uint8_t Read(uint8_t address) {
        uint8_t value = 0;
        ESP_ERROR_CHECK(i2c_master_transmit_receive(device_, &address, 1, &value, 1, 100));
        return value;
    }
    // UI 轮询失败应取消本次采样，不能把通信失败当成某个按键电平。
    bool TryWrite(uint8_t address, uint8_t value) {
        return WriteRegister(address, value) == ESP_OK;
    }
    bool TryRead(uint8_t address, uint8_t &value) {
        return i2c_master_transmit_receive(device_, &address, 1, &value, 1, 100) == ESP_OK;
    }
    void Update(uint8_t address, uint8_t mask, uint8_t value) {
        std::lock_guard<std::mutex> guard(base_i2c::registers_mutex);
        Write(address, (Read(address) & ~mask) | (value & mask));
    }
    bool TryUpdate(uint8_t address, uint8_t mask, uint8_t value) {
        std::lock_guard<std::mutex> guard(base_i2c::registers_mutex);
        uint8_t current = 0;
        return TryRead(address, current) &&
               WriteRegister(address, (current & ~mask) | (value & mask)) == ESP_OK;
    }
private:
    esp_err_t WriteRegister(uint8_t address, uint8_t value) {
        const uint8_t bytes[] = {address, value};
        return i2c_master_transmit(device_, bytes, sizeof(bytes), 100);
    }

    i2c_master_dev_handle_t device_ = nullptr;
};
