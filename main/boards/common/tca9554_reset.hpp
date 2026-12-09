#pragma once

#include "i2c_registers.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// TCA9554 的输出/方向寄存器使用读改写，保留与屏幕无关的扩展器引脚。
// 复位脚掩码和延时属于板级硬件协议，由调用方指定。
inline void Tca9554Reset(i2c_master_bus_handle_t bus, uint8_t address,
                        uint8_t mask, uint32_t hold_ms) {
    I2cRegisters io(bus, address);
    io.Update(1, mask, mask);   // 先预置高电平，再使能输出。
    io.Update(3, mask, 0);
    vTaskDelay(pdMS_TO_TICKS(hold_ms));
    io.Update(1, mask, 0);
    vTaskDelay(pdMS_TO_TICKS(hold_ms));
    io.Update(1, mask, mask);
}
