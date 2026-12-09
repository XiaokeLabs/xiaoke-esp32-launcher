#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
// 原生 400x300 横屏：相邻两列、倒序四行打包成一字节。直接计算，
// 不使用上游每像素 3 字节的查找表，节省 360000 字节 PSRAM。
inline void PackRlcd42(uint8_t *destination,const uint16_t *source){
 std::memset(destination,0,15000);
 for(unsigned y=0;y<300;++y)for(unsigned x=0;x<400;++x){
  const unsigned inverse_y=299-y;
  const unsigned index=(x/2)*75+inverse_y/4;
  const unsigned bit=7-((inverse_y%4)*2+x%2);
  if(source[y*400+x]>=0x8000)destination[index]|=uint8_t(1U<<bit);
 }
}
