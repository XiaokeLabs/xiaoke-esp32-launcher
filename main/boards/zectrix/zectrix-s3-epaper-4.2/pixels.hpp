#pragma once
#include <cstdint>
namespace zectrix_epaper {
// 原厂 2683 编码：1bpp 每四点展开为 00(黑)/01(白)，首像素在高位。
inline uint8_t ExpandFour(uint8_t nibble){
 uint8_t out=0;
 for(unsigned bit=0;bit<4;++bit)if(nibble&(8>>bit))out|=0x40>>(bit*2);
 return out;
}
inline uint8_t TemperatureSetting(uint8_t raw){
 return raw<=5 ? 232 : raw<=10 ? 235 : raw<=20 ? 238 : raw<=30 ? 241 : raw<=127 ? 244 : 232;
}
}
