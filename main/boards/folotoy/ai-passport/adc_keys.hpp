#pragma once
#include <cstdint>

// AI Passport 的三个键共享 GPIO0 / ADC1_CH0。上游窗口在边界相接，
// 此处统一采用左闭右开区间，保证任何一次采样只映射一个键。
// -1 是采样失败；调用者必须 Reset 导航，不能当作正常松开确认。
inline uint8_t PassportAdcKeys(int millivolts) {
    if (millivolts < 0 || millivolts >= 1900) return 0;
    if (millivolts < 150) return 1; // 上
    if (millivolts < 447) return 2; // 下
    return 4;                     // 确认
}
