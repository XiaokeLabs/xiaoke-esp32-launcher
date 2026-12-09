#pragma once
#include "i2c_registers.hpp"

// XL9555/TCA9555 的兼容寄存器子集。输出先预置、方向后使能；
// 每次只改变调用方声明的掩码，不能影响电源保持或充电控制等其它引脚。
class Tca9555 {
public:
    Tca9555(i2c_master_bus_handle_t bus, uint8_t address) : registers_(bus, address) {}
    void Outputs(uint16_t mask, uint16_t high) {
        registers_.Update(2, uint8_t(mask), uint8_t(high));
        registers_.Update(3, uint8_t(mask >> 8), uint8_t(high >> 8));
        registers_.Update(6, uint8_t(mask), 0);
        registers_.Update(7, uint8_t(mask >> 8), 0);
    }
    void Inputs(uint16_t mask) {
        registers_.Update(6, uint8_t(mask), uint8_t(mask));
        registers_.Update(7, uint8_t(mask >> 8), uint8_t(mask >> 8));
    }
    void Set(uint16_t mask, uint16_t high) {
        registers_.Update(2, uint8_t(mask), uint8_t(high));
        registers_.Update(3, uint8_t(mask >> 8), uint8_t(high >> 8));
    }
    bool ReadInputs(uint16_t &value) {
        uint8_t low = 0, high = 0;
        if (!registers_.TryRead(0, low) || !registers_.TryRead(1, high)) return false;
        value = low | (uint16_t(high) << 8);
        return true;
    }
private:
    I2cRegisters registers_;
};
