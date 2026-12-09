#pragma once
#include <cstdint>
// 电阻梯窗口使用校准毫伏；空档/静音键不是某个导航键，禁止就近猜测。
inline uint8_t Korvo3AdcKeys(int mv) {
 if (mv >= 280 && mv <= 480) return 1;
 if (mv >= 720 && mv <= 920) return 2;
 if ((mv >= 1550 && mv <= 1750) || (mv >= 2310 && mv <= 2510)) return 4;
 if (mv >= 1015 && mv <= 1215) return 8;
 return 0;
}

// GPIO5 is shared by the resistor ladder and the active-low BOOT switch.
// Reserve the region near ground, below the lowest ladder key.
inline bool Korvo3AdcBoot(int mv) { return mv >= 0 && mv <= 100; }
