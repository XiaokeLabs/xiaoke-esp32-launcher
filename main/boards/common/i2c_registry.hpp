#pragma once
#include "driver/i2c_master.h"
#include "soc/soc_caps.h"
#include <array>
#include <mutex>
#include "i2c_lock.hpp"

// Base-owned buses are identified by their physical pins, not an assumed port
// number. Display/touch/PMIC and voice may share a bus, never duplicate it.
namespace base_i2c {
struct Entry { i2c_master_bus_handle_t handle=nullptr; int sda=-1,scl=-1; };
inline std::mutex mutex;
inline std::array<Entry,SOC_HP_I2C_NUM> buses{};
inline i2c_master_bus_handle_t Find(int sda,int scl){
 std::lock_guard<std::mutex> guard(mutex);
 for(const auto &entry:buses)if(entry.handle&&entry.sda==sda&&entry.scl==scl)return entry.handle;
 return nullptr;
}
inline esp_err_t Create(const i2c_master_bus_config_t *config,i2c_master_bus_handle_t *out){
 if(!config||!out||config->i2c_port<0||config->i2c_port>=static_cast<int>(buses.size()))return ESP_ERR_INVALID_ARG;
 std::lock_guard<std::mutex> guard(mutex);
 auto &entry=buses[config->i2c_port];
 if(entry.handle)return ESP_ERR_INVALID_STATE;
 const auto error=i2c_new_master_bus(config,out);
 if(error==ESP_OK)entry={*out,static_cast<int>(config->sda_io_num),static_cast<int>(config->scl_io_num)};
 return error;
}
inline esp_err_t Delete(i2c_master_bus_handle_t bus){
 std::lock_guard<std::mutex> guard(mutex);
 const auto error=i2c_del_master_bus(bus);
 if(error==ESP_OK)for(auto &entry:buses)if(entry.handle==bus)entry=Entry{};
 return error;
}
inline bool Acquire(int sda,int scl,int preferred,i2c_master_bus_handle_t &bus,int &port,bool &owned){
 std::lock_guard<std::mutex> guard(mutex);
 for(size_t i=0;i<buses.size();++i)if(buses[i].handle&&buses[i].sda==sda&&buses[i].scl==scl){bus=buses[i].handle;port=i;owned=false;return true;}
 if(sda<0||scl<0)return false;
 for(size_t attempt=0;attempt<buses.size();++attempt){
  const int candidate=(preferred>=0&&preferred<static_cast<int>(buses.size()))?(preferred+attempt)%buses.size():attempt;
  i2c_master_bus_handle_t unknown=nullptr;
  if(buses[candidate].handle||i2c_master_get_bus_handle(static_cast<i2c_port_num_t>(candidate),&unknown)==ESP_OK)continue;
  i2c_master_bus_config_t config{};config.i2c_port=candidate;
  config.sda_io_num=static_cast<gpio_num_t>(sda);config.scl_io_num=static_cast<gpio_num_t>(scl);
  config.clk_source=I2C_CLK_SRC_DEFAULT;config.glitch_ignore_cnt=7;config.flags.enable_internal_pullup=true;
  if(i2c_new_master_bus(&config,&bus)!=ESP_OK)continue;
  buses[candidate]={bus,sda,scl};port=candidate;owned=true;return true;
 }
 return false;
}
} // namespace base_i2c
