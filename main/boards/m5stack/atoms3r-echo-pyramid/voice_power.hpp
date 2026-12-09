#pragma once
// Adapted from pinned a78 atoms3r_echo_pyramid.cc (MIT), Si5351 CLK1,
// STM32 speaker reset and AW87559. No RGB/status animation task is imported.
#include "voice/registers.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
inline bool PyramidVoicePower(i2c_master_bus_handle_t bus,bool enabled){
 VoiceRegisters clock(bus,0x60),amp(bus,0x5b),mcu(bus,0x1a);
 if(!enabled)return amp.Update(1,0x58,0) && clock.Write(3,0xff);
 if(!clock.Write(3,0xff) || !clock.Write(16,0x80) || !clock.Write(17,0x80) || !clock.Write(18,0x80) || !clock.Write(183,0xc0))return false;
 // 27 MHz crystal -> PLLA 884.736 MHz -> CLK1 /216 = 4.096 MHz.
 // Use 64-bit arithmetic: the native rest * 1,000,000 overflows uint32_t.
 constexpr uint64_t pll=884736000,xtal=27000000,c=1000000;
 constexpr uint64_t a=pll/xtal,b=((pll%xtal)*c)/xtal;
 constexpr uint64_t p1=128*a+(128*b)/c-512,p2=128*b-c*((128*b)/c),p3=c;
 const uint8_t pll_bytes[]={uint8_t(p3>>8),uint8_t(p3),uint8_t((p1>>16)&3),uint8_t(p1>>8),uint8_t(p1),uint8_t(((p3>>12)&0xf0)|((p2>>16)&15)),uint8_t(p2>>8),uint8_t(p2)};
 constexpr uint32_t ms=128*216-512;
 const uint8_t ms_bytes[]={0,1,uint8_t((ms>>16)&3),uint8_t(ms>>8),uint8_t(ms),0,0,0};
 if(!clock.Burst(26,pll_bytes,8)||!clock.Burst(50,ms_bytes,8)||!clock.Write(17,0x4f)||!clock.Write(177,0xa0))return false;
 vTaskDelay(pdMS_TO_TICKS(10));
 if(!clock.Write(3,0xfd)||!mcu.Write(0xa0,1))return false;
 vTaskDelay(pdMS_TO_TICKS(100));
 uint8_t id=0;
 return amp.Read(0,id) && id==0x5a && amp.Update(1,0x58,0x50) && amp.Update(6,0x1f,11);
}
