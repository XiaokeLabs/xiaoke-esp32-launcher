#pragma once
#include <cstddef>
#include <cstdint>
// 原生 128x296 RAM，UI 使用 296x128 横向表面：(x,y)->(y,295-x)。
inline void PackMazaEpaper(uint8_t *out,const uint16_t *source){
 for(unsigned row=0;row<296;++row)for(unsigned group=0;group<16;++group){
  uint8_t value=0;
  for(unsigned bit=0;bit<8;++bit)
   if(source[(group*8+bit)*296+(295-row)]>=0x8000)value|=0x80>>bit;
  out[row*16+group]=value;
 }
}
