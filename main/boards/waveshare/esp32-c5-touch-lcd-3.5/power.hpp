#pragma once
#include "i2c_registers.hpp"
// 板级 AXP2101 电压取原厂 BSP。先设电压再使能，掩码更新保留非电源位。
// 不引入音频/摄像头业务；PA 由 CH32 保持关闭，充电参数保留芯片配置。
inline void InitializeC5Lcd35Power(I2cRegisters &pmic) {
    pmic.Update(0x18, 0x01, 0); // 禁用 PMIC 看门狗，避免沿用上个 App 的超时。
    pmic.Update(0x82, 0x1f, 18); // DC1 3300mV
    pmic.Update(0x83, 0x7f, 50); // DC2 1000mV
    pmic.Update(0x84, 0x7f, 105); // DC3 3300mV: 88+(3300-1600)/100
    pmic.Update(0x85, 0x7f, 50); // DC4 1000mV
    pmic.Update(0x86, 0x1f, 19); // DC5 3300mV
    pmic.Update(0x92, 0x1f, 28); // ALDO1 3300mV
    pmic.Update(0x93, 0x1f, 28); // ALDO2 3300mV
    pmic.Update(0x94, 0x1f, 28); // ALDO3 3300mV
    pmic.Update(0x95, 0x1f, 13); // ALDO4 1800mV
    pmic.Update(0x96, 0x1f, 10); // BLDO1 1500mV
    pmic.Update(0x97, 0x1f, 23); // BLDO2 2800mV
    pmic.Update(0x98, 0x1f, 10); // CPUSLDO 1000mV, 50mV steps
    pmic.Update(0x99, 0x1f, 28); // DLDO1 3300mV; DLDO2 保留原有电压
    pmic.Update(0x80, 0x1f, 0x1f);
    pmic.Update(0x90, 0xff, 0xff); pmic.Update(0x91, 0x01, 0x01);
    pmic.Update(0x81, 0x04, 0x04); // DC1 强制 PWM，避免低背光闪烁。
    pmic.Update(0x27, 0x0f, 0); // PEKEY: 4s 关机、128ms 开机，与原厂一致。
}
