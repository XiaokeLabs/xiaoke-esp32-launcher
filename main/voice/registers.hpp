#pragma once
#include "i2c_registry.hpp"
#include <cstdint>
#include <cstring>
// Short-lived checked access for voice power/clock sequencing. A missing
// accessory returns an error to the UI instead of aborting the device.
class VoiceRegisters {
 i2c_master_dev_handle_t dev_=nullptr;
public:
 VoiceRegisters(i2c_master_bus_handle_t bus,uint8_t address){
  if(!bus)return;
  i2c_device_config_t c{};c.dev_addr_length=I2C_ADDR_BIT_LEN_7;c.device_address=address;c.scl_speed_hz=100000;
  if(i2c_master_bus_add_device(bus,&c,&dev_)!=ESP_OK)dev_=nullptr;
 }
 ~VoiceRegisters(){if(dev_)i2c_master_bus_rm_device(dev_);}
 VoiceRegisters(const VoiceRegisters&)=delete;VoiceRegisters&operator=(const VoiceRegisters&)=delete;
 bool Write(uint8_t reg,uint8_t value){return Burst(reg,&value,1);}
 bool Burst(uint8_t reg,const uint8_t *data,size_t size){
  if(!dev_ || size>8)return false;
  uint8_t buffer[9]={reg};std::memcpy(buffer+1,data,size);
  return i2c_master_transmit(dev_,buffer,size+1,100)==ESP_OK;
 }
 bool Read(uint8_t reg,uint8_t &value){return dev_ && i2c_master_transmit_receive(dev_,&reg,1,&value,1,100)==ESP_OK;}
 bool Update(uint8_t reg,uint8_t mask,uint8_t value){
  std::lock_guard<std::mutex> guard(base_i2c::registers_mutex);
  uint8_t old=0;return Read(reg,old)&&Write(reg,(old&~mask)|(value&mask));
 }
};
