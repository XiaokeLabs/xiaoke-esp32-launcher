#pragma once
#include "i2c_registers.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 仅启动时访问，寄存器掩码来自本板锁定的 M5IOE1/M5PM1 资料。
// 参数持有设备句柄；本函数不拥有总线，不创建后台任务。
inline void ConfigureStopwatchPower(I2cRegisters &pmic, I2cRegisters &io) {
  pmic.Update(0x06, 0x09, 0x09); // CHG_EN + BOOST_EN，保留 DCDC/LDO。
  pmic.Update(0x16, 0xf0, 0); // GPIO2/3 原生 GPIO 功能。
  pmic.Update(0x14, 0xf0, 0); // 无上下拉。
  pmic.Update(0x11, 0x08, 0); // 先预置 GPIO3 低，425mA 充电电流。
  pmic.Update(0x13, 0x08, 0); // GPIO3 推挽。
  pmic.Update(0x10, 0x0c, 0x08); // GPIO2 输入/GPIO3 输出。
  // IOE1 的 IO8 是 bit7，不能把人类引脚号直接当 bit 下标。
  // 关闭显示电源/马达/功放对应的旧 PWM，避免 App 遗留状态覆盖 GPIO。
  io.Update(0x1e, 0x80, 0); io.Update(0x1c, 0x80, 0); io.Update(0x22, 0x80, 0);
  constexpr uint16_t mask = (1U<<7) | (1U<<4) | (1U<<2) | (1U<<9) | (1U<<8);
  const auto update = [&](uint8_t reg, uint16_t value) {
   io.Update(reg, uint8_t(mask), uint8_t(value));
   io.Update(reg+1, uint8_t(mask>>8), uint8_t(value>>8));
  };
  update(0x05, (1U<<7) | (1U<<4)); // LCD 电源、RESET 高；音频与马达低。
  update(0x09, 0); update(0x0b, 0); update(0x13, 0); // 无上下拉、推挽。
  update(0x03, mask); // 方向：1 是输出，与 TCA9555 不同。
  vTaskDelay(pdMS_TO_TICKS(100));
  io.Update(0x05, 1U<<4, 0); vTaskDelay(pdMS_TO_TICKS(10));
  io.Update(0x05, 1U<<4, 1U<<4); vTaskDelay(pdMS_TO_TICKS(120));
}
